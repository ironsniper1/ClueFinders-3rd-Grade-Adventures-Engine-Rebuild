// Prints code units and owning functions in a range: args start end
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;

public class Peek extends GhidraScript {
    @Override
    public void run() throws Exception {
        Address s = toAddr(getScriptArgs()[0]), e = toAddr(getScriptArgs()[1]);
        CodeUnitIterator it = currentProgram.getListing().getCodeUnits(new AddressSet(s, e), true);
        while (it.hasNext()) {
            CodeUnit cu = it.next();
            Function f = getFunctionContaining(cu.getAddress());
            StringBuilder refs = new StringBuilder();
            for (Reference r : getReferencesTo(cu.getAddress())) refs.append(r.getFromAddress()).append(":").append(r.getReferenceType()).append(" ");
            printf("PEEK %s len=%d %-40s fn=%s refs=%s%n", cu.getAddress(), cu.getLength(), cu.toString(),
                    f == null ? "-" : f.getName() + "@" + f.getEntryPoint(), refs);
        }
    }
}
