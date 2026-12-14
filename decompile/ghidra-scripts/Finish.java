// Final cleanup of the code block so every byte is a function, data or padding.
//  - loose instruction runs that are really Borland records -> cleared, made data
//  - other loose runs: joined to the function they jump into / out of, or that
//    surrounds them; otherwise made into a function with that exact body
//  - leftover undefined non-padding bytes (constant tables, float constants,
//    record tails) -> byte-array data labelled const_<addr>
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;

public class Finish extends GhidraScript {
    @Override
    public void run() throws Exception {
        Listing l = currentProgram.getListing(); Memory mem = currentProgram.getMemory();
        FunctionManager fm = currentProgram.getFunctionManager(); ReferenceManager rm = currentProgram.getReferenceManager();
        AddressSet exec = new AddressSet();
        for (MemoryBlock b : mem.getBlocks()) if (b.isExecute() && b.isInitialized()) exec.add(b.getStart(), b.getEnd());

        int recs = 0, joined = 0, made = 0, consts = 0;
        for (int round = 0; round < 5; round++) {
            AddressSet bodies = new AddressSet();
            for (Function f : fm.getFunctions(true)) bodies.add(f.getBody());
            AddressSet loose = new AddressSet();
            for (Instruction i : l.getInstructions(exec.subtract(bodies), true)) {
                String m = i.getMnemonicString();
                if (!m.equals("NOP") && !m.equals("INT3")) loose.add(i.getMinAddress(), i.getMaxAddress());
            }
            if (loose.isEmpty()) break;
            for (AddressRange r : loose) {
                Address s = r.getMinAddress();
                if (fm.getFunctionContaining(s) != null) continue;
                if (BccRecords.isRecord(mem, exec, s)) {
                    l.clearCodeUnits(s, r.getMaxAddress(), false);
                    createData(s, new ArrayDataType(ByteDataType.dataType, (int) r.getLength(), 1));
                    createLabel(s, "bcc_rtti_" + s, true);
                    recs++; continue;
                }
                AddressSet run = new AddressSet(r);
                Function owner = null;
                // flows out of the run into a function, or into the run from a function
                for (Instruction i : l.getInstructions(run, true)) {
                    for (Address t : i.getFlows()) { Function f = fm.getFunctionContaining(t); if (f != null) owner = f; }
                    for (Reference ref : rm.getReferencesTo(i.getAddress()))
                        if (ref.getReferenceType().isFlow()) { Function f = fm.getFunctionContaining(ref.getFromAddress()); if (f != null) owner = f; }
                    if (owner != null) break;
                }
                // or sits inside a function's address span
                if (owner == null) {
                    Instruction p = l.getInstructionBefore(s);
                    Function f = p == null ? null : fm.getFunctionContaining(p.getAddress());
                    if (f != null && f.getBody().getMaxAddress().compareTo(r.getMaxAddress()) > 0) owner = f;
                }
                if (owner != null) {
                    owner.setBody(owner.getBody().union(run));
                    joined++;
                } else {
                    Function nf = fm.createFunction(null, s, run, SourceType.ANALYSIS);
                    CreateFunctionCmd.fixupFunctionBody(currentProgram, nf, monitor);
                    made++;
                }
            }
        }

        // leftover undefined, non-padding bytes become labelled constant data
        for (AddressRange r : l.getUndefinedRanges(exec, false, monitor)) {
            Address a = r.getMinAddress();
            while (a != null && a.compareTo(r.getMaxAddress()) <= 0) {
                byte v = mem.getByte(a);
                if (v == 0 || v == (byte) 0x90 || v == (byte) 0xCC) { a = a.next(); continue; }
                Address e = a;
                while (e.next() != null && e.next().compareTo(r.getMaxAddress()) <= 0) {
                    byte w = mem.getByte(e.next());
                    if (w == 0 || w == (byte) 0x90 || w == (byte) 0xCC) break;
                    e = e.next();
                }
                createData(a, new ArrayDataType(ByteDataType.dataType, (int) (e.subtract(a) + 1), 1));
                createLabel(a, "const_" + a, true);
                consts++;
                a = e.next();
            }
        }
        printf("FINISH records=%d joined=%d newFunctions=%d constData=%d functionsNow=%d%n", recs, joined, made, consts, fm.getFunctionCount());
    }
}
