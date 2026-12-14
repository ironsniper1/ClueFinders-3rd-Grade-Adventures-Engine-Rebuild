// Recovers C++ class layouts for Borland C++ programs (3rdadv32.exe, PreAssess.exe).
//  1. class records in .text (as in NameClasses.java): dword size, word 3, word nameOffset,
//     ..., word at +0x10 = offset of the base list: {dword baseRecord, dword baseOffset}..., 0
//  2. every function in a class namespace is decompiled; Ghidra's FillOutStructureHelper
//     collects how its first parameter (this) is used: offset -> access type
//  3. accesses that fall inside a base class move down into that base (most derived first);
//     each structure = its bases as super_<Base> components + its own fields
//     (field_0x<off>, typed int/short/byte/float/double/pointer by majority of accesses)
//  4. each method's first parameter becomes "this" typed <Class> *
//  5. vtable structures <Class>_vtbl (one slot per virtual function, typed with the function's
//     signature) and a "vtable" field at offset 0 of each class that owns a vtable
// args: <outDir> [test <class>...]   "test" only reports (run with -readOnly)
// Writes <outDir>/structs.txt
import ghidra.app.decompiler.*;
import ghidra.app.decompiler.util.FillOutStructureHelper;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.pcode.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class RecoverStructs extends GhidraScript {
    static class Cls {
        String name; long rec; int size; Address vtable;
        List<Object[]> bases = new ArrayList<>();          // {Cls, offset}
        List<Function> methods = new ArrayList<>();
        Map<Long, Map<String, Integer>> votes = new TreeMap<>();   // offset -> kind:size -> count
        StructureDataType st; Structure dbst;
        int depth = -1;
    }
    Memory mem; Map<Long, Cls> byRec = new HashMap<>(); Map<String, Cls> byName = new LinkedHashMap<>();
    DataTypeManager dtm; CategoryPath cat = new CategoryPath("/classes");

    String cstr(Address a, int max) throws Exception {
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < max; i++) { byte b = mem.getByte(a.add(i)); if (b == 0) break; if (b < 0x20 || b > 0x7e) return null; s.append((char) b); }
        return s.toString();
    }
    static String clean(String n) { return n.replace(' ', '_').replace(',', '_').replace('*', 'P').replace('&', 'R'); }
    int depth(Cls c) {
        if (c.depth >= 0) return c.depth;
        c.depth = 0;
        for (Object[] b : c.bases) c.depth = Math.max(c.depth, depth((Cls) b[0]) + 1);
        return c.depth;
    }
    String kind(DataType t) {
        if (t instanceof Pointer) return "ptr:4";
        if (t instanceof TypeDef) t = ((TypeDef) t).getBaseDataType();
        String n = t.getName().toLowerCase();
        if (n.contains("float") || n.equals("double")) return "float:" + t.getLength();
        return "int:" + t.getLength();
    }
    DataType typeFor(String k) {
        String[] p = k.split(":"); int sz = Integer.parseInt(p[1]);
        switch (p[0]) {
            case "ptr": return new PointerDataType(VoidDataType.dataType, dtm);
            case "float": return sz == 8 ? DoubleDataType.dataType : sz == 10 ? LongDoubleDataType.dataType : FloatDataType.dataType;
            default: return sz == 1 ? ByteDataType.dataType : sz == 2 ? ShortDataType.dataType : sz == 4 ? IntegerDataType.dataType
                         : sz == 8 ? LongLongDataType.dataType : new ArrayDataType(ByteDataType.dataType, sz, 1);
        }
    }

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args[0]); out.mkdirs();
        boolean test = args.length > 1 && args[1].equals("test");
        Set<String> only = new HashSet<>(); for (int i = 2; i < args.length; i++) only.add(args[i]);
        mem = currentProgram.getMemory(); dtm = currentProgram.getDataTypeManager();
        SymbolTable symt = currentProgram.getSymbolTable(); FunctionManager fm = currentProgram.getFunctionManager();
        MemoryBlock text = mem.getBlock(".text");

        // 1. class records and bases
        for (Address a = text.getStart(); a.compareTo(text.getEnd().subtract(0x40)) < 0; a = a.add(4)) {
            int sz = mem.getInt(a); short mask = mem.getShort(a.add(4)); short no = mem.getShort(a.add(6));
            if (sz <= 0 || sz > 0x100000 || (mask & 0xffff) != 3 || (no != 0x20 && no != 0x30)) continue;
            String n = cstr(a.add(no), 120);
            if (n == null || n.length() < 2 || !Character.isJavaIdentifierStart(n.charAt(0))) continue;
            n = clean(n);
            Cls c = byName.get(n);
            if (c == null) { c = new Cls(); c.name = n; c.rec = a.getOffset(); c.size = sz; byName.put(n, c); }
            byRec.put(a.getOffset(), c);
        }
        for (Cls c : byName.values()) {
            Address r = toAddr(c.rec);
            int bo = mem.getShort(r.add(0x10)) & 0xffff;
            if (bo < 0x14 || bo > 0x200) continue;
            for (int i = 0; i < 16; i++) {
                long ptr = mem.getInt(r.add(bo + 8 * i)) & 0xffffffffL;
                if (ptr == 0) break;
                Cls b = byRec.get(ptr);
                if (b == null) break;
                int off = mem.getInt(r.add(bo + 8 * i + 4));
                if (off < 0 || off + b.size > c.size || b == c) break;
                c.bases.add(new Object[] { b, off });
            }
            Symbol vs = null;
            for (Symbol s : symt.getSymbols("vtable_" + c.name, currentProgram.getGlobalNamespace())) { vs = s; break; }
            if (vs != null) c.vtable = vs.getAddress();
        }
        // methods: functions whose namespace is the class
        for (Function f : fm.getFunctions(true)) {
            Namespace ns = f.getParentNamespace();
            if (ns == null || ns.isGlobal()) continue;
            Cls c = byName.get(ns.getName());
            if (c == null) c = byName.get(clean(ns.getName()));
            if (c != null) c.methods.add(f);
        }
        int nBases = 0; for (Cls c : byName.values()) nBases += c.bases.size();
        printf("STRUCTS classes=%d withBases=%d baseLinks=%d withVtable=%d methods=%d%n", byName.size(),
            byName.values().stream().filter(c -> !c.bases.isEmpty()).count(), nBases,
            byName.values().stream().filter(c -> c.vtable != null).count(),
            byName.values().stream().mapToInt(c -> c.methods.size()).sum());

        // 2. decompile methods, collect accesses through `this`
        FillOutStructureHelper helper = new FillOutStructureHelper(currentProgram, monitor);
        DecompileOptions opts = new DecompileOptions();
        DecompInterface dec = helper.setUpDecompiler(opts);
        if (dec.getProgram() == null) dec.openProgram(currentProgram);
        int decompiled = 0, used = 0;
        Map<Function, HighFunction> highs = new HashMap<>();
        for (Cls c : byName.values()) {
            if (!only.isEmpty() && !only.contains(c.name)) continue;
            for (Function f : c.methods) {
                if (f.isThunk() || f.isExternal()) continue;
                DecompileResults r = dec.decompileFunction(f, 60, monitor);
                if (r == null || !r.decompileCompleted()) continue;
                decompiled++;
                HighFunction hf = r.getHighFunction();
                if (hf.getLocalSymbolMap().getNumParams() < 1) continue;
                HighSymbol ps = hf.getLocalSymbolMap().getParamSymbol(0);
                if (ps == null || ps.getHighVariable() == null) continue;
                FillOutStructureHelper h = new FillOutStructureHelper(currentProgram, monitor);
                Structure s;
                try { s = h.processStructure(ps.getHighVariable(), f, true, false, dec); } catch (Exception e) { continue; }
                if (s == null) continue;
                boolean any = false;
                for (Iterator<Map.Entry<Long, DataType>> it = h.getComponentMap().iterator(); it.hasNext(); ) {
                    Map.Entry<Long, DataType> e = it.next();
                    long off = e.getKey(); DataType t = e.getValue();
                    if (off < 0 || t == null || t.getLength() <= 0 || off + t.getLength() > c.size) continue;
                    c.votes.computeIfAbsent(off, k -> new HashMap<>()).merge(kind(t), 1, Integer::sum);
                    any = true;
                }
                if (any) { used++; highs.put(f, hf); }
            }
        }
        printf("STRUCTS decompiled=%d methodsWithThisAccesses=%d%n", decompiled, used);

        // 3. push accesses inside a base region down to the base (most derived first)
        List<Cls> order = new ArrayList<>(byName.values());
        order.sort((x, y) -> depth(y) - depth(x));
        for (Cls c : order) {
            for (Object[] bo : c.bases) {
                Cls b = (Cls) bo[0]; int off = (Integer) bo[1];
                for (Iterator<Map.Entry<Long, Map<String, Integer>>> it = c.votes.entrySet().iterator(); it.hasNext(); ) {
                    Map.Entry<Long, Map<String, Integer>> e = it.next();
                    long o = e.getKey();
                    if (o < off || o >= off + b.size) continue;
                    Map<String, Integer> bv = b.votes.computeIfAbsent(o - off, k -> new HashMap<>());
                    e.getValue().forEach((k, v) -> bv.merge(k, v, Integer::sum));
                    it.remove();
                }
            }
        }
        // build structures, bases first
        order.sort((x, y) -> depth(x) - depth(y));
        int fields = 0, withFields = 0;
        PrintWriter rep = new PrintWriter(new FileWriter(new File(out, "structs.txt")));
        for (Cls c : order) {
            StructureDataType st = new StructureDataType(cat, c.name, c.size, dtm);
            BitSet usedBytes = new BitSet(c.size);
            rep.printf("%s size=0x%x%s%n", c.name, c.size, c.bases.isEmpty() ? "" : " bases=" + c.bases.stream().map(b -> ((Cls) b[0]).name + "@0x" + Integer.toHexString((Integer) b[1])).reduce((p, q) -> p + "," + q).get());
            for (Object[] bo : c.bases) {
                Cls b = (Cls) bo[0]; int off = (Integer) bo[1];
                if (b.st == null || usedBytes.get(off, off + b.size).cardinality() > 0) continue;
                st.replaceAtOffset(off, b.dbst != null ? b.dbst : b.st, b.size, "super_" + b.name, "base class");
                usedBytes.set(off, off + b.size);
            }
            // own fields, most-voted first
            List<Object[]> cand = new ArrayList<>();
            for (Map.Entry<Long, Map<String, Integer>> e : c.votes.entrySet()) {
                String best = null; int bc = 0, tot = 0;
                for (Map.Entry<String, Integer> k : e.getValue().entrySet()) {
                    tot += k.getValue();
                    if (k.getValue() > bc || (k.getValue() == bc && k.getKey().startsWith("ptr"))) { bc = k.getValue(); best = k.getKey(); }
                }
                cand.add(new Object[] { e.getKey(), best, tot });
            }
            cand.sort((x, y) -> (Integer) y[2] - (Integer) x[2]);
            int own = 0;
            boolean vt = c.vtable != null && c.bases.stream().noneMatch(b -> (Integer) b[1] == 0);
            if (vt && !usedBytes.get(0, 4).isEmpty()) vt = false;
            if (vt) { st.replaceAtOffset(0, new PointerDataType(VoidDataType.dataType, dtm), 4, "vtable", "virtual function table"); usedBytes.set(0, 4); }
            for (Object[] x : cand) {
                long off = (Long) x[0]; DataType t = typeFor((String) x[1]); int len = t.getLength();
                if (off + len > c.size || usedBytes.get((int) off, (int) off + len).cardinality() > 0) continue;
                st.replaceAtOffset((int) off, t, len, String.format("field_0x%x", off), x[2] + " accesses");
                usedBytes.set((int) off, (int) off + len);
                own++;
            }
            fields += own; if (own > 0) withFields++;
            for (DataTypeComponent dc : st.getDefinedComponents())
                rep.printf("  +0x%-4x %-24s %s%n", dc.getOffset(), dc.getFieldName(), dc.getDataType().getName());
            c.st = st;
            if (!test) c.dbst = (Structure) dtm.addDataType(st, DataTypeConflictHandler.REPLACE_HANDLER);
        }
        printf("STRUCTS ownFields=%d classesWithFields=%d%n", fields, withFields);
        if (test) { rep.close(); return; }

        // 4. this parameters
        int typed = 0, failed = 0;
        for (Cls c : byName.values()) {
            Pointer pt = new PointerDataType(c.dbst, dtm);
            for (Function f : c.methods) {
                HighFunction hf = highs.get(f);
                if (hf == null) continue;
                try {
                    HighSymbol ps = hf.getLocalSymbolMap().getParamSymbol(0);
                    HighFunctionDBUtil.updateDBVariable(ps, "this", pt, SourceType.USER_DEFINED);
                    typed++;
                } catch (Exception e) {
                    try { HighFunctionDBUtil.updateDBVariable(hf.getLocalSymbolMap().getParamSymbol(0), "this_", pt, SourceType.USER_DEFINED); typed++; }
                    catch (Exception e2) { failed++; }
                }
            }
        }
        printf("STRUCTS thisTyped=%d failed=%d%n", typed, failed);

        // 5. vtables
        int vtbls = 0, slots = 0;
        for (Cls c : byName.values()) {
            if (c.vtable == null || c.dbst == null) continue;
            DataTypeComponent v0 = c.dbst.getComponentAt(0);
            if (v0 == null || !"vtable".equals(v0.getFieldName())) continue;
            StructureDataType vs = new StructureDataType(cat, c.name + "_vtbl", 0, dtm);
            Set<String> names = new HashSet<>();
            for (int i = 0; i < 400; i++) {
                Address p = c.vtable.add(4L * i);
                if (i > 0 && symt.getPrimarySymbol(p) != null && symt.getPrimarySymbol(p).getName().startsWith("vtable_")) break;
                Function f;
                try { f = fm.getFunctionAt(toAddr(mem.getInt(p) & 0xffffffffL)); } catch (Exception e) { break; }
                if (f == null) break;
                String n = f.getName().replaceAll("[^A-Za-z0-9_]", "_"), nn = n; int k = 2;
                while (!names.add(nn)) nn = n + "_" + k++;
                FunctionDefinitionDataType fd = new FunctionDefinitionDataType(f, false);
                fd.setCategoryPath(new CategoryPath("/classes/vfuncs"));
                fd.setName(c.name + "_" + nn);
                vs.add(new PointerDataType(fd, dtm), 4, nn, "slot " + i + ": " + f.getName(true) + " @ " + f.getEntryPoint());
                slots++;
            }
            if (vs.getNumComponents() == 0) continue;
            DataType vdt = dtm.addDataType(vs, DataTypeConflictHandler.REPLACE_HANDLER);
            c.dbst.replaceAtOffset(0, new PointerDataType(vdt, dtm), 4, "vtable", "virtual function table " + c.vtable);
            vtbls++;
        }
        printf("STRUCTS vtables=%d slots=%d%n", vtbls, slots);
        rep.close();
    }
}
