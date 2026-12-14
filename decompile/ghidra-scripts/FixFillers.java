// MSVC cleanup (cf3rd.pls).
//  1. A "function" whose entry is an alignment filler (LEA ECX,[ECX] / MOV EDI,EDI / LEA ESP,[ESP] /
//     LEA ESP,[ESP+0] / LEA EBX,[EBX+0]) that nothing calls or jumps to, and that the previous
//     instruction cannot fall into, is not a function: the CRT memcpy/memmove pad before every
//     4-byte-aligned jump table this way. Remove it, label the filler as alignment data, and
//     regrow every function body so the real function gets its case blocks back.
//  2. Optional args "stale <start> <end>": bytes no code or relocation reaches (left over by the
//     linker) are cleared and labelled as one byte array.
// usage: -postScript FixFillers.java [stale <start> <end>]
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class FixFillers extends GhidraScript {
    static final int[][] FILLERS = {
        { 0x8D, 0x49, 0x00 }, { 0x8B, 0xFF }, { 0x8D, 0x64, 0x24, 0x00 }, { 0x8D, 0x24, 0x24 },
        { 0x8D, 0xA4, 0x24, 0x00, 0x00, 0x00, 0x00 }, { 0x8D, 0x9B, 0x00, 0x00, 0x00, 0x00 }, { 0x8D, 0x40, 0x00 } };

    int fillerLen(Memory m, Address a) {
        outer:
        for (int[] f : FILLERS) {
            try { for (int i = 0; i < f.length; i++) if ((m.getByte(a.add(i)) & 0xFF) != f[i]) continue outer; }
            catch (Exception e) { continue; }
            return f.length;
        }
        return 0;
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        Listing l = currentProgram.getListing();
        Memory mem = currentProgram.getMemory();
        ReferenceManager rm = currentProgram.getReferenceManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        int removed = 0, fixed = 0;

        if (args.length >= 3 && args[0].equals("stale")) {
            Address s = toAddr(args[1]), e = toAddr(args[2]).subtract(1);
            AddressSet r = new AddressSet(s, e);
            List<Function> in = new ArrayList<>();
            for (Function f : fm.getFunctions(r, true)) in.add(f);
            for (Function f : in) { removeFunction(f); removed++; }
            l.clearCodeUnits(s, e, false);
            int len = (int) (e.subtract(s) + 1);
            createData(s, new ArrayDataType(ByteDataType.dataType, len, 1));
            createLabel(s, "stale_link_leftover_" + s, true);
            setPlateComment(s, "Leftover bytes from the linker, not part of this DLL's code: nothing references them, no relocation\n"
                + "touches them, and their calls and absolute addresses point outside the DLL (code linked for another image).");
            printf("FIXFILLERS stale %s..%s bytes=%d functionsRemoved=%d%n", s, e, len, in.size());
        }

        List<Function> fake = new ArrayList<>();
        for (Function f : fm.getFunctions(true)) {
            Address a = f.getEntryPoint();
            int n = fillerLen(mem, a);
            if (n == 0) continue;
            if (rm.getReferenceCountTo(a) > 0) continue;
            Instruction prev = l.getInstructionBefore(a);
            if (prev != null && prev.getMaxAddress().next() != null && prev.getMaxAddress().next().equals(a)
                && prev.getFlowType().isFallthrough()) continue;          // reachable by falling into it
            fake.add(f);
        }
        for (Function f : fake) {
            Address a = f.getEntryPoint();
            int n = fillerLen(mem, a);
            removeFunction(f);
            l.clearCodeUnits(a, a.add(n - 1), false);
            createData(a, new ArrayDataType(ByteDataType.dataType, n, 1));
            createLabel(a, "align_" + a, true);
            removed++;
        }
        for (Function f : fm.getFunctions(true)) {
            AddressSetView before = f.getBody();
            CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
            if (!f.getBody().equals(before)) fixed++;
        }
        printf("FIXFILLERS fillerFunctions=%d removed=%d bodiesRegrown=%d functionsNow=%d%n", fake.size(), removed, fixed, fm.getFunctionCount());
    }
}
