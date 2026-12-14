// Survey of Borland class type records and vtables, to learn their layout.
// Class record: dword size, word mask (0x0003 = class), word nameOffset, ... name at +nameOffset.
// Prints records, and for vtable-like pointer arrays in data blocks, the dwords before them.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class RttiSurvey extends GhidraScript {
    Memory mem;
    String cstr(Address a, int max) throws Exception {
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < max; i++) { byte b = mem.getByte(a.add(i)); if (b == 0) break; if (b < 0x20 || b > 0x7e) return null; s.append((char) b); }
        return s.toString();
    }
    @Override
    public void run() throws Exception {
        mem = currentProgram.getMemory();
        MemoryBlock text = mem.getBlock(".text");
        Map<Long, String> classes = new TreeMap<>();
        int shown = 0;
        for (Address a = text.getStart(); a.compareTo(text.getEnd().subtract(0x40)) < 0; a = a.add(4)) {
            int size = mem.getInt(a); short mask = mem.getShort(a.add(4)); short nameOff = mem.getShort(a.add(6));
            if (size <= 0 || size > 0x100000 || (mask & 0xffff) != 0x0003 || (nameOff != 0x20 && nameOff != 0x30)) continue;
            String name = cstr(a.add(nameOff), 80);
            if (name == null || name.length() < 2 || !Character.isJavaIdentifierStart(name.charAt(0))) continue;
            classes.put(a.getOffset(), name);
            if (shown++ < 12) {
                StringBuilder hex = new StringBuilder();
                for (int i = 0; i < nameOff; i += 4) hex.append(String.format("%08x ", mem.getInt(a.add(i))));
                printf("CLASS %s size=0x%x nameOff=0x%x %s | %s%n", a, size, nameOff, name, hex);
            }
        }
        printf("CLASSES found=%d%n", classes.size());

        // vtables: runs of >=2 function pointers in initialized non-exec blocks, referenced from code
        FunctionManager fm = currentProgram.getFunctionManager();
        int vt = 0, withTi = 0; Map<Integer, Integer> tiAt = new TreeMap<>();
        for (MemoryBlock b : mem.getBlocks()) {
            if (b.isExecute() || !b.isInitialized()) continue;
            Address a = b.getStart();
            while (a.compareTo(b.getEnd().subtract(8)) < 0) {
                int n = 0; Address p = a;
                while (p.compareTo(b.getEnd().subtract(4)) < 0) {
                    long v = mem.getInt(p) & 0xffffffffL;
                    Address t; try { t = toAddr(v); } catch (Exception e) { break; }
                    if (fm.getFunctionAt(t) == null) break;
                    n++; p = p.add(4);
                }
                if (n >= 2 && currentProgram.getReferenceManager().hasReferencesTo(a)) {
                    vt++;
                    // look back up to 16 dwords for a pointer to a class record
                    for (int k = 1; k <= 16; k++) {
                        Address q = a.subtract(4L * k);
                        long v = mem.getInt(q) & 0xffffffffL;
                        if (classes.containsKey(v)) { withTi++; tiAt.merge(-4 * k, 1, Integer::sum); break; }
                    }
                    a = p;
                } else a = a.add(4);
            }
        }
        printf("VTABLES candidates=%d withClassPtrBefore=%d offsets=%s%n", vt, withTi, tiAt);

        // how do code references reach class records? (sample)
        ReferenceManager rm = currentProgram.getReferenceManager();
        int sample = 0;
        for (Long off : classes.keySet()) {
            Address a = toAddr(off);
            for (Reference r : rm.getReferencesTo(a)) {
                if (sample++ > 15) break;
                Instruction i = getInstructionAt(r.getFromAddress());
                Function f = getFunctionContaining(r.getFromAddress());
                printf("REF %s <- %s %s in %s%n", classes.get(off), r.getFromAddress(), i == null ? ("data:" + getDataContaining(r.getFromAddress())) : i.toString(), f == null ? "-" : f.getName());
            }
        }
    }
}
