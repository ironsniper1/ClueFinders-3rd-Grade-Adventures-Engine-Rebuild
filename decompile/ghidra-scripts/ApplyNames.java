// Applies names matched from the 4th Grade build. args: plan.tsv (entry, name, mode, method, old)
//  rename : sets the name; "Class::method" goes into that class/namespace (created if missing)
//  comment: keeps the current name and adds "4th Grade name: X" to the plate comment
// Every changed function also gets a plate comment line saying where the name came from.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.util.exception.DuplicateNameException;
import java.nio.file.*;
import java.util.*;

public class ApplyNames extends GhidraScript {
    static String unq(String s) { return s.length() >= 2 && s.startsWith("\"") && s.endsWith("\"") ? s.substring(1, s.length() - 1) : s; }

    Namespace ns(String path) throws Exception {
        Namespace cur = currentProgram.getGlobalNamespace();
        SymbolTable st = currentProgram.getSymbolTable();
        for (String part : path.split("::")) {
            Namespace n = st.getNamespace(part, cur);
            if (n == null) n = st.createNameSpace(cur, part, SourceType.ANALYSIS);
            cur = n;
        }
        return cur;
    }

    void addPlate(Function f, String line) {
        String c = f.getComment();
        if (c != null && c.contains(line)) return;
        f.setComment(c == null || c.isEmpty() ? line : c + "\n" + line);
    }

    @Override
    public void run() throws Exception {
        List<String> lines = Files.readAllLines(Paths.get(getScriptArgs()[0]));
        // optional 2nd arg: where the names come from, e.g. "the game (3rdadv32.exe)"
        String src = getScriptArgs().length > 1 ? getScriptArgs()[1].replace('_', ' ') : "the 4th Grade build";
        int renamed = 0, commented = 0, dup = 0, missing = 0;
        for (String line : lines.subList(1, lines.size())) {
            String[] c = line.split("\t", -1);
            Address a = toAddr(unq(c[0]));
            String name = unq(c[1]), mode = unq(c[2]), method = unq(c[3]);
            Function f = getFunctionAt(a);
            if (f == null) { missing++; continue; }
            if (mode.equals("rename")) {
                int k = name.lastIndexOf("::");
                Namespace n = k < 0 ? currentProgram.getGlobalNamespace() : ns(name.substring(0, k));
                String base = k < 0 ? name : name.substring(k + 2);
                String old = f.getName(true);
                try { f.getSymbol().setNameAndNamespace(base, n, SourceType.ANALYSIS); }
                catch (DuplicateNameException e) { f.getSymbol().setNameAndNamespace(base + "_" + a.toString(), n, SourceType.ANALYSIS); dup++; }
                addPlate(f, "Name from " + src + " (" + method + " match); was " + old);
                renamed++;
            } else {
                addPlate(f, "Name in " + src + ": " + name + " (" + method + " match)");
                commented++;
            }
        }
        printf("APPLYNAMES renamed=%d commented=%d duplicateNames=%d missing=%d%n", renamed, commented, dup, missing);
    }
}
