// Gives hint names to still auto-named (FUN_...) functions:
//  wrap_<Api>      small function (<= 64 bytes) that calls exactly one imported API
//  uses_<string>   function that references a distinctive string (the longest
//                  readable one, >= 5 letters); e.g. uses_Unable_to_open_file
// These are hints, not original names. Writes hint_names.txt.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class NameByUse extends GhidraScript {
    boolean auto(Function f) { return f.getName().startsWith("FUN_") || f.getSymbol().getSource() == SourceType.DEFAULT; }

    String sanitize(String s) {
        StringBuilder b = new StringBuilder();
        for (char c : s.toCharArray()) {
            if (Character.isLetterOrDigit(c)) b.append(c);
            else if (b.length() > 0 && b.charAt(b.length() - 1) != '_') b.append('_');
            if (b.length() >= 40) break;
        }
        while (b.length() > 0 && b.charAt(b.length() - 1) == '_') b.setLength(b.length() - 1);
        return b.toString();
    }

    @Override
    public void run() throws Exception {
        FunctionManager fm = currentProgram.getFunctionManager();
        ReferenceManager rm = currentProgram.getReferenceManager();
        Listing l = currentProgram.getListing();
        SymbolTable st = currentProgram.getSymbolTable();
        Map<String, Integer> used = new HashMap<>();
        int wraps = 0, strs = 0;
        try (PrintWriter o = new PrintWriter(new FileWriter(new File(getScriptArgs()[0], "hint_names.txt")))) {
            for (Function f : fm.getFunctions(true)) {
                if (!auto(f) || f.isThunk()) continue;
                String best = null, api = null; int apis = 0;
                for (Instruction i : l.getInstructions(f.getBody(), true)) {
                    for (Reference r : i.getReferencesFrom()) {
                        Address t = r.getToAddress();
                        if (r.getReferenceType().isCall()) {
                            Function c = fm.getFunctionAt(t);
                            if (c != null && c.isThunk()) c = c.getThunkedFunction(true);
                            if (c != null && c.isExternal()) { apis++; api = c.getName(); }
                            continue;
                        }
                        // indirect call through the import table: CALL dword ptr [IAT]
                        Symbol s = st.getPrimarySymbol(t);
                        if (s != null && s.getSymbolType() == SymbolType.LABEL && i.getFlowType().isCall() && s.isExternalEntryPoint() == false
                                && s.getParentNamespace().isExternal()) { apis++; api = s.getName(); continue; }
                        Data d = l.getDataAt(t);
                        if (d != null && d.hasStringValue()) {
                            String v = String.valueOf(d.getValue());
                            int letters = 0; for (char c : v.toCharArray()) if (Character.isLetter(c)) letters++;
                            if (letters >= 5 && letters * 2 >= v.length() && (best == null || v.length() > best.length())) best = v;
                        }
                    }
                }
                String nm = null;
                if (apis == 1 && f.getBody().getNumAddresses() <= 64) { nm = "wrap_" + sanitize(api); wraps++; }
                else if (best != null) { String s = sanitize(best); if (s.length() >= 4) { nm = "uses_" + s; strs++; } }
                if (nm == null) continue;
                int n = used.merge(nm, 1, Integer::sum);
                String unique = n == 1 ? nm : nm + "_" + n;
                try {
                    f.setName(unique, SourceType.ANALYSIS);
                    o.printf("%s  %s%n", f.getEntryPoint(), unique);
                } catch (Exception e) { }
            }
        }
        printf("NAMEBYUSE wrappers=%d byString=%d%n", wraps, strs);
    }
}
