// Gives every still auto-named function (FUN_...) a name derived from evidence in the code.
// These are NOT original names: every renamed function gets a plate comment
// "Auto name (<tier>): <evidence>", and all renames are written to <outDir>/auto_names.tsv.
// Only DEFAULT-source / FUN_ names are touched; a function inside a class namespace keeps it.
//
// Tiers, strongest evidence first (a function takes the first tier that applies):
//  shape    tiny functions whose whole body says what they do: do_nothing, return_<n>,
//           get_field_<off> / set_field_<off> (load/store one field of the object), jmp_<target>
//  api      wraps imported APIs: wrap_<Api> (one API, small) or api_<A>_<B> (only APIs)
//  string   uses a distinctive string: str_<text>
//  global   uses a named global: uses_<global>
//  call     propagation rounds over the call graph, until nothing changes:
//             call_<g>      small function whose only call is to named g
//             uses_<g>      calls named functions; g = the most specific one (fewest callers)
//             part_of_<c>   only called from named function c
//  rest     what is left (no calls, strings or named data): a description of its body, e.g.
//           leaf_fpu_<n>, leaf_loop_<n>, leaf_<n> (n = instruction count), or calls_unnamed_<n>
// usage: -postScript NameAuto.java <outDir>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
import java.util.regex.*;

public class NameAuto extends GhidraScript {
    static final Pattern AUTO = Pattern.compile("^(FUN|SUB|thunk_FUN)_[0-9a-fA-F:]+$");
    static final Pattern GEN = Pattern.compile("^(call|uses|part_of|jmp|wrap|api|str|leaf|leaf_fpu|leaf_loop|calls_unnamed)_");
    static final int GENERIC = 40;
    Listing listing; ReferenceManager rm; FunctionManager fm; SymbolTable st;
    Map<Function, String> tierOf = new HashMap<>();
    PrintWriter log;
    Map<String, Integer> counts = new TreeMap<>();

    boolean auto(Function f) {
        if (f.isExternal() || f.isThunk()) return false;
        return AUTO.matcher(f.getName()).matches();
    }
    /** the name to build on: plain name, class kept as prefix, generated prefixes not doubled */
    String base(Function g) {
        if (g.isThunk() && g.getThunkedFunction(true) != null) g = g.getThunkedFunction(true);
        String n = g.getName();
        if (!g.isExternal()) n = n.replaceFirst("^((uses|call|part_of|jmp|helper|callback_of|entry_of)_)+", "").replaceFirst("_\\d+$", "");
        Namespace ns = g.getParentNamespace();
        if (ns != null && !ns.isGlobal() && !(ns instanceof Library) && !g.isExternal()) n = ns.getName() + "_" + n;
        return n;
    }
    static String clean(String s) {
        s = s.replaceAll("[^A-Za-z0-9_]+", "_").replaceAll("_+", "_").replaceAll("^_|_$", "");
        // collapse repeated runs: vtable_OMLink_vtable_OMLink -> vtable_OMLink
        for (String prev = null; !s.equals(prev); ) { prev = s; s = s.replaceAll("(^|_)((?:[A-Za-z0-9]+_){0,3}[A-Za-z0-9]+)_\\2(?=_|$)", "$1$2"); }
        if (s.length() > 56) s = s.substring(0, 56).replaceAll("_$", "");
        return s;
    }
    List<Instruction> instrs(Function f) {
        List<Instruction> l = new ArrayList<>();
        for (Instruction i : listing.getInstructions(f.getBody(), true)) l.add(i);
        return l;
    }
    boolean isExt(Function g) {
        if (g.isExternal()) return true;
        Function t = g.isThunk() ? g.getThunkedFunction(true) : null;
        return t != null && t.isExternal();
    }
    String extName(Function g) { Function t = g.isThunk() ? g.getThunkedFunction(true) : g; return t.getName(); }
    List<Function> calls(Function f) {           // in call order, with repeats
        List<Function> l = new ArrayList<>();
        for (Instruction i : listing.getInstructions(f.getBody(), true)) {
            if (!i.getFlowType().isCall()) continue;
            for (Reference r : i.getReferencesFrom()) {
                if (!r.getReferenceType().isCall()) continue;
                Function g = fm.getFunctionAt(r.getToAddress());
                if (g == null) { Symbol s = st.getPrimarySymbol(r.getToAddress()); if (s != null && s.isExternal()) g = (Function) s.getObject(); }
                if (g == null) { // indirect call through an import pointer
                    Data d = listing.getDataAt(r.getToAddress());
                    if (d != null && d.isPointer() && d.getValue() instanceof Address) g = fm.getFunctionAt((Address) d.getValue());
                }
                if (g != null) l.add(g);
            }
            // CALL dword ptr [import]
            for (Reference r : i.getReferencesFrom()) {
                if (r.getReferenceType().isCall()) continue;
                Symbol s = st.getPrimarySymbol(r.getToAddress());
                if (s == null) continue;
                Data d = listing.getDataAt(r.getToAddress());
                if (d != null && d.isPointer()) {
                    Object v = d.getValue();
                    if (v instanceof Address) { Function g = fm.getFunctionAt((Address) v); if (g != null && isExt(g)) l.add(g); }
                }
            }
        }
        return l;
    }
    String bestString(Function f) {
        String best = null; int score = 0;
        for (Instruction i : listing.getInstructions(f.getBody(), true)) {
            for (Reference r : i.getReferencesFrom()) {
                Data d = listing.getDataAt(r.getToAddress());
                if (d == null || !d.hasStringValue()) continue;
                Object v = d.getValue(); if (v == null) continue;
                String s = v.toString();
                int letters = s.replaceAll("[^A-Za-z]", "").length();
                if (letters < 5) continue;
                if (letters > score) { score = letters; best = s; }
            }
        }
        return best;
    }
    String namedGlobal(Function f) {
        for (Instruction i : listing.getInstructions(f.getBody(), true)) {
            for (Reference r : i.getReferencesFrom()) {
                if (!r.getReferenceType().isData()) continue;
                Symbol s = st.getPrimarySymbol(r.getToAddress());
                if (s == null || s.getSource() == SourceType.DEFAULT) continue;
                String n = s.getName();
                if (n.startsWith("DAT_") || n.startsWith("PTR_") || n.startsWith("s_") || n.startsWith("u_") || n.startsWith("LAB_")
                    || n.startsWith("switch") || n.startsWith("case") || n.startsWith("const_") || n.startsWith("align_")) continue;
                if (fm.getFunctionAt(r.getToAddress()) != null) continue;
                Data d = listing.getDataAt(r.getToAddress());
                if (d != null && d.hasStringValue()) continue;
                return n;
            }
        }
        return null;
    }

    boolean rename(Function f, String name, String tier, String evidence) throws Exception {
        name = clean(name);
        if (name.isEmpty()) return false;
        Namespace ns = f.getParentNamespace();
        String n = name; int k = 2;
        while (!st.getSymbols(n, ns).isEmpty()) n = name + "_" + k++;
        String old = f.getName(true);
        f.getSymbol().setName(n, SourceType.ANALYSIS);
        String line = "Auto name (" + tier + "): " + evidence;
        String c = f.getComment();
        f.setComment(c == null || c.isEmpty() ? line : c + "\n" + line);
        tierOf.put(f, tier);
        counts.merge(tier, 1, Integer::sum);
        log.printf("%s\t%s\t%s\t%s\t%s%n", f.getEntryPoint(), old, f.getName(true), tier, evidence.replace('\t', ' ').replace('\n', ' '));
        return true;
    }

    String hex(long v) { return v < 0 ? "m" + Long.toHexString(-v) : "0x" + Long.toHexString(v); }

    /** tier "shape": the whole body says what it does */
    boolean shape(Function f, List<Instruction> in) throws Exception {
        if (in.isEmpty()) return false;
        Instruction last = in.get(in.size() - 1);
        String lm = last.getMnemonicString();
        if (in.size() == 1 && lm.startsWith("RET")) return rename(f, "do_nothing", "shape", "body is a single RET");
        if (in.size() == 1 && lm.equals("JMP")) {
            Reference[] rs = last.getReferencesFrom();
            for (Reference r : rs) { Function g = fm.getFunctionAt(r.getToAddress()); if (g != null && g != f && !auto(g)) return rename(f, "jmp_" + base(g), "shape", "body is JMP " + g.getName(true)); }
            return false;
        }
        if (!lm.startsWith("RET") || in.size() > 4) return false;
        for (Instruction i : in) if (i.getFlowType().isCall() || i.getFlowType().isJump()) return false;
        Instruction p = in.get(in.size() - 2 >= 0 ? in.size() - 2 : 0);
        String s = p.toString();
        if (in.size() == 2 && (s.equals("XOR EAX,EAX") || s.equals("SUB EAX,EAX"))) return rename(f, "return_0", "shape", s + "; RET");
        Matcher m = Pattern.compile("^MOV EAX,(0x[0-9a-f]+|\\d+)$").matcher(s);
        if (in.size() == 2 && m.matches()) return rename(f, "return_" + m.group(1), "shape", s + "; RET");
        m = Pattern.compile("^MOV E?AX,(dword|word|byte) ptr \\[E[A-Z]X( \\+ (0x[0-9a-f]+))?\\]$").matcher(s);
        if (m.matches()) return rename(f, "get_field_" + (m.group(3) == null ? "0x0" : m.group(3)), "shape", "returns one field: " + s);
        m = Pattern.compile("^MOV (dword|word|byte) ptr \\[E[A-Z]X( \\+ (0x[0-9a-f]+))?\\],(E?[A-Z]X|[A-D]L|0x[0-9a-f]+|\\d+)$").matcher(s);
        if (m.matches()) return rename(f, "set_field_" + (m.group(3) == null ? "0x0" : m.group(3)), "shape", "stores one field: " + s);
        return false;
    }

    @Override
    protected void run() throws Exception {
        listing = currentProgram.getListing(); rm = currentProgram.getReferenceManager();
        fm = currentProgram.getFunctionManager(); st = currentProgram.getSymbolTable();
        File out = new File(getScriptArgs()[0]); out.mkdirs();
        log = new PrintWriter(new FileWriter(new File(out, "auto_names.tsv")));
        log.println("entry\told\tnew\ttier\tevidence");
        List<Function> todo = new ArrayList<>();
        for (Function f : fm.getFunctions(true)) if (auto(f)) todo.add(f);
        int start = todo.size();

        // 1. shape, api, string, global
        for (Function f : new ArrayList<>(todo)) {
            List<Instruction> in = instrs(f);
            if (shape(f, in)) { todo.remove(f); continue; }
            List<Function> cs = calls(f);
            List<Function> ext = new ArrayList<>(), internal = new ArrayList<>();
            for (Function g : cs) (isExt(g) ? ext : internal).add(g);
            LinkedHashSet<String> apis = new LinkedHashSet<>(); for (Function g : ext) apis.add(extName(g));
            long size = f.getBody().getNumAddresses();
            if (apis.size() == 1 && internal.isEmpty() && size <= 96) { rename(f, "wrap_" + apis.iterator().next(), "api", "small, its only call is the import " + apis.iterator().next()); todo.remove(f); continue; }
            String s = bestString(f);
            if (s != null) { rename(f, "str_" + s, "string", "uses the string \"" + (s.length() > 80 ? s.substring(0, 80) + "…" : s) + "\""); todo.remove(f); continue; }
            if (!apis.isEmpty() && internal.isEmpty()) {
                Iterator<String> it = apis.iterator(); String a = it.next(), b = it.hasNext() ? it.next() : null;
                rename(f, "api_" + a + (b != null ? "_" + b : ""), "api", "only calls imports: " + String.join(", ", apis)); todo.remove(f); continue;
            }
            String g = namedGlobal(f);
            if (g != null) { rename(f, "uses_" + g, "global", "uses the named global " + g); todo.remove(f); }
        }
        // 2. call-graph propagation. Callees with more than GENERIC callers (operator new/delete, the
        //    Borland exception-frame setup...) say little, so they are used only after every other
        //    rule has run dry ("generic" phase).
        boolean generic = false;
        for (int round = 1; round <= 60; round++) {
            int changed = 0;
            for (Function f : new ArrayList<>(todo)) {
                List<Function> cs = calls(f);
                List<Function> named = new ArrayList<>();
                for (Function g : cs) if (g != f && !auto(g) && !"rest".equals(tierOf.get(g))) named.add(g);
                Set<Function> distinct = new LinkedHashSet<>(cs);
                int n = instrs(f).size();
                if (distinct.size() == 1 && named.size() > 0 && n <= 16) {
                    Function g = named.get(0);
                    if (rename(f, "call_" + base(g), "call", "small (" + n + " instructions), only calls " + g.getName(true))) { todo.remove(f); changed++; continue; }
                }
                Function best = null; int bc = Integer.MAX_VALUE;
                for (Function g : new LinkedHashSet<>(named)) {
                    int c = isExt(g) ? 39 : rm.getReferenceCountTo(g.getEntryPoint());
                    if (c < bc) { bc = c; best = g; }
                }
                if (best != null && bc <= GENERIC) {
                    String nm = isExt(best) ? extName(best) : base(best);
                    if (rename(f, "uses_" + nm, "call", "calls " + best.getName(true) + " (the most specific of " + new LinkedHashSet<>(named).size() + " named callees)")) { todo.remove(f); changed++; continue; }
                }
                Set<Function> callers = f.getCallingFunctions(monitor);
                List<Function> namedCallers = new ArrayList<>();
                for (Function c : callers) if (c != f && !auto(c) && !"rest".equals(tierOf.get(c))) namedCallers.add(c);
                if (callers.size() == 1 && namedCallers.size() == 1) {
                    Function c = namedCallers.get(0);
                    if (rename(f, "part_of_" + base(c), "call", "only called from " + c.getName(true))) { todo.remove(f); changed++; continue; }
                }
                if (namedCallers.size() >= 2 && namedCallers.size() * 2 >= callers.size()) {
                    // shared helper: name it after its two most specific named callers
                    namedCallers.sort(Comparator.comparingInt(c -> rm.getReferenceCountTo(c.getEntryPoint())));
                    Function a = namedCallers.get(0), b = namedCallers.get(1);
                    String ba = base(a), bb = base(b);
                    if (rename(f, "helper_" + (ba.equals(bb) ? ba : ba + "_" + bb), "call", "called from " + namedCallers.size() + " named functions (of " + callers.size() + " callers), e.g. " + a.getName(true) + ", " + b.getName(true))) { todo.remove(f); changed++; continue; }
                }
                // address taken: a callback stored by a named function, or an entry of a labelled table
                for (Reference r : rm.getReferencesTo(f.getEntryPoint())) {
                    if (r.getReferenceType().isCall() || r.getReferenceType().isJump()) continue;
                    Function c = fm.getFunctionContaining(r.getFromAddress());
                    if (c != null && c != f && !auto(c) && !"rest".equals(tierOf.get(c))) {
                        if (rename(f, "callback_of_" + base(c), "call", "its address is taken in " + c.getName(true) + " at " + r.getFromAddress())) { todo.remove(f); changed++; }
                        break;
                    }
                    Data d = listing.getDataContaining(r.getFromAddress());
                    if (c == null && d != null) {
                        Symbol s = st.getPrimarySymbol(d.getAddress());
                        if (s != null && s.getSource() != SourceType.DEFAULT) {
                            if (rename(f, "entry_of_" + s.getName(), "call", "its address is in the table " + s.getName() + " at " + r.getFromAddress())) { todo.remove(f); changed++; }
                            break;
                        }
                    }
                }
                if (!todo.contains(f)) continue;
                if (generic && best != null) {
                    String nm = isExt(best) ? extName(best) : base(best);
                    if (rename(f, "uses_" + nm, "call", "calls " + best.getName(true) + " (a common function with " + bc + " callers; no more specific evidence)")) { todo.remove(f); changed++; }
                }
            }
            printf("NAMEAUTO round %d named=%d%s%n", round, changed, generic ? " (generic)" : "");
            if (changed == 0) { if (generic) break; generic = true; }
            else if (generic) generic = false;      // new names may unlock specific evidence again
        }
        // 3. rest: describe the body
        // describe what the body touches: globals read/written, fields of a pointer, float math, loops,
        // block moves/fills, and whether it computes a return value
        for (Function f : new ArrayList<>(todo)) {
            List<Instruction> in = instrs(f);
            boolean fpu = false, loop = false, call = false, blockMove = false, blockFill = false, ret = false;
            int gRead = 0, gWrite = 0, fRead = 0, fWrite = 0;
            for (Instruction i : in) {
                String m = i.getMnemonicString(), s = i.toString();
                if (m.startsWith("F")) fpu = true;
                if (s.contains("MOVS")) blockMove = true;
                if (s.contains("STOS")) blockFill = true;
                if (m.startsWith("LOOP")) loop = true;
                if (i.getFlowType().isCall()) call = true;
                if (i.getFlowType().isJump() && i.getFlows().length > 0 && i.getFlows()[0].compareTo(i.getAddress()) < 0) loop = true;
                for (Reference r : i.getReferencesFrom()) {
                    if (!r.getReferenceType().isData()) continue;
                    if (r.getReferenceType().isWrite()) gWrite++; else if (r.getReferenceType().isRead()) gRead++;
                }
                if (s.matches(".*ptr \\[E(AX|BX|CX|DX|SI|DI)( [+-] 0x[0-9a-f]+)?\\].*")) {
                    if (s.matches("^(MOV|MOVSX|MOVZX|AND|OR|ADD|SUB|INC|DEC|XOR) (dword|word|byte) ptr.*")) fWrite++; else fRead++;
                }
                if (s.startsWith("MOV EAX,") || s.startsWith("XOR EAX,EAX") || s.startsWith("LEA EAX,") || s.startsWith("MOVZX EAX") || s.startsWith("MOVSX EAX")) ret = true;
            }
            List<String> parts = new ArrayList<>();
            if (blockMove) parts.add("copy"); if (blockFill) parts.add("fill");
            if (fpu) parts.add("fpu");
            if (gWrite > 0) parts.add("set_globals"); else if (gRead > 0) parts.add("read_globals");
            if (fWrite > 0) parts.add("write_fields"); else if (fRead > 0) parts.add("read_fields");
            if (loop) parts.add("loop");
            if (ret && parts.isEmpty()) parts.add("compute");
            String what = parts.isEmpty() ? "small" : String.join("_", parts.subList(0, Math.min(3, parts.size())));
            boolean noref = rm.getReferenceCountTo(f.getEntryPoint()) == 0;
            String nm = (noref ? "unreferenced_" : "") + (call ? "calls_unnamed_" : "leaf_") + what;
            String ev = (noref ? "nothing references it directly (reached by computed address, or dead code), in block "
                    + currentProgram.getMemory().getBlock(f.getEntryPoint()).getName() + "; " : "")
                + (call ? "calls only functions with no evidence yet" : "no calls, strings or named data") + "; " + in.size() + " instructions"
                + "; globals read/written " + gRead + "/" + gWrite + ", pointer fields read/written " + fRead + "/" + fWrite
                + (fpu ? ", floating point" : "") + (loop ? ", loop" : "") + (blockMove ? ", block copy" : "") + (blockFill ? ", block fill" : "");
            rename(f, nm, "rest", ev);
            todo.remove(f);
        }
        log.close();
        printf("NAMEAUTO start=%d %s left=%d%n", start, counts, todo.size());
    }
}
