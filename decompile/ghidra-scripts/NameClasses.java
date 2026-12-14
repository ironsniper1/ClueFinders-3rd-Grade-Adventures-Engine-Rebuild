// Names Borland C++ classes, vtables and methods from the class records the
// compiler left in .text.
//  class record (in .text): dword size, word 0x0003, word nameOffset(0x20|0x30), ..., name
//  vtable (in data): dword at vtable-12 points to the class record
// Results:
//  typeinfo_<Class>, vtable_<Class> labels; a Ghidra class namespace per class;
//  each virtual method -> <Class>::vf<slot> in the class that introduces it
//  (a function shared by several vtables goes to the smallest class using it,
//  which is normally the base class); functions storing a vtable pointer into
//  an object -> <Class>::ctor_or_dtor. Only auto-named (FUN_...) functions are renamed.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class NameClasses extends GhidraScript {
    Memory mem;

    String cstr(Address a, int max) throws Exception {
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < max; i++) { byte b = mem.getByte(a.add(i)); if (b == 0) break; if (b < 0x20 || b > 0x7e) return null; s.append((char) b); }
        return s.toString();
    }

    static String clean(String n) { return n.replace(' ', '_').replace(',', '_').replace('*', 'P').replace('&', 'R'); }

    boolean autoNamed(Function f) {
        return f.getSymbol().getSource() == SourceType.DEFAULT || f.getName().startsWith("FUN_");
    }

    @Override
    public void run() throws Exception {
        mem = currentProgram.getMemory();
        SymbolTable st = currentProgram.getSymbolTable();
        FunctionManager fm = currentProgram.getFunctionManager();
        ReferenceManager rm = currentProgram.getReferenceManager();
        MemoryBlock text = mem.getBlock(".text");

        // 1. class records
        Map<Long, String> cls = new HashMap<>(); Map<String, Integer> size = new HashMap<>();
        for (Address a = text.getStart(); a.compareTo(text.getEnd().subtract(0x40)) < 0; a = a.add(4)) {
            int sz = mem.getInt(a); short mask = mem.getShort(a.add(4)); short no = mem.getShort(a.add(6));
            if (sz <= 0 || sz > 0x100000 || (mask & 0xffff) != 3 || (no != 0x20 && no != 0x30)) continue;
            String n = cstr(a.add(no), 120);
            if (n == null || n.length() < 2 || !Character.isJavaIdentifierStart(n.charAt(0))) continue;
            n = clean(n);
            cls.put(a.getOffset(), n); size.merge(n, sz, Math::min);
            st.createLabel(a, "typeinfo_" + n, SourceType.ANALYSIS).setPrimary();
        }

        // 2. vtables
        Map<Function, List<String[]>> uses = new LinkedHashMap<>();   // function -> (class, slot)
        Map<Long, String> vtables = new HashMap<>();
        for (MemoryBlock b : mem.getBlocks()) {
            if (b.isExecute() || !b.isInitialized()) continue;
            Address a = b.getStart().add(12);
            while (a.compareTo(b.getEnd().subtract(8)) < 0) {
                long ti = mem.getInt(a.subtract(12)) & 0xffffffffL;
                String c = cls.get(ti);
                if (c == null || !rm.hasReferencesTo(a)) { a = a.add(4); continue; }
                int slot = 0; Address p = a;
                while (p.compareTo(b.getEnd().subtract(4)) < 0) {
                    Address t; try { t = toAddr(mem.getInt(p) & 0xffffffffL); } catch (Exception e) { break; }
                    Function f = fm.getFunctionAt(t);
                    if (f == null) break;
                    if (slot > 0 && rm.hasReferencesTo(p) && cls.containsKey(mem.getInt(p.subtract(12)) & 0xffffffffL)) break; // next vtable
                    uses.computeIfAbsent(f, k -> new ArrayList<>()).add(new String[] { c, Integer.toString(slot) });
                    slot++; p = p.add(4);
                }
                if (slot > 0) {
                    vtables.put(a.getOffset(), c);
                    st.createLabel(a, "vtable_" + c, SourceType.ANALYSIS).setPrimary();
                }
                a = slot > 0 ? p : a.add(4);
            }
        }

        // 3. virtual methods
        int methods = 0;
        for (Map.Entry<Function, List<String[]>> e : uses.entrySet()) {
            Function f = e.getKey();
            if (!autoNamed(f) || f.isThunk()) continue;
            String[] best = null;
            for (String[] u : e.getValue())
                if (best == null || size.getOrDefault(u[0], 1 << 30) < size.getOrDefault(best[0], 1 << 30)) best = u;
            Namespace ns = st.getOrCreateNameSpace(currentProgram.getGlobalNamespace(), best[0], SourceType.ANALYSIS);
            try {
                f.setParentNamespace(ns);
                f.setName("vf" + best[1] + (e.getValue().size() > 1 ? "_shared" + e.getValue().size() : ""), SourceType.ANALYSIS);
                methods++;
            } catch (Exception ex) { printf("skip %s: %s%n", f.getEntryPoint(), ex.getMessage()); }
        }

        // 4. functions that store a vtable pointer: constructors / destructors
        // which vtables each function stores into an object (not into a stack temporary)
        Map<Function, Set<String>> stores = new LinkedHashMap<>();
        for (Map.Entry<Long, String> v : vtables.entrySet()) {
            for (Reference r : rm.getReferencesTo(toAddr(v.getKey()))) {
                Instruction i = getInstructionAt(r.getFromAddress());
                if (i == null || !i.getMnemonicString().equals("MOV") || !i.getDefaultOperandRepresentation(0).startsWith("dword ptr")) continue;
                String dst = i.getDefaultOperandRepresentation(0);
                if (dst.contains("EBP") || dst.contains("ESP")) continue;   // temporary object on the stack
                Function f = getFunctionContaining(r.getFromAddress());
                if (f == null) continue;
                stores.computeIfAbsent(f, k -> new TreeSet<>()).add(v.getValue());
            }
        }
        int ctors = 0, creators = 0;
        for (Map.Entry<Function, Set<String>> e : stores.entrySet()) {
            Function f = e.getKey();
            if (!autoNamed(f) || uses.containsKey(f)) continue;
            if (e.getValue().size() == 1) {
                Namespace ns = st.getOrCreateNameSpace(currentProgram.getGlobalNamespace(), e.getValue().iterator().next(), SourceType.ANALYSIS);
                String base = "ctor_or_dtor", nm = base; int k = 2;
                while (!st.getSymbols(nm, ns).isEmpty()) nm = base + "_" + k++;
                try { f.setParentNamespace(ns); f.setName(nm, SourceType.ANALYSIS); ctors++; }
                catch (Exception ex) { printf("skip %s: %s%n", f.getEntryPoint(), ex.getMessage()); }
            } else {
                String c = f.getComment();
                f.setComment((c == null ? "" : c + "\n") + "Builds objects of: " + String.join(", ", e.getValue()));
                creators++;
            }
        }
        printf("NAMECLASSES multiClassBuilders(commented)=%d%n", creators);
        printf("NAMECLASSES classes=%d vtables=%d virtualMethods=%d ctorsOrDtors=%d%n", cls.size(), vtables.size(), methods, ctors);

        try (PrintWriter o = new PrintWriter(new FileWriter(new File(getScriptArgs()[0], "classes.txt")))) {
            TreeMap<String, Long> byName = new TreeMap<>();
            for (Map.Entry<Long, String> c : cls.entrySet()) byName.put(c.getValue(), c.getKey());
            for (Map.Entry<String, Long> c : byName.entrySet()) {
                String vt = "";
                for (Map.Entry<Long, String> v : vtables.entrySet()) if (v.getValue().equals(c.getKey())) vt = String.format(" vtable=%08x", v.getKey());
                o.printf("%-50s size=0x%-5x typeinfo=%08x%s%n", c.getKey(), size.get(c.getKey()), c.getValue(), vt);
            }
        }
    }
}
