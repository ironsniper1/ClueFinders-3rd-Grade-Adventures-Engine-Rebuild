// Careful code recovery for a Borland C++ Win32 program.
// Only creates code where there is real evidence it is code:
//  A. a call/jump reference points at it, or
//  B. it starts with the Borland prologue 55 8B EC (push ebp; mov ebp,esp)
//     right after padding / a ret / a jmp, or
//  C. loose instructions directly follow a CALL to a function Ghidra marked
//     "no return" -> that mark is wrong, so it is cleared and the caller's
//     body is regrown.
// Any disassembly that hits bad bytes is undone.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class Recover2 extends GhidraScript {
    Listing listing; Memory mem; FunctionManager fm; BookmarkManager bm; ReferenceManager rm;
    AddressSet exec = new AddressSet();

    boolean isPad(byte v) { return v == 0 || v == (byte) 0x90 || v == (byte) 0xCC; }

    AddressSet bodies() {
        AddressSet s = new AddressSet();
        for (Function f : fm.getFunctions(true)) s.add(f.getBody());
        return s;
    }

    /** disassemble at a; undo if it produced errors. returns true if kept */
    boolean tryDisassemble(Address a) throws Exception {
        if (listing.getCodeUnitAt(a) instanceof Instruction) return true;
        if (listing.getDefinedDataContaining(a) != null) return false;
        DisassembleCommand cmd = new DisassembleCommand(a, null, true);
        cmd.applyTo(currentProgram, monitor);
        AddressSetView made = cmd.getDisassembledAddressSet();
        if (made == null || made.isEmpty()) return false;
        boolean bad = hasError(made);
        if (bad) {
            for (AddressRange r : made) listing.clearCodeUnits(r.getMinAddress(), r.getMaxAddress(), false);
            bm.removeBookmarks(made, BookmarkType.ERROR, monitor);
            return false;
        }
        return true;
    }

    /** an error bookmark in s that means bad bytes. In 16-bit code, "conflicting data" only means the
     *  flow ran into bytes Ghidra had already guessed were data (often strings in a code segment). */
    boolean hasError(AddressSetView s) {
        boolean w16 = currentProgram.getDefaultPointerSize() < 4;
        for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).intersect(s).getAddresses(true))
            for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR))
                if (!(w16 && b.getComment() != null && (b.getComment().contains("conflicting data") || b.getComment().contains("non-existing memory")))) return true;
        return false;
    }

    // Borland prologues. 32-bit: 55 8B EC. 16-bit far functions (Windows "smart callbacks"):
    //   8C D0 90 45 55 8B EC  mov ax,ss; nop; inc bp; push bp; mov bp,sp
    //   1E 58 90 45 55 8B EC  push ds; pop ax; nop; inc bp; ...  (exported)
    //   45 55 8B EC           inc bp; push bp; mov bp,sp          (far, no DS load)
    static final byte[][] PROLOGUES = {
        { (byte) 0x8C, (byte) 0xD0, (byte) 0x90, 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x1E, 0x58, (byte) 0x90, 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x55, (byte) 0x8B, (byte) 0xEC },
    };
    boolean prologueAt(Address x) {
        byte[] p = new byte[7];
        int n;
        try { n = mem.getBytes(x, p); } catch (Exception e) { return false; }
        outer:
        for (byte[] pat : PROLOGUES) {
            if (n < pat.length) continue;
            for (int i = 0; i < pat.length; i++) if (p[i] != pat[i]) continue outer;
            return true;
        }
        return false;
    }

    boolean endsFlow(CodeUnit cu) {
        if (!(cu instanceof Instruction)) return false;
        Instruction i = (Instruction) cu;
        return i.getFallThrough() == null; // ret, jmp, etc.
    }

    @Override
    public void run() throws Exception {
        listing = currentProgram.getListing(); mem = currentProgram.getMemory();
        fm = currentProgram.getFunctionManager(); bm = currentProgram.getBookmarkManager();
        rm = currentProgram.getReferenceManager();
        for (MemoryBlock b : mem.getBlocks()) if (b.isExecute() && b.isInitialized()) exec.add(b.getStart(), b.getEnd());

        int tA = 0, tB = 0, tC = 0;
        for (int round = 1; round <= 25 && !monitor.isCancelled(); round++) {
            int a = 0, b = 0, c = 0;

            // C: wrong "no return" marks
            Set<Function> regrow = new HashSet<>();
            AddressSet loose = exec.subtract(bodies());
            for (Instruction ins : listing.getInstructions(loose, true)) {
                Instruction prev = listing.getInstructionBefore(ins.getAddress());
                if (prev == null || !prev.getFlowType().isCall()) continue;
                if (prev.getMaxAddress().next() == null || !prev.getMaxAddress().next().equals(ins.getAddress())) continue;
                Function caller = fm.getFunctionContaining(prev.getAddress());
                if (caller == null) continue;
                for (Address t : prev.getFlows()) {
                    Function callee = fm.getFunctionAt(t);
                    if (callee != null && callee.isThunk()) callee = callee.getThunkedFunction(true);
                    if (callee != null && callee.hasNoReturn()) {
                        callee.setNoReturn(false);
                        for (Reference r : rm.getReferencesTo(callee.getEntryPoint())) {
                            Function f = fm.getFunctionContaining(r.getFromAddress());
                            if (f != null) regrow.add(f);
                        }
                    }
                }
                // the call fell through but flow was cut: clear any override and regrow
                if (prev.getFlowOverride() != FlowOverride.NONE) prev.setFlowOverride(FlowOverride.NONE);
                regrow.add(caller);
            }
            for (Function f : regrow) {
                // re-disassemble fallthroughs that were cut, then regrow the body
                for (Instruction ins : listing.getInstructions(f.getBody(), true)) {
                    Address ft = ins.getFallThrough();
                    if (ft != null && listing.getInstructionAt(ft) == null && exec.contains(ft)) tryDisassemble(ft);
                }
                long before = f.getBody().getNumAddresses();
                CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
                if (f.getBody().getNumAddresses() > before) c++;
            }

            // A: flow references into non-function bytes
            for (AddressRange r : exec.subtract(bodies())) {
                for (Address x : rm.getReferenceDestinationIterator(new AddressSet(r), true)) {
                    boolean flow = false, call = false;
                    for (Reference ref : rm.getReferencesTo(x)) {
                        if (ref.getReferenceType().isFlow()) flow = true;
                        if (ref.getReferenceType().isCall()) call = true;
                    }
                    if (!flow) continue;
                    if (!tryDisassemble(x)) continue;
                    if (call) { if (fm.getFunctionAt(x) == null && createFunction(x, null) != null) a++; }
                    else {
                        // jump target: belongs to the function that jumps there
                        for (Reference ref : rm.getReferencesTo(x)) {
                            Function f = fm.getFunctionContaining(ref.getFromAddress());
                            if (f != null) { long n = f.getBody().getNumAddresses();
                                CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
                                if (f.getBody().getNumAddresses() > n) a++; }
                        }
                    }
                }
            }

            // B: prologue-shaped starts in undefined bytes
            for (AddressRange r : listing.getUndefinedRanges(exec, false, monitor)) {
                Address x = r.getMinAddress();
                while (x != null && x.compareTo(r.getMaxAddress()) <= 0) {
                    if (prologueAt(x)) {
                        Address before = x.previous();
                        if (before != null && !mem.contains(before)) before = null;   // first byte of a segment
                        CodeUnit pc = before == null ? null : listing.getCodeUnitContaining(before);
                        boolean boundary = before == null || isPad(mem.getByte(before)) || endsFlow(pc)
                                || (pc instanceof Data && ((Data) pc).isDefined());
                        if (boundary && listing.getUndefinedDataAt(x) != null && tryDisassemble(x)) {
                            if (fm.getFunctionAt(x) == null && createFunction(x, null) != null) b++;
                            CodeUnit cu = listing.getCodeUnitContaining(x);
                            Function nf = fm.getFunctionAt(x);
                            x = nf != null ? nf.getBody().getMaxAddress().next() : x.next();
                            continue;
                        }
                    }
                    x = x.next();
                }
            }

            printf("round %d: refTargets=%d prologues=%d regrown=%d%n", round, a, b, c);
            tA += a; tB += b; tC += c;
            if (a == 0 && b == 0 && c == 0) break;
        }
        analyzeChanges(currentProgram);
        printf("RECOVER2 refTargets=%d prologues=%d regrown=%d functionsNow=%d%n", tA, tB, tC, fm.getFunctionCount());
    }
}
