// For each function name pattern match (regex arg 1), prints its references: type, from, containing function or data label.
// usage: -postScript RefsTo.java <regex> [max]
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;

public class RefsTo extends GhidraScript {
    @Override
    protected void run() throws Exception {
        String re = getScriptArgs()[0];
        int max = getScriptArgs().length > 1 ? Integer.parseInt(getScriptArgs()[1]) : 20, n = 0;
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (!f.getName().matches(re)) continue;
            StringBuilder sb = new StringBuilder();
            for (Reference r : currentProgram.getReferenceManager().getReferencesTo(f.getEntryPoint())) {
                Function c = getFunctionContaining(r.getFromAddress());
                Data d = getDataContaining(r.getFromAddress());
                Symbol s = d != null ? getSymbolAt(d.getAddress()) : null;
                sb.append(String.format(" [%s %s %s]", r.getReferenceType(), r.getFromAddress(), c != null ? c.getName(true) : s != null ? "data:" + s.getName() : "-"));
            }
            println("REFSTO " + f.getEntryPoint() + " " + f.getName() + sb);
            if (++n >= max) break;
        }
    }
}
