// Survey of a 16-bit NE program: per code segment, start address, size, functions,
// references into it from other segments, relocations in it, and its first bytes.
// args: [outFile]
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.reloc.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class NeSurvey extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        PrintWriter w = a.length > 0 ? new PrintWriter(new FileWriter(a[0])) : null;
        ReferenceManager rm = currentProgram.getReferenceManager();
        RelocationTable rt = currentProgram.getRelocationTable();
        for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
            if (!b.isExecute() || !b.isInitialized()) continue;
            AddressSet set = new AddressSet(b.getStart(), b.getEnd());
            int funcs = 0;
            for (var f : currentProgram.getFunctionManager().getFunctions(set, true)) funcs++;
            int refsIn = 0, refsInCall = 0;
            for (Address ad : rm.getReferenceDestinationIterator(set, true)) {
                for (Reference r : rm.getReferencesTo(ad)) {
                    if (!set.contains(r.getFromAddress())) { refsIn++; if (r.getReferenceType().isCall()) refsInCall++; }
                }
            }
            int relocs = 0;
            Iterator<Relocation> it = rt.getRelocations(set);
            while (it.hasNext()) { it.next(); relocs++; }
            byte[] head = new byte[24];
            b.getBytes(b.getStart(), head);
            StringBuilder hx = new StringBuilder();
            for (byte x : head) hx.append(String.format("%02X ", x));
            String line = String.format("NESEG %-7s %s size=%d funcs=%d refsIn=%d callsIn=%d relocs=%d head=%s",
                b.getName(), b.getStart(), b.getSize(), funcs, refsIn, refsInCall, relocs, hx.toString().trim());
            println(line);
            if (w != null) w.println(line);
        }
        if (w != null) w.close();
    }
}
