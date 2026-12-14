// Removes the functions at the given addresses (args) and clears their code,
// so Finish.java can label the bytes as data.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

public class DropToData extends GhidraScript {
    @Override
    public void run() throws Exception {
        int n = 0;
        for (String s : getScriptArgs()) {
            Function f = getFunctionAt(toAddr(s));
            if (f == null) { printf("DROP no function at %s%n", s); continue; }
            AddressSetView body = f.getBody();
            removeFunction(f);
            for (AddressRange r : body) currentProgram.getListing().clearCodeUnits(r.getMinAddress(), r.getMaxAddress(), false);
            n++;
        }
        printf("DROP removed=%d%n", n);
    }
}
