// Lists every non-function stretch of the code block with what it contains,
// what precedes it, and who references it. Output: <name>.gaps.tsv
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.io.*;

public class Gaps extends GhidraScript {
    @Override
    public void run() throws Exception {
        Listing l = currentProgram.getListing();
        FunctionManager fm = currentProgram.getFunctionManager();
        ReferenceManager rm = currentProgram.getReferenceManager();
        Memory mem = currentProgram.getMemory();
        AddressSet exec = new AddressSet(), bodies = new AddressSet();
        for (MemoryBlock b : mem.getBlocks()) if (b.isExecute() && b.isInitialized()) exec.add(b.getStart(), b.getEnd());
        for (Function f : fm.getFunctions(true)) bodies.add(f.getBody());
        try (PrintWriter o = new PrintWriter(new FileWriter(new File(getScriptArgs()[0], currentProgram.getName() + ".gaps.tsv")))) {
            o.println("start\tlen\tkind\trefsIn\trefKinds\tprevFunc\tprevInstr\tfirst\tbytes");
            for (AddressRange r : exec.subtract(bodies)) {
                Address s = r.getMinAddress();
                CodeUnit cu = l.getCodeUnitAt(s);
                String kind = cu instanceof Instruction ? "instr" : (cu instanceof Data && ((Data) cu).isDefined() ? "data:" + ((Data) cu).getDataType().getName() : "undef");
                StringBuilder kinds = new StringBuilder(); int n = 0;
                for (Address x : rm.getReferenceDestinationIterator(new AddressSet(r), true))
                    for (Reference ref : rm.getReferencesTo(x)) { n++; if (kinds.length() < 40) kinds.append(ref.getReferenceType().getName()).append(","); }
                FunctionIterator pfi = fm.getFunctions(s, false);
                Function pf = pfi.hasNext() ? pfi.next() : null;
                Instruction pi = l.getInstructionBefore(s);
                StringBuilder first = new StringBuilder();
                if (cu instanceof Instruction) { Instruction i = (Instruction) cu; for (int k = 0; k < 4 && i != null && r.contains(i.getAddress()); k++, i = i.getNext()) first.append(i).append(" | "); }
                byte[] bb = new byte[(int) Math.min(16, r.getLength())]; mem.getBytes(s, bb);
                StringBuilder hex = new StringBuilder(); for (byte v : bb) hex.append(String.format("%02X ", v));
                o.printf("%s\t%d\t%s\t%d\t%s\t%s\t%s\t%s\t%s%n", s, r.getLength(), kind, n, kinds,
                        pf == null ? "" : pf.getName() + "@" + pf.getBody().getMaxAddress(),
                        pi == null ? "" : pi.getAddress() + " " + pi, first, hex);
            }
        }
    }
}
