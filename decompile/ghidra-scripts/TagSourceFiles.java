// Adds "Source file: x.cpp" to the comment of every function that references
// an embedded source path (left by assert/trace macros). Writes source_files.txt.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class TagSourceFiles extends GhidraScript {
    @Override
    public void run() throws Exception {
        Listing l = currentProgram.getListing();
        Map<String, Set<String>> byFile = new TreeMap<>();
        int tagged = 0;
        for (Data d : l.getDefinedData(true)) {
            if (!d.hasStringValue()) continue;
            String v = String.valueOf(d.getValue());
            if (!v.matches("(?i).*\\.(cpp|c|h|hpp)$")) continue;
            String file = v.substring(Math.max(v.lastIndexOf('\\'), v.lastIndexOf('/')) + 1).toLowerCase();
            for (Reference r : getReferencesTo(d.getAddress())) {
                Function f = getFunctionContaining(r.getFromAddress());
                if (f == null) continue;
                String c = f.getComment() == null ? "" : f.getComment();
                if (!c.contains("Source file: " + file)) {
                    f.setComment((c.isEmpty() ? "" : c + "\n") + "Source file: " + file + "  (from " + v + ")");
                    tagged++;
                }
                byFile.computeIfAbsent(file, k -> new TreeSet<>()).add(f.getEntryPoint() + " " + f.getName(true));
            }
        }
        try (PrintWriter o = new PrintWriter(new FileWriter(new File(getScriptArgs()[0], "source_files.txt")))) {
            for (Map.Entry<String, Set<String>> e : byFile.entrySet()) {
                o.println("== " + e.getKey());
                for (String s : e.getValue()) o.println("  " + s);
            }
        }
        printf("SOURCEFILES files=%d functionsTagged=%d%n", byFile.size(), tagged);
    }
}
