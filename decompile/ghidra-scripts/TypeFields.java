// Gives pointer fields of the recovered class structures (category /classes) their class type.
// Evidence: in a method of class C, the value loaded from this->field (offset o) is passed as the
// first argument (`this`) to a method of class X. All votes for (C, o) are combined: a field is
// typed only with at least 2 votes and when one voted class is (a base of) every voted class;
// that base wins, since a field's declared type is normally the base. The field becomes X *.
// Works on the class that actually holds the field (fields of an embedded super_<Base> are set
// in <Base>). Base links come from the embedded super_ components.
// args: <outDir>   writes fieldtypes.txt
import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.*;
import java.io.*;
import java.util.*;

public class TypeFields extends GhidraScript {
    DataTypeManager dtm;
    Map<String, Structure> classes = new HashMap<>();
    Map<String, String> parent = new HashMap<>();          // class -> base at offset 0 (first super_)

    Structure cls(String n) { return classes.get(n); }
    boolean isBase(String b, String d) {                    // b is d or an ancestor of d
        for (String x = d; x != null; x = parent.get(x)) if (x.equals(b)) return true;
        for (DataTypeComponent c : classes.get(d).getDefinedComponents())   // other bases too
            if (c.getFieldName() != null && c.getFieldName().startsWith("super_") && c.getDataType() instanceof Structure
                && classes.containsKey(c.getDataType().getName()) && isBase(b, c.getDataType().getName())) return true;
        return false;
    }
    /** offset of a this-relative address expression, or null */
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
    /** the field (holder class, offset in holder) at offset o of class c, descending into super_ */
    Object[] holder(Structure s, long o) {
        DataTypeComponent c = s.getComponentContaining((int) o);
        if (c == null) return null;
        if (c.getFieldName() != null && c.getFieldName().startsWith("super_") && c.getDataType() instanceof Structure)
            return holder((Structure) c.getDataType(), o - c.getOffset());
        if (c.getOffset() != o || c.getLength() != 4) return null;
        return new Object[] { s, c };
    }

    @Override
    protected void run() throws Exception {
        dtm = currentProgram.getDataTypeManager();
        Category cat = dtm.getCategory(new CategoryPath("/classes"));
        if (cat == null) { println("FIELDTYPES no /classes category"); return; }
        for (DataType t : cat.getDataTypes()) if (t instanceof Structure && !t.getName().endsWith("_vtbl")) classes.put(t.getName(), (Structure) t);
        for (Structure s : classes.values()) {
            DataTypeComponent c0 = s.getComponentAt(0);
            if (c0 != null && c0.getFieldName() != null && c0.getFieldName().startsWith("super_")) parent.put(s.getName(), c0.getDataType().getName());
        }
        // undo earlier runs: fields typed by this script go back to void *
        int reset = 0;
        for (Structure s : classes.values())
            for (DataTypeComponent c : s.getDefinedComponents())
                if (c.getComment() != null && c.getComment().startsWith("points to ")) {
                    s.replaceAtOffset(c.getOffset(), new PointerDataType(VoidDataType.dataType, dtm), 4, c.getFieldName(), null);
                    reset++;
                }
        printf("FIELDTYPES reset=%d%n", reset);
        // votes: "Holder|offset" -> class -> count
        Map<String, Map<String, Integer>> votes = new TreeMap<>();
        Map<String, Object[]> where = new HashMap<>();
        DecompInterface dec = new DecompInterface(); dec.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        int nf = 0;
        for (Function f : fm.getFunctions(true)) {
            Parameter[] fps = f.getParameters();
            if (fps.length < 1) continue;
            DataType pt = fps[0].getDataType();
            if (!(pt instanceof Pointer) || !(((Pointer) pt).getDataType() instanceof Structure)) continue;
            Structure me = (Structure) ((Pointer) pt).getDataType();
            if (!classes.containsKey(me.getName())) continue;
            DecompileResults r = dec.decompileFunction(f, 60, monitor);
            if (r == null || !r.decompileCompleted()) continue;
            HighFunction hf = r.getHighFunction();
            HighSymbol ts = hf.getLocalSymbolMap().getParamSymbol(0);
            if (ts == null || ts.getHighVariable() == null) continue;
            HighVariable thisVar = ts.getHighVariable();
            nf++;
            for (Iterator<PcodeOpAST> it = hf.getPcodeOps(); it.hasNext(); ) {
                PcodeOpAST op = it.next();
                if (op.getOpcode() != PcodeOp.CALL || op.getNumInputs() < 2) continue;
                Function g = fm.getFunctionAt(op.getInput(0).getAddress());
                if (g == null) continue;
                if (g.isThunk() && g.getThunkedFunction(true) != null) g = g.getThunkedFunction(true);
                Parameter[] gps = g.getParameters();
                if (gps.length < 1) continue;
                DataType gt = gps[0].getDataType();
                if (!(gt instanceof Pointer) || !(((Pointer) gt).getDataType() instanceof Structure)) continue;
                String x = ((Pointer) gt).getDataType().getName();
                if (!classes.containsKey(x)) continue;
                // argument 1 must be LOAD(this + off)
                Varnode a = op.getInput(1);
                PcodeOp d = a.getDef();
                while (d != null && (d.getOpcode() == PcodeOp.CAST || d.getOpcode() == PcodeOp.COPY)) d = d.getInput(0).getDef();
                if (d == null || d.getOpcode() != PcodeOp.LOAD) continue;
                Long off = thisOffset(d.getInput(1), thisVar, 0);
                if (off == null) continue;
                Object[] h = holder(me, off);
                if (h == null) continue;
                Structure hs = (Structure) h[0]; DataTypeComponent hc = (DataTypeComponent) h[1];
                String key = hs.getName() + "|" + hc.getOffset();
                votes.computeIfAbsent(key, k -> new HashMap<>()).merge(x, 1, Integer::sum);
                where.put(key, h);
            }
        }
        dec.dispose();
        int typed = 0, conflicts = 0;
        PrintWriter rep = new PrintWriter(new FileWriter(new File(getScriptArgs()[0], "fieldtypes.txt")));
        for (Map.Entry<String, Map<String, Integer>> e : votes.entrySet()) {
            Map<String, Integer> v = e.getValue();
            String pick = null;
            for (String c : v.keySet()) { boolean all = true; for (String d : v.keySet()) if (!isBase(c, d)) { all = false; break; } if (all) { pick = c; break; } }
            int tot = v.values().stream().mapToInt(Integer::intValue).sum();
            if (pick != null && tot < 2) { rep.printf("%s  SKIP (1 vote) %s%n", e.getKey(), v); continue; }
            if (pick == null) { conflicts++; rep.printf("%s  CONFLICT %s%n", e.getKey(), v); continue; }
            Object[] h = where.get(e.getKey());
            Structure hs = (Structure) h[0]; DataTypeComponent hc = (DataTypeComponent) h[1];
            String fname = hc.getFieldName();
            hs.replaceAtOffset(hc.getOffset(), new PointerDataType(classes.get(pick), dtm), 4, fname,
                "points to " + pick + " (passed as `this` to its methods " + tot + "x)");
            typed++;
            rep.printf("%s  -> %s *   %s%n", e.getKey(), pick, v);
        }
        rep.close();
        printf("FIELDTYPES methods=%d fieldsWithVotes=%d typed=%d conflicts=%d%n", nf, votes.size(), typed, conflicts);
    }
}
