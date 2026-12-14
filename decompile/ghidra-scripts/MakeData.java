// Defines byte/word arrays by hand. args: addr@len@byte|word@label (cmd.exe splits on commas) ...
// Anything already there (code, data, functions starting inside) is cleared first.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class MakeData extends GhidraScript {
    @Override
    public void run() throws Exception {
        Listing l = currentProgram.getListing();
        FunctionManager fm = currentProgram.getFunctionManager();
        int n = 0;
        for (String spec : getScriptArgs()) {
            String[] p = spec.split("@");
            Address a = toAddr(p[0]);
            int len = Integer.decode(p[1]);
            boolean word = p[2].equals("word");
            Address b = a.add(len - 1);
            List<Function> fs = new ArrayList<>();
            for (Function f : fm.getFunctions(new AddressSet(a, b), true)) fs.add(f);
            for (Function f : fs) fm.removeFunction(f.getEntryPoint());
            l.clearCodeUnits(a, b, false);
            DataType t = word ? new ArrayDataType(WordDataType.dataType, len / 2, 2) : new ArrayDataType(ByteDataType.dataType, len, 1);
            createData(a, t);
            if (p.length > 3) createLabel(a, p[3], true);
            n++;
        }
        printf("MAKEDATA defined=%d%n", n);
    }
}
