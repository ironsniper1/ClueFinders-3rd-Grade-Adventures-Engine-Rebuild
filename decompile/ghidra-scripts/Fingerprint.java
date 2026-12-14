// Writes a fingerprint per function, used to match functions between two builds of the same engine.
// For each function: entry, name, instruction count, exact hash, loose hash, ordered call targets.
//  exact: mnemonics + operands; addresses (anything that points into memory) become "A",
//         jumps inside the function become their offset from the entry; small constants are kept.
//  loose: the same, with every number masked.
// args: outFile
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.security.MessageDigest;
import java.util.*;

public class Fingerprint extends GhidraScript {
    static String hex(byte[] b) { StringBuilder s = new StringBuilder(); for (int i = 0; i < 10; i++) s.append(String.format("%02x", b[i])); return s.toString(); }

    @Override
    public void run() throws Exception {
        Memory mem = currentProgram.getMemory();
        Listing l = currentProgram.getListing();
        try (PrintWriter w = new PrintWriter(new FileWriter(getScriptArgs()[0]))) {
            w.println("entry\tname\tninstr\texact\tloose\tcalls");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                if (f.isThunk() || f.isExternal()) continue;
                MemoryBlock blk = mem.getBlock(f.getEntryPoint());
                if (blk == null || !blk.isInitialized()) continue;
                MessageDigest ex = MessageDigest.getInstance("SHA-1"), lo = MessageDigest.getInstance("SHA-1");
                List<String> calls = new ArrayList<>();
                int n = 0;
                for (Instruction ins : l.getInstructions(f.getBody(), true)) {
                    n++;
                    StringBuilder e = new StringBuilder(ins.getMnemonicString()), o = new StringBuilder(ins.getMnemonicString());
                    for (int op = 0; op < ins.getNumOperands(); op++) {
                        e.append(op == 0 ? " " : ","); o.append(op == 0 ? " " : ",");
                        for (Object x : ins.getOpObjects(op)) {
                            String t;
                            if (x instanceof Scalar) {
                                long v = ((Scalar) x).getUnsignedValue();
                                Address a = null;
                                try { a = toAddr(v); } catch (Exception ignore) { }
                                t = (v >= 0x10000 && a != null && mem.contains(a)) ? "A" : Long.toHexString(v);
                            } else if (x instanceof Address) {
                                Address a = (Address) x;
                                t = f.getBody().contains(a) ? "L" + a.subtract(f.getEntryPoint()) : "A";
                            } else t = x.toString();
                            e.append(t).append(' ');
                            o.append(t.equals("A") || t.startsWith("L") || t.matches("[0-9a-f]+") ? "N" : t).append(' ');
                        }
                    }
                    e.append('\n'); o.append('\n');
                    ex.update(e.toString().getBytes()); lo.update(o.toString().getBytes());
                    if (ins.getFlowType().isCall()) {
                        Address[] fl = ins.getFlows();
                        String c = "?";
                        if (fl.length == 1) {
                            Function cf = getFunctionAt(fl[0]);
                            if (cf != null && cf.isThunk()) cf = cf.getThunkedFunction(true);
                            c = cf != null && cf.isExternal() ? "ext:" + cf.getName() : fl[0].toString();
                        }
                        calls.add(c);
                    }
                }
                w.printf("%s\t%s\t%d\t%s\t%s\t%s%n", f.getEntryPoint(), f.getName(true), n, hex(ex.digest()), hex(lo.digest()), String.join(",", calls));
            }
        }
        println("FINGERPRINT done");
    }
}
