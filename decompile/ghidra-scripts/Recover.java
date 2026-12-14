// Recovers code the auto-analysis left out of functions:
//  1. tries to disassemble undefined (non-padding) bytes in executable blocks,
//     undoing any attempt that runs into bad instructions;
//  2. turns every run of loose instructions into a function.
// Repeats until nothing changes, then re-runs analysis on the changes.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;

public class Recover extends GhidraScript {

    private AddressSet execSet() {
        AddressSet s = new AddressSet();
        for (MemoryBlock b : currentProgram.getMemory().getBlocks())
            if (b.isExecute() && b.isInitialized()) s.add(b.getStart(), b.getEnd());
        return s;
    }

    private AddressSet functionBodies() {
        AddressSet s = new AddressSet();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) s.add(f.getBody());
        return s;
    }

    private boolean isPad(byte v) { return v == 0 || v == (byte) 0x90 || v == (byte) 0xCC; }

    @Override
    public void run() throws Exception {
        Listing listing = currentProgram.getListing();
        Memory mem = currentProgram.getMemory();
        FunctionManager fm = currentProgram.getFunctionManager();
        BookmarkManager bm = currentProgram.getBookmarkManager();
        AddressSet exec = execSet();
        int totalDis = 0, totalFn = 0, totalUndone = 0;

        for (int round = 1; round <= 15 && !monitor.isCancelled(); round++) {
            int dis = 0, fns = 0, undone = 0;

            // 1. disassemble undefined non-padding bytes
            AddressSetView undefSet = listing.getUndefinedRanges(exec, false, monitor);
            for (AddressRange r : undefSet) {
                Address a = r.getMinAddress();
                while (a != null && a.compareTo(r.getMaxAddress()) <= 0 && isPad(mem.getByte(a))) a = a.next();
                if (a == null || a.compareTo(r.getMaxAddress()) > 0) continue;
                if (listing.getInstructionAt(a) != null || listing.getDefinedDataContaining(a) != null) continue;
                DisassembleCommand cmd = new DisassembleCommand(a, null, true);
                cmd.applyTo(currentProgram, monitor);
                AddressSetView made = cmd.getDisassembledAddressSet();
                if (made == null || made.isEmpty()) continue;
                boolean bad = bm.getBookmarks(made.getMinAddress(), BookmarkType.ERROR).length > 0;
                for (AddressRange mr : made) {
                    if (bad) break;
                    for (Address x = mr.getMinAddress(); x != null && x.compareTo(mr.getMaxAddress()) <= 0; x = x.next()) {
                        if (bm.getBookmarks(x, BookmarkType.ERROR).length > 0) { bad = true; break; }
                    }
                }
                if (bad) {
                    for (AddressRange mr : made) {
                        listing.clearCodeUnits(mr.getMinAddress(), mr.getMaxAddress(), false);
                        bm.removeBookmarks(new AddressSet(mr.getMinAddress(), mr.getMaxAddress()), BookmarkType.ERROR, monitor);
                    }
                    undone++;
                } else {
                    dis++;
                }
            }

            // 2. turn loose instructions into functions
            AddressSet loose = exec.subtract(functionBodies());
            InstructionIterator it = listing.getInstructions(loose, true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Instruction ins = it.next();
                Address a = ins.getAddress();
                if (fm.getFunctionContaining(a) != null) continue;
                String m = ins.getMnemonicString();
                if (m.equals("NOP") || m.equals("INT3")) continue;
                // a head is an instruction nothing falls through into
                Instruction prev = listing.getInstructionBefore(a);
                boolean fallsIn = prev != null && prev.getFallThrough() != null && prev.getFallThrough().equals(a)
                        && fm.getFunctionContaining(prev.getAddress()) == null
                        && !prev.getMnemonicString().equals("NOP") && !prev.getMnemonicString().equals("INT3");
                if (fallsIn) continue;
                Function f = createFunction(a, null);
                if (f != null) fns++;
            }

            printf("round %d: disassembled=%d undone=%d newFunctions=%d%n", round, dis, undone, fns);
            totalDis += dis; totalFn += fns; totalUndone += undone;
            if (dis == 0 && fns == 0) break;
        }
        analyzeChanges(currentProgram);
        printf("RECOVER disassembled=%d undone=%d newFunctions=%d functionsNow=%d%n",
                totalDis, totalUndone, totalFn, fm.getFunctionCount());
    }
}
