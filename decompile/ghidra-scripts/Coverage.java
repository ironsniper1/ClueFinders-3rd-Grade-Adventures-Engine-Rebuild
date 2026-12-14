// Reports how much of each executable block is inside functions, is loose
// instructions, or is still undefined. Writes the gaps to <name>.gaps.txt.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.io.*;

public class Coverage extends GhidraScript {
    @Override
    public void run() throws Exception {
        String outDir = getScriptArgs().length > 0 ? getScriptArgs()[0] : ".";
        Listing listing = currentProgram.getListing();
        FunctionManager fm = currentProgram.getFunctionManager();
        AddressSet funcBodies = new AddressSet();
        for (Function f : fm.getFunctions(true)) funcBodies.add(f.getBody());

        try (PrintWriter gaps = new PrintWriter(new FileWriter(new File(outDir, currentProgram.getName() + ".gaps.txt")))) {
            for (MemoryBlock b : currentProgram.getMemory().getBlocks()) {
                if (!b.isExecute() || !b.isInitialized()) continue;
                AddressSet blk = new AddressSet(b.getStart(), b.getEnd());
                long total = blk.getNumAddresses();
                AddressSet inFunc = blk.intersect(funcBodies);
                AddressSet notFunc = blk.subtract(funcBodies);
                long looseInstr = 0, undef = 0, data = 0, padding = 0;
                AddressSet unknown = new AddressSet();
                for (AddressRange r : notFunc) {
                    Address a = r.getMinAddress();
                    while (a != null && a.compareTo(r.getMaxAddress()) <= 0) {
                        CodeUnit cu = listing.getCodeUnitContaining(a);
                        long len = cu == null ? 1 : Math.max(1, cu.getMaxAddress().subtract(a) + 1);
                        if (cu instanceof Instruction) {
                            Instruction ins = (Instruction) cu;
                            String m = ins.getMnemonicString();
                            if (m.equals("NOP") || m.equals("INT3")) padding += len;
                            else { looseInstr += len; unknown.add(a, cu.getMaxAddress()); }
                        } else if (cu instanceof Data && ((Data) cu).isDefined()) {
                            data += len;
                        } else {
                            byte v = currentProgram.getMemory().getByte(a);
                            if (v == 0 || v == (byte) 0x90 || v == (byte) 0xCC) padding += 1;
                            else { undef += 1; unknown.add(a); }
                            len = 1;
                        }
                        a = a.addNoWrap(len);
                    }
                }
                // unknown = loose instructions + undefined non-padding bytes, merged into runs
                for (AddressRange u : unknown) {
                    byte[] bb = new byte[(int) Math.min(24, u.getLength())];
                    currentProgram.getMemory().getBytes(u.getMinAddress(), bb);
                    StringBuilder hex = new StringBuilder();
                    for (byte v : bb) hex.append(String.format("%02X ", v));
                    CodeUnit before = listing.getCodeUnitBefore(u.getMinAddress());
                    CodeUnit at = listing.getCodeUnitAt(u.getMinAddress());
                    gaps.printf("%s\t%d\t%s\t%s\t%s%n", u.getMinAddress(), u.getLength(),
                            at instanceof Instruction ? "instr" : "undef",
                            before == null ? "" : before.getAddress() + " " + before.toString().replace('\t', ' '), hex);
                }
                printf("BLOCK %s total=%d inFunctions=%d (%.3f%%) looseInstr=%d definedData=%d undefinedNonPad=%d padding=%d%n",
                        b.getName(), total, inFunc.getNumAddresses(), 100.0 * inFunc.getNumAddresses() / total,
                        looseInstr, data, undef, padding);
            }
        }
        printf("FUNCTIONS total=%d%n", fm.getFunctionCount());
    }
}
