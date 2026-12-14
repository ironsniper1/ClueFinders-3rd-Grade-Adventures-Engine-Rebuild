// Names fields of the recovered class structures (category /classes) from evidence in the code.
// Rules, strongest first (a field takes the best-supported name of its strongest rule):
//  accessor  a method with a real name Get/Is/Has/Set<X> that touches exactly one field of
//            `this` (reads it for Get/Is/Has, writes it for Set) -> x  (e.g. GetRect -> rect)
//  apiArg    the field's value is passed to a Windows API whose parameter has a real name
//            -> that name (BitBlt(hdc, ...) -> hdc)
//  apiRet    the field is assigned the result of a Windows API -> from its return type
//            (HWND -> hwnd) or else from the API name (timeGetTime -> time)
//  type      the field is a pointer to a recovered class -> class name (RSmackerMovie * -> smackerMovie)
// Fields without evidence keep field_0x<off>. Names are made unique inside a structure, and each
// named field's comment says why. args: <outDir> [dry]   writes fieldnames.txt
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.*;
import java.io.*;
import java.util.*;
import java.util.regex.*;

public class NameFields extends GhidraScript {
    static final String[] RULES = { "accessor", "apiArg", "apiRet", "apiArgRef", "type", "embedded" };
    DataTypeManager dtm;
    Map<String, Structure> classes = new HashMap<>();
    // "Holder|offset" -> rule -> name -> count ; plus an example of evidence
    Map<String, Map<String, Map<String, Integer>>> votes = new TreeMap<>();
    Map<String, String> example = new HashMap<>();
    Map<String, Object[]> where = new HashMap<>();

    Long thisOffset(Varnode v, HighVariable thisVar, int depth) {
        if (v == null || depth > 8) return null;
        if (v.getHigh() == thisVar) return 0L;
        PcodeOp d = v.getDef();
        if (d == null) return null;
        switch (d.getOpcode()) {
            case PcodeOp.CAST: case PcodeOp.COPY: return thisOffset(d.getInput(0), thisVar, depth + 1);
            case PcodeOp.PTRSUB: case PcodeOp.INT_ADD: {
                Varnode k = d.getInput(1);
                if (!k.isConstant()) return null;
                Long b = thisOffset(d.getInput(0), thisVar, depth + 1);
                return b == null ? null : b + k.getOffset();
            }
            default: return null;
        }
    }
    Object[] holder(Structure s, long o) {
        DataTypeComponent c = s.getComponentContaining((int) o);
        if (c == null) return null;
        if (c.getFieldName() != null && c.getFieldName().startsWith("super_") && c.getDataType() instanceof Structure)
            return holder((Structure) c.getDataType(), o - c.getOffset());
        if (c.getOffset() != o || c.getFieldName() == null || c.getFieldName().equals("vtable")) return null;
        return new Object[] { s, c };
    }
    /** field loaded into v (through casts/copies), as holder key, or null */
    String loadedField(Varnode v, HighVariable thisVar, Structure me) {
        PcodeOp d = v == null ? null : v.getDef();
        while (d != null && (d.getOpcode() == PcodeOp.CAST || d.getOpcode() == PcodeOp.COPY || d.getOpcode() == PcodeOp.INT_ZEXT || d.getOpcode() == PcodeOp.INT_SEXT)) d = d.getInput(0).getDef();
        if (d == null || d.getOpcode() != PcodeOp.LOAD) return null;
        Long off = thisOffset(d.getInput(1), thisVar, 0);
        return off == null ? null : key(me, off);
    }
    String key(Structure me, long off) {
        Object[] h = holder(me, off);
        if (h == null) return null;
        String k = ((Structure) h[0]).getName() + "|" + ((DataTypeComponent) h[1]).getOffset();
        where.put(k, h);
        return k;
    }
    void vote(String k, String rule, String name, String ev) {
        if (k == null || name == null) return;
        name = name.replaceAll("[^A-Za-z0-9_]", "");
        if (name.equals("ho") || name.equals("hgdiobj") || name.equals("h")) name = "hObject";
        if (name.matches("f[0-9A-Fa-f]+|.*field.*|this|this_")) return;
        if (name.length() < 2 || name.matches("param_\\d+|.*_0x[0-9a-f]+|[a-z]Var\\d+")) return;
        votes.computeIfAbsent(k, x -> new HashMap<>()).computeIfAbsent(rule, x -> new HashMap<>()).merge(name, 1, Integer::sum);
        example.putIfAbsent(k + "|" + rule + "|" + name, ev);
    }
    static String lowerFirst(String s) {
        if (s.isEmpty()) return s;
        int i = 0; while (i + 1 < s.length() && Character.isUpperCase(s.charAt(i)) && Character.isUpperCase(s.charAt(i + 1))) i++;
        return s.substring(0, i + 1).toLowerCase() + s.substring(i + 1);
    }
    boolean isApi(Function g) {
        if (g == null) return false;
        if (g.isThunk() && g.getThunkedFunction(true) != null) g = g.getThunkedFunction(true);
        return g.isExternal();
    }
    Function resolve(Function g) { return g != null && g.isThunk() && g.getThunkedFunction(true) != null ? g.getThunkedFunction(true) : g; }
    String fromApiRet(Function g) {
        DataType rt = g.getReturnType();
        if (rt instanceof Pointer && ((Pointer) rt).getDataType() instanceof Structure) return lowerFirst(((Pointer) rt).getDataType().getName().replaceFirst("^_+", ""));
        String r = rt == null ? "" : rt.getName();
        if (r.matches("H[A-Z]+") && !r.equals("HRESULT")) return r.toLowerCase();   // HWND -> hwnd
        String n = g.getName().replaceFirst("^_+", "").replaceAll("@\\d+$", "").replaceAll("[AW]$", "");
        n = n.replaceFirst("^(Get|Create|Load|Open|Find|Alloc|Begin|Select|Set)", "");
        return n.isEmpty() ? null : lowerFirst(n);
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        boolean dry = args.length > 1 && args[1].equals("dry");
        dtm = currentProgram.getDataTypeManager();
        Category cat = dtm.getCategory(new CategoryPath("/classes"));
        for (DataType t : cat.getDataTypes()) if (t instanceof Structure && !t.getName().endsWith("_vtbl")) classes.put(t.getName(), (Structure) t);
        Pattern acc = Pattern.compile("^(Get|get|Is|is|Has|has|Set|set)_?([A-Za-z][A-Za-z0-9]*)$");
        DecompInterface dec = new DecompInterface(); dec.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        int nf = 0;
        for (Function f : fm.getFunctions(true)) {
            Parameter[] fps = f.getParameters();
            if (fps.length < 1 || !(fps[0].getDataType() instanceof Pointer)) continue;
            DataType tt = ((Pointer) fps[0].getDataType()).getDataType();
            if (!(tt instanceof Structure) || !classes.containsKey(tt.getName())) continue;
            Structure me = (Structure) tt;
            DecompileResults r = dec.decompileFunction(f, 60, monitor);
            if (r == null || !r.decompileCompleted()) continue;
            HighFunction hf = r.getHighFunction();
            HighSymbol ts = hf.getLocalSymbolMap().getParamSymbol(0);
            if (ts == null || ts.getHighVariable() == null) continue;
            HighVariable thisVar = ts.getHighVariable();
            nf++;
            Set<String> loads = new HashSet<>(), stores = new HashSet<>();
            for (Iterator<PcodeOpAST> it = hf.getPcodeOps(); it.hasNext(); ) {
                PcodeOpAST op = it.next();
                int oc = op.getOpcode();
                if (oc == PcodeOp.LOAD) { Long o = thisOffset(op.getInput(1), thisVar, 0); if (o != null) { String k = key(me, o); if (k != null) loads.add(k); } }
                if (oc == PcodeOp.STORE) {
                    Long o = thisOffset(op.getInput(1), thisVar, 0);
                    String k = o == null ? null : key(me, o);
                    if (k != null) {
                        stores.add(k);
                        // value from an API call
                        PcodeOp d = op.getInput(2).getDef();
                        while (d != null && (d.getOpcode() == PcodeOp.CAST || d.getOpcode() == PcodeOp.COPY)) d = d.getInput(0).getDef();
                        if (d != null && d.getOpcode() == PcodeOp.CALL) {
                            Function g = fm.getFunctionAt(d.getInput(0).getAddress());
                            if (isApi(g)) vote(k, "apiRet", fromApiRet(resolve(g)), "assigned " + resolve(g).getName() + "() in " + f.getName(true));
                        }
                    }
                }
                if (oc == PcodeOp.CALL) {
                    Function g = fm.getFunctionAt(op.getInput(0).getAddress());
                    if (g == null) continue;
                    if (!isApi(g)) {
                        g = resolve(g);
                        Parameter[] ip = g.getParameters();
                        if (op.getNumInputs() > 1 && ip.length > 0 && ip[0].getDataType() instanceof Pointer) {
                            DataType it2 = ((Pointer) ip[0].getDataType()).getDataType();
                            Long o = thisOffset(op.getInput(1), thisVar, 0);
                            if (o != null && o != 0 && it2 instanceof Structure && classes.containsKey(it2.getName())) {
                                String k = key(me, o);
                                java.util.regex.Matcher pm = Pattern.compile("^(?:OM)?([A-Za-z]+)_[A-Za-z]").matcher(g.getName());
                                String en = pm.find() && !pm.group(1).matches("vf\\d*|ctor|dtor|uses|helper|part|call|ctor_or") ? pm.group(1) : it2.getName().replaceAll("<.*", "").replaceFirst("^(OM|AO|R)(?=[A-Z])", "");
                                vote(k, "embedded", lowerFirst(en), "its address is `this` for " + g.getName(true) + "() in " + f.getName(true));
                            }
                        }
                        continue;
                    }
                    {
                        Function ga = resolve(g);
                        Parameter[] ap = ga.getParameters();
                        for (int i = 1; i < op.getNumInputs() && i - 1 < ap.length; i++) {
                            Long o = thisOffset(op.getInput(i), thisVar, 0);
                            if (o == null || o == 0 || !(ap[i - 1].getDataType() instanceof Pointer)) continue;
                            String pn = ap[i - 1].getName().replaceFirst("^lp(?=[a-zA-Z])", "").replaceFirst("^pp", "p").replaceFirst("^rc$", "rect");
                            vote(key(me, o), "apiArgRef", lowerFirst(pn), "its address is passed as " + ap[i - 1].getName() + " to " + ga.getName() + "() in " + f.getName(true));
                        }
                    }
                    g = resolve(g);
                    Parameter[] gp = g.getParameters();
                    for (int i = 1; i < op.getNumInputs() && i - 1 < gp.length; i++) {
                        String k = loadedField(op.getInput(i), thisVar, me);
                        if (k != null) vote(k, "apiArg", gp[i - 1].getName(), "passed as " + gp[i - 1].getName() + " to " + g.getName() + "() in " + f.getName(true));
                    }
                }
            }
            Matcher m = acc.matcher(f.getName());
            if (m.matches() && f.getSymbol().getSource() != ghidra.program.model.symbol.SourceType.DEFAULT
                && (f.getComment() == null || !f.getComment().contains("Auto name"))) {
                boolean set = m.group(1).equalsIgnoreCase("set");
                Set<String> touched = set ? stores : loads;
                Set<String> all = new HashSet<>(loads); all.addAll(stores);
                if (touched.size() == 1 && (set || stores.isEmpty()) && all.size() <= 2)
                    vote(touched.iterator().next(), "accessor", lowerFirst(m.group(2)), (set ? "written" : "read") + " by " + f.getName(true));
            }
        }
        dec.dispose();
        // type rule: pointer fields to recovered classes
        for (Structure s : classes.values())
            for (DataTypeComponent c : s.getDefinedComponents()) {
                if (!(c.getDataType() instanceof Pointer) || c.getFieldName() == null || !c.getFieldName().startsWith("field_")) continue;
                DataType p = ((Pointer) c.getDataType()).getDataType();
                if (p == null || !classes.containsKey(p.getName())) continue;
                String k = s.getName() + "|" + c.getOffset();
                where.put(k, new Object[] { s, c });
                String n = p.getName().replaceAll("<.*", "").replaceFirst("^(OM|AO|R)(?=[A-Z])", "");
                vote(k, "type", lowerFirst(n), "points to " + p.getName());
            }
        // decide and apply
        int named = 0; Map<String, Integer> byRule = new TreeMap<>();
        PrintWriter rep = new PrintWriter(new FileWriter(new File(args[0], "fieldnames.txt")));
        Map<Structure, Set<String>> usedNames = new HashMap<>();
        for (Map.Entry<String, Map<String, Map<String, Integer>>> e : votes.entrySet()) {
            Object[] h = where.get(e.getKey());
            Structure s = (Structure) h[0]; DataTypeComponent c = (DataTypeComponent) h[1];
            if (c.getFieldName() == null || !c.getFieldName().startsWith("field_")) continue;
            String rule = null, name = null; int cnt = 0, tot = 0;
            for (String rl : RULES) {
                Map<String, Integer> nv = e.getValue().get(rl);
                if (nv == null) continue;
                Map.Entry<String, Integer> best = Collections.max(nv.entrySet(), Map.Entry.comparingByValue());
                tot = nv.values().stream().mapToInt(Integer::intValue).sum();
                rule = rl; name = best.getKey(); cnt = best.getValue();
                break;
            }
            if (name == null) continue;
            Set<String> used = usedNames.computeIfAbsent(s, x -> {
                Set<String> u = new HashSet<>();
                for (DataTypeComponent d : x.getDefinedComponents()) if (d.getFieldName() != null) u.add(d.getFieldName());
                return u;
            });
            String n = name; int k = 2;
            while (used.contains(n)) n = name + "_" + k++;
            used.add(n);
            String ev = example.get(e.getKey() + "|" + rule + "|" + name);
            String why = rule + ": " + ev + (tot > 1 ? " (" + cnt + " of " + tot + " uses agree)" : "");
            rep.printf("%-40s %-24s %s%n", e.getKey(), n, why);
            if (!dry) {
                DataTypeComponent dc = s.getComponentAt(c.getOffset());
                dc.setFieldName(n);
                dc.setComment(why + (c.getComment() != null ? "; " + c.getComment() : ""));
            }
            named++; byRule.merge(rule, 1, Integer::sum);
        }
        rep.close();
        printf("NAMEFIELDS methods=%d fieldsWithEvidence=%d named=%d %s%s%n", nf, votes.size(), named, byRule, dry ? " (dry run)" : "");
    }
}
