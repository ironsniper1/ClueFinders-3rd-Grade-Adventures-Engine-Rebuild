// Prints the decompiled C of the named functions ("Class::name" or "name"), up to N lines each.
// usage: -postScript Decomp1.java <lines> <name>...
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;

public class Decomp1 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String[] a = getScriptArgs();
        int max = Integer.parseInt(a[0]);
        DecompInterface d = new DecompInterface(); d.openProgram(currentProgram);
        for (int i = 1; i < a.length; i++) {
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                if (!f.getName(true).equals(a[i]) && !f.getName().equals(a[i])) continue;
                DecompileResults r = d.decompileFunction(f, 60, monitor);
                String[] lines = r.getDecompiledFunction() == null ? new String[] { "(failed)" } : r.getDecompiledFunction().getC().split("\n");
                println("C ==== " + f.getName(true));
                for (int k = 0; k < Math.min(max, lines.length); k++) println("C " + lines[k]);
                break;
            }
        }
    }
}
