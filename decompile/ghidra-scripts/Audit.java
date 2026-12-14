// Classifies functions created after pass 1 (anything whose entry is not in
// the pass-1 list given as arg 1) so junk made from data can be found.
// Writes <name>.audit.tsv: entry, size, refs, prologue, decompileOk, verdict.
// With arg 2 == "remove", deletes functions judged junk and clears their code.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class Audit extends GhidraScript {
    /** 32-bit program: the Win32-only junk checks apply */
    boolean wide() { return currentProgram.getDefaultPointerSize() >= 4; }
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        String outDir = args[0];
        Set<String> pass1 = new HashSet<>();
        for (String line : Files.readAllLines(Paths.get(args[1])))
            if (line.length() >= 8) pass1.add(line.substring(0, 8).toLowerCase());
        boolean remove = args.length > 2 && args[2].equals("remove");

        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        ReferenceManager rm = currentProgram.getReferenceManager();
        Listing listing = currentProgram.getListing();
        List<Function> junk = new ArrayList<>();
        int newCount = 0, ok = 0;
        Map<String, Integer> tally = new TreeMap<>();

        try (PrintWriter out = new PrintWriter(new FileWriter(new File(outDir, currentProgram.getName() + ".audit.tsv")))) {
            out.println("entry\tsize\trefs\tcallRefs\tprologue\tdecompileOk\tbadInstr\tverdict\tdecompileError");
            for (Function f : fm.getFunctions(true)) {
                String e = f.getEntryPoint().toString().toLowerCase();
                if (pass1.contains(e)) continue;
                ghidra.program.model.mem.MemoryBlock blk = currentProgram.getMemory().getBlock(f.getEntryPoint());
                if (blk == null || !blk.isInitialized()) continue;   // import stubs
                newCount++;
                int refs = 0, calls = 0;
                for (Reference r : rm.getReferencesTo(f.getEntryPoint())) {
                    refs++;
                    if (r.getReferenceType().isCall() || r.getReferenceType().isJump()) calls++;
                }
                byte[] p = new byte[3];
                currentProgram.getMemory().getBytes(f.getEntryPoint(), p);
                boolean prologue = (p[0] == 0x55 && p[1] == (byte) 0x8B && p[2] == (byte) 0xEC)   // push ebp; mov ebp,esp
                        || (p[0] == 0x53 || p[0] == 0x56 || p[0] == 0x57 || p[0] == (byte) 0xC8); // push ebx/esi/edi; enter
                // instructions that almost never appear in Borland-compiled code
                int bad = 0;
                for (Instruction ins : listing.getInstructions(f.getBody(), true)) {
                    String m = ins.getMnemonicString();
                    if (m.startsWith("IN") && !m.equals("INC") && !m.equals("INT3") && !m.equals("INT")) bad++;
                    else if (m.startsWith("OUT") || m.equals("HLT") || m.equals("ARPL") || m.equals("BOUND")
                            || (wide() && (m.equals("LES") || m.equals("LDS"))) || m.equals("SALC") || m.equals("AAM") || m.equals("AAD")
                            || m.equals("DAA") || m.equals("DAS") || m.equals("AAA") || m.equals("AAS") || m.equals("INTO"))
                        bad++;
                }
                DecompileResults r = ifc.decompileFunction(f, 30, monitor);
                boolean dok = r != null && r.decompileCompleted() && r.getErrorMessage().isEmpty();
                String verdict;
                AddressSet exec = new AddressSet();
                for (ghidra.program.model.mem.MemoryBlock mb : currentProgram.getMemory().getBlocks())
                    if (mb.isExecute()) exec.add(mb.getStart(), mb.getEnd());
                if (calls == 0 && BccRecords.isRecord(currentProgram.getMemory(), exec, f.getEntryPoint())) { dok = false; bad = 99; }
                if (calls > 0 && dok && bad == 0) verdict = "real";
                else if ((prologue || refs > 0) && dok && bad == 0) verdict = "likely";
                else if (!dok || bad > 0) verdict = "junk";
                else verdict = "unsure";
                tally.merge(verdict, 1, Integer::sum);
                out.printf("%s\t%d\t%d\t%d\t%b\t%b\t%d\t%s\t%s%n", e, f.getBody().getNumAddresses(), refs, calls, prologue, dok, bad, verdict, r == null ? "null" : r.getErrorMessage().replaceAll("\\s+", " ").trim());
                if (verdict.equals("junk")) junk.add(f);
            }
        }
        ifc.dispose();
        printf("AUDIT new=%d %s%n", newCount, tally);
        if (remove) {
            for (Function f : junk) {
                AddressSetView body = f.getBody();
                fm.removeFunction(f.getEntryPoint());
                for (AddressRange ar : body) listing.clearCodeUnits(ar.getMinAddress(), ar.getMaxAddress(), false);
            }
            printf("AUDIT removed=%d functionsNow=%d%n", junk.size(), fm.getFunctionCount());
        }
    }
}
