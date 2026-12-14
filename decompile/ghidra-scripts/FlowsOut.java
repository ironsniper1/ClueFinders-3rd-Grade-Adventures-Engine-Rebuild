// Prints instructions in [start,end] whose flow or reference goes outside initialized memory,
// or whose address is >= arg 2 if given. args: start end
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

public class FlowsOut extends GhidraScript {
    @Override
    public void run() throws Exception {
        Address s = toAddr(getScriptArgs()[0]), e = toAddr(getScriptArgs()[1]);
        var mem = currentProgram.getMemory();
        for (Instruction i : currentProgram.getListing().getInstructions(new AddressSet(s, e), true)) {
            for (Address t : i.getFlows())
                if (!mem.getAllInitializedAddressSet().contains(t)) println("FLOWOUT " + i.getAddress() + " " + i + " -> " + t);
            Address ft = i.getFallThrough();
            if (ft != null && !mem.getAllInitializedAddressSet().contains(ft)) println("FALLOUT " + i.getAddress() + " " + i + " -> " + ft);
            for (Reference r : i.getReferencesFrom())
                if (r.getReferenceType().isFlow() && !mem.getAllInitializedAddressSet().contains(r.getToAddress()))
                    println("REFOUT " + i.getAddress() + " " + i + " -> " + r.getToAddress() + " " + r.getReferenceType());
        }
    }
}
