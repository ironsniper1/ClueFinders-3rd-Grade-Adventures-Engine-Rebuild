// Prints code units (instructions or data) in [start, end), with the function each belongs to.
// usage: -postScript Disasm.java <start> <end>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

public class Disasm extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] a = getScriptArgs();
        AddressSet r = new AddressSet(toAddr(a[0]), toAddr(a[1]).subtract(1));
        for (CodeUnit cu : currentProgram.getListing().getCodeUnits(r, true)) {
            Function f = getFunctionContaining(cu.getAddress());
            Function e = getFunctionAt(cu.getAddress());
            String lbl = cu.getLabel();
            println(String.format("DIS %s %-4s %-28s %s%s", cu.getAddress(), e != null ? "FUN>" : "", cu.toString(),
                f == null ? "-" : f.getName(), lbl != null ? "  [" + lbl + "]" : ""));
        }
    }
}
