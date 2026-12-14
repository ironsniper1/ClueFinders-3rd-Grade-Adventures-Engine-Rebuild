// Lists references from outside [start, end) into it, and the functions inside it.
// usage: -postScript RefsInto.java <start> <end>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

public class RefsInto extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] a = getScriptArgs();
        Address s = toAddr(a[0]), e = toAddr(a[1]);
        AddressSet r = new AddressSet(s, e.subtract(1));
        int n = 0;
        ReferenceManager rm = currentProgram.getReferenceManager();
        for (Address to : rm.getReferenceDestinationIterator(r, true)) {
            for (Reference ref : rm.getReferencesTo(to)) {
                if (r.contains(ref.getFromAddress())) continue;
                Function f = getFunctionContaining(ref.getFromAddress());
                println(String.format("REFIN %s <- %s %s (%s)", to, ref.getFromAddress(), ref.getReferenceType(), f == null ? "-" : f.getName()));
                n++;
            }
        }
        for (Function f : currentProgram.getFunctionManager().getFunctions(r, true))
            println(String.format("FUNCIN %s %s size=%d", f.getEntryPoint(), f.getName(), f.getBody().getNumAddresses()));
        println("REFSINTO total=" + n);
    }
}
