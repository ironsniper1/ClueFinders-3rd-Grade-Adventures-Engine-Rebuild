// Pass 3 of code recovery for the Borland C++ build of 3rdadv32.exe.
//  1. Switch tables: for every "JMP dword ptr [reg*4 + table]" whose table
//     Ghidra did not resolve, read the table, add the case references,
//     disassemble the cases and grow the owning function.
//  2. Pointer-only code: undefined/loose bytes referenced by a pointer (DATA
//     ref) that disassemble cleanly and do not look like Borland type or
//     exception records become functions.
//  3. Borland RTTI / exception-table records left in .text are defined as
//     data (byte arrays labelled bcc_rtti_* / bcc_ehtab_*), so they count as
//     identified data rather than unknown bytes.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.lang.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;
import java.util.*;

public class Recover3 extends GhidraScript {
    /** 32-bit program: the Win32-only junk checks apply */
    boolean wide() { return currentProgram.getDefaultPointerSize() >= 4; }
    Listing l; Memory mem; FunctionManager fm; BookmarkManager bm; ReferenceManager rm;
    AddressSet exec = new AddressSet();

    boolean isPad(byte v) { return v == 0 || v == (byte) 0x90 || v == (byte) 0xCC; }
    /** an error bookmark in s that means bad bytes. In 16-bit code, "conflicting data" only means the
     *  flow ran into bytes Ghidra had already guessed were data (often strings in a code segment). */
    boolean hasError(AddressSetView s) {
        boolean w16 = currentProgram.getDefaultPointerSize() < 4;
        for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).intersect(s).getAddresses(true))
            for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR))
                if (!(w16 && b.getComment() != null && (b.getComment().contains("conflicting data") || b.getComment().contains("non-existing memory")))) return true;
        return false;
    }
    AddressSet bodies() {
        AddressSet s = new AddressSet();
        for (Function f : fm.getFunctions(true)) s.add(f.getBody());
        return s;
    }

    AddressSetView disasm(Address a) {
        if (l.getInstructionAt(a) != null) return new AddressSet(a);
        if (l.getDefinedDataContaining(a) != null || l.getInstructionContaining(a) != null) return null;
        DisassembleCommand cmd = new DisassembleCommand(a, null, true);
        cmd.applyTo(currentProgram, monitor);
        AddressSetView made = cmd.getDisassembledAddressSet();
        if (made == null || made.isEmpty()) return null;
        if (hasError(made) || looksWrong(made)) { undo(made); return null; }
        return made;
    }

    void undo(AddressSetView s) {
        for (AddressRange r : s) l.clearCodeUnits(r.getMinAddress(), r.getMaxAddress(), false);
        try { bm.removeBookmarks(s, BookmarkType.ERROR, monitor); } catch (Exception e) { }
    }

    /** instructions a 1996 Borland Win32 program does not contain */
    boolean looksWrong(AddressSetView s) {
        for (Instruction i : l.getInstructions(s, true)) {
            String m = i.getMnemonicString();
            if ((m.startsWith("IN") && !m.equals("INC") && !m.equals("INT3") && !m.equals("INT")) || m.startsWith("OUT")
                    || m.equals("HLT") || m.equals("ARPL") || m.equals("BOUND") || (wide() && (m.equals("LES") || m.equals("LDS")))
                    || m.equals("SALC") || m.equals("AAM") || m.equals("AAD") || m.equals("DAA") || m.equals("DAS")
                    || m.equals("AAA") || m.equals("AAS") || m.equals("INTO") || (wide() && m.equals("RETF")) || m.equals("IRET")
                    || (wide() && (m.equals("CLI") || m.equals("STI"))))
                return true;
            if (i.getPrototype().hasDelaySlots()) return true;
        }
        return false;
    }

    /** Borland type descriptor (04 00 00 00 xx 00 0C 00 ptr name) or exception table (n 00 00 00 03 00 20|30 00) */
    boolean bccRecord(Address a) throws Exception { return BccRecords.isRecord(mem, exec, a); }

    int tables = 0, cases = 0, ptrFuncs = 0, records = 0;

    void resolveSwitches() throws Exception {
        for (Instruction ins : l.getInstructions(exec, true)) {
            if (!ins.getMnemonicString().equals("JMP") || !ins.getFlowType().isComputed()) continue;
            Object[] ops = ins.getOpObjects(0);
            Scalar base = null; boolean scaled4 = false;
            for (Object o : ops) {
                if (o instanceof Scalar) {
                    Scalar sc = (Scalar) o;
                    if (sc.getUnsignedValue() == 4) scaled4 = true; else base = sc;
                }
            }
            if (!wide() && base != null && !scaled4) { resolveSwitch16(ins, base); continue; }
            if (!wide() && base == null) { resolveRegJump16(ins); continue; }
            if (base == null || !scaled4) continue;
            boolean known = false;
            for (Reference r : ins.getReferencesFrom()) if (r.getReferenceType().isComputed() && r.getReferenceType().isJump()) known = true;
            if (known) continue;
            Address tab = toAddr(base.getUnsignedValue());
            Function owner = fm.getFunctionContaining(ins.getAddress());
            if (owner == null || !mem.contains(tab)) continue;
            List<Address> targets = new ArrayList<>();
            Address p = tab;
            while (targets.size() < 2048) {
                if (!mem.contains(p.add(3))) break;
                Address t = toAddr(mem.getInt(p) & 0xffffffffL);
                if (!exec.contains(t)) break;
                if (Math.abs(t.subtract(ins.getAddress())) > 0x20000) break;
                if (!targets.isEmpty() && l.getInstructionContaining(p) != null) break;
                if (!targets.isEmpty() && rm.hasReferencesTo(p) && !p.equals(tab)) break; // next table starts
                targets.add(t);
                p = p.add(4);
            }
            if (targets.size() < 2) continue;
            l.clearCodeUnits(tab, p.subtract(1), false);
            createData(tab, new ArrayDataType(PointerDataType.dataType, targets.size(), 4));
            createLabel(tab, "switchTable_" + ins.getAddress(), true);
            for (Address t : new LinkedHashSet<>(targets)) {
                ins.addMnemonicReference(t, RefType.COMPUTED_JUMP, SourceType.ANALYSIS);
                if (disasm(t) != null) cases++;
            }
            CreateFunctionCmd.fixupFunctionBody(currentProgram, owner, monitor);
            tables++;
        }
    }

    /** 16-bit Borland switch: [cmp reg,N ; ja default ;] shl bx,1 ; jmp word ptr cs:[bx+table].
     *  The table holds near offsets in the instruction's own segment. */
    void resolveSwitch16(Instruction ins, Scalar base) throws Exception {
        for (Reference r : ins.getReferencesFrom()) if (r.getReferenceType().isComputed() && r.getReferenceType().isJump()) return;
        if (!(ins.getAddress() instanceof SegmentedAddress)) return;
        SegmentedAddress ia = (SegmentedAddress) ins.getAddress();
        SegmentedAddressSpace sp = (SegmentedAddressSpace) ia.getAddressSpace();
        int seg = ia.getSegment();
        MemoryBlock blk = mem.getBlock(ia);
        Function owner = fm.getFunctionContaining(ia);
        if (blk == null || owner == null) return;
        Address tab = sp.getAddress(seg, (int) base.getUnsignedValue());
        if (!blk.contains(tab)) return;
        // case count from a CMP with an immediate shortly before
        int count = -1;
        Instruction p = ins;
        for (int k = 0; k < 6 && p != null; k++) {
            p = l.getInstructionBefore(p.getAddress());
            if (p == null) break;
            if (p.getMnemonicString().equals("CMP")) {
                for (Object o : p.getOpObjects(1)) if (o instanceof Scalar) count = (int) ((Scalar) o).getUnsignedValue() + 1;
                break;
            }
        }
        List<Address> targets = new ArrayList<>();
        Address q = tab;
        int max = count > 0 && count <= 512 ? count : 512;
        while (targets.size() < max) {
            if (!blk.contains(q.add(1))) break;
            int off = mem.getShort(q) & 0xffff;
            Address t = sp.getAddress(seg, off);
            if (!blk.contains(t) || isPad(mem.getByte(t))) { if (count > 0) return; break; }
            if (count <= 0 && !targets.isEmpty() && l.getInstructionContaining(q) != null) break;
            targets.add(t);
            q = q.add(2);
        }
        if (targets.size() < 2) return;
        l.clearCodeUnits(tab, q.subtract(1), false);
        try { bm.removeBookmarks(new AddressSet(tab, q.subtract(1)), BookmarkType.ERROR, monitor); } catch (Exception e) { }
        createData(tab, new ArrayDataType(WordDataType.dataType, targets.size(), 2));
        createLabel(tab, "switchTable_" + ia.toString().replace(':', '_'), true);
        for (Address t : new LinkedHashSet<>(targets)) {
            ins.addMnemonicReference(t, RefType.COMPUTED_JUMP, SourceType.ANALYSIS);
            Function stray = fm.getFunctionAt(t);
            if (stray != null && !stray.equals(owner)) {
                boolean called = false;
                for (Reference r : rm.getReferencesTo(t)) if (r.getReferenceType().isCall()) called = true;
                if (!called) fm.removeFunction(t);
            }
            if (disasm(t) != null) cases++;
        }
        CreateFunctionCmd.fixupFunctionBody(currentProgram, owner, monitor);
        // tell the decompiler the cases, or it guesses its own (wrong) table
        Function now = fm.getFunctionContaining(ia);
        if (now != null) {
            try { new ghidra.program.model.pcode.JumpTable(ia, new ArrayList<>(new LinkedHashSet<>(targets)), true, 0).writeOverride(now); }
            catch (Exception e) { printf("jumptable override failed at %s: %s%n", ia, e.getMessage()); }
        }
        tables++;
    }

    /** 16-bit: "mov reg, word ptr cs:[bx+T] ; jmp reg". T is a table of near offsets in this segment;
     *  it ends where another instruction's reference starts the next table (or at a bad entry). */
    void resolveRegJump16(Instruction ins) throws Exception {
        for (Reference r : ins.getReferencesFrom()) if (r.getReferenceType().isComputed() && r.getReferenceType().isJump()) return;
        if (!(ins.getAddress() instanceof SegmentedAddress)) return;
        Object[] jo = ins.getOpObjects(0);
        if (jo.length != 1 || !(jo[0] instanceof Register)) return;
        Register reg = (Register) jo[0];
        Instruction prev = l.getInstructionBefore(ins.getAddress());
        if (prev == null || !prev.getMnemonicString().equals("MOV")) return;
        Object[] d = prev.getOpObjects(0);
        if (d.length != 1 || !reg.equals(d[0])) return;
        Address tab = null;
        for (Reference r : prev.getReferencesFrom()) if (r.getReferenceType().isRead()) tab = r.getToAddress();
        if (tab == null) {
            for (Object o : prev.getOpObjects(1)) if (o instanceof Scalar) {
                SegmentedAddress ia = (SegmentedAddress) ins.getAddress();
                tab = ((SegmentedAddressSpace) ia.getAddressSpace()).getAddress(ia.getSegment(), (int) ((Scalar) o).getUnsignedValue());
            }
        }
        if (tab == null) return;
        SegmentedAddress ia = (SegmentedAddress) ins.getAddress();
        SegmentedAddressSpace sp = (SegmentedAddressSpace) ia.getAddressSpace();
        MemoryBlock blk = mem.getBlock(ia);
        Function owner = fm.getFunctionContaining(ia);
        if (blk == null || owner == null || !blk.contains(tab)) return;
        List<Address> targets = new ArrayList<>();
        Address q = tab;
        while (targets.size() < 256 && blk.contains(q.add(1))) {
            if (!targets.isEmpty() && rm.hasReferencesTo(q)) break;
            int off = mem.getShort(q) & 0xffff;
            Address t = sp.getAddress(ia.getSegment(), off);
            if (!blk.contains(t) || isPad(mem.getByte(t))) break;
            if (Math.abs(t.subtract(ia)) > 0x4000) break;
            targets.add(t); q = q.add(2);
        }
        if (targets.size() < 2) return;
        clearForData(tab, q.subtract(1));
        createData(tab, new ArrayDataType(WordDataType.dataType, targets.size(), 2));
        createLabel(tab, "jumpTable_" + ia.toString().replace(':', '_'), true);
        for (Address t : new LinkedHashSet<>(targets)) {
            ins.addMnemonicReference(t, RefType.COMPUTED_JUMP, SourceType.ANALYSIS);
            Function stray = fm.getFunctionAt(t);
            if (stray != null && !stray.equals(owner)) {
                boolean called = false;
                for (Reference r : rm.getReferencesTo(t)) if (r.getReferenceType().isCall()) called = true;
                if (!called && stray.getSymbol().getSource() != SourceType.IMPORTED) fm.removeFunction(t);
            }
            if (disasm(t) != null) cases++;
        }
        CreateFunctionCmd.fixupFunctionBody(currentProgram, owner, monitor);
        Function now = fm.getFunctionContaining(ia);
        if (now != null) {
            try { new ghidra.program.model.pcode.JumpTable(ia, new ArrayList<>(new LinkedHashSet<>(targets)), true, 0).writeOverride(now); }
            catch (Exception e) { printf("jumptable override failed at %s: %s%n", ia, e.getMessage()); }
        }
        tables++;
    }

    /** clear [a,b] so it can become data: functions that start inside it are removed first */
    void clearForData(Address a, Address b) throws Exception {
        for (Function f : new ArrayList<Function>((Collection<Function>) toList(fm.getFunctions(new AddressSet(a, b), true))))
            if (f.getSymbol().getSource() != SourceType.IMPORTED) fm.removeFunction(f.getEntryPoint());
        l.clearCodeUnits(a, b, false);
        try { bm.removeBookmarks(new AddressSet(a, b), BookmarkType.ERROR, monitor); } catch (Exception e) { }
    }
    static Collection<Function> toList(Iterable<Function> it) { List<Function> r = new ArrayList<>(); for (Function f : it) r.add(f); return r; }

    /** 16-bit: bytes the code reads with "mov r8/r16, cs:[reg+T]" that are still undefined are a lookup
     *  table; it runs until the next referenced address or defined code unit (max 256 entries). */
    int readTables = 0;
    void readTables16() throws Exception {
        for (Instruction ins : l.getInstructions(exec, true)) {
            if (!ins.getMnemonicString().equals("MOV")) continue;
            for (Reference r : ins.getReferencesFrom()) {
                if (!r.getReferenceType().isRead()) continue;
                Address t = r.getToAddress();
                if (!exec.contains(t) || l.getUndefinedDataAt(t) == null || fm.getFunctionContaining(t) != null) continue;
                boolean bytes = ins.getOperandType(1) != 0 && ins.getDefaultOperandRepresentation(1).startsWith("byte");
                int unit = bytes ? 1 : 2, n = 0;
                Address q = t;
                while (n < 256 && exec.contains(q.add(unit - 1)) && l.getUndefinedDataAt(q) != null && (unit == 1 || l.getUndefinedDataAt(q.add(1)) != null)) {
                    if (n > 0 && rm.hasReferencesTo(q)) break;
                    n++; q = q.add(unit);
                }
                if (n < 2) continue;
                createData(t, new ArrayDataType(bytes ? ByteDataType.dataType : WordDataType.dataType, n, unit));
                createLabel(t, "table_" + t.toString().replace(':', '_'), true);
                readTables++;
            }
        }
    }

    /** 16-bit: tables of near offsets (dispatch tables, e.g. in thunk-compiler output) sitting in
     *  undefined bytes. A run of >= 8 strictly increasing words that all point inside the same
     *  segment, at bytes that are not padding and not inside the run, is taken as a table; each
     *  entry gets a data reference, so pointerOnlyCode() turns its targets into code. */
    int offsetTables = 0;
    void offsetTables16() throws Exception {
        for (AddressRange r : l.getUndefinedRanges(exec, false, monitor)) {
            Address x = r.getMinAddress();
            // allow the table to start one byte before the range (its first byte may look like padding)
            Address prev = x.previous();
            if (prev != null && mem.contains(prev) && l.getUndefinedDataAt(prev) != null) x = prev;
            while (x != null && x.compareTo(r.getMaxAddress()) <= 0) {
                if (!(x instanceof SegmentedAddress)) return;
                SegmentedAddress sx = (SegmentedAddress) x;
                SegmentedAddressSpace sp = (SegmentedAddressSpace) sx.getAddressSpace();
                MemoryBlock blk = mem.getBlock(x);
                long segSize = blk.getSize();
                List<Address> targets = new ArrayList<>();
                Address q = x; int last = -1;
                while (blk.contains(q.add(1)) && l.getUndefinedDataAt(q) != null && l.getUndefinedDataAt(q.add(1)) != null) {
                    int v = mem.getShort(q) & 0xffff;
                    if (v <= last || v >= segSize) break;
                    Address t = sp.getAddress(sx.getSegment(), v);
                    if (!blk.contains(t) || isPad(mem.getByte(t))) break;
                    if (t.compareTo(x) >= 0 && t.compareTo(q.add(1)) <= 0) break;
                    targets.add(t); last = v; q = q.add(2);
                }
                if (targets.size() >= 8) {
                    createData(x, new ArrayDataType(WordDataType.dataType, targets.size(), 2));
                    createLabel(x, "offsetTable_" + x.toString().replace(':', '_'), true);
                    Address e = x;
                    for (Address t : targets) { rm.addMemoryReference(e, t, RefType.DATA, SourceType.ANALYSIS, 0); e = e.add(2); }
                    offsetTables++;
                    x = q;
                    continue;
                }
                x = x.next();
            }
        }
    }

    void pointerOnlyCode() throws Exception {
        AddressSet gaps = exec.subtract(bodies());
        for (Address x : rm.getReferenceDestinationIterator(gaps, true)) {
            if (fm.getFunctionAt(x) != null || l.getDefinedDataContaining(x) != null) continue;
            if (bccRecord(x)) continue;
            boolean dataRef = false, flowRef = false;
            for (Reference r : rm.getReferencesTo(x)) {
                // 16-bit: a memory read/write operand (mov bx,cs:[bx+T]) reads a table; only an
                // address taken as a value (offset immediate, table entry) can be a code pointer
                if (!wide() && (r.getReferenceType().isRead() || r.getReferenceType().isWrite())) continue;
                if (r.getReferenceType().isData()) dataRef = true;
                if (r.getReferenceType().isFlow()) flowRef = true;
            }
            if (!dataRef || flowRef) continue;
            if (isPad(mem.getByte(x))) continue;
            AddressSetView made = disasm(x);
            if (made == null) continue;
            if (createFunction(x, null) != null) ptrFuncs++; else if (l.getInstructionAt(x) != null && fm.getFunctionContaining(x) == null) undo(made);
        }
    }

    void markRecords() throws Exception {
        for (AddressRange r : l.getUndefinedRanges(exec, false, monitor)) {
            Address x = r.getMinAddress();
            while (x != null && x.compareTo(r.getMaxAddress()) <= 0 && isPad(mem.getByte(x))) x = x.next();
            if (x == null || x.compareTo(r.getMaxAddress()) > 0) continue;
            if (!bccRecord(x)) continue;
            // the record run lasts until code or defined data begins
            Address end = r.getMaxAddress();
            int len = (int) (end.subtract(x) + 1);
            byte[] b = new byte[8]; mem.getBytes(x, b);
            String kind = b[4] == 0x03 ? "bcc_ehtab_" : "bcc_rtti_";
            createData(x, new ArrayDataType(ByteDataType.dataType, len, 1));
            createLabel(x, kind + x, true);
            records++;
        }
    }

    @Override
    public void run() throws Exception {
        l = currentProgram.getListing(); mem = currentProgram.getMemory(); fm = currentProgram.getFunctionManager();
        bm = currentProgram.getBookmarkManager(); rm = currentProgram.getReferenceManager();
        for (MemoryBlock b : mem.getBlocks()) if (b.isExecute() && b.isInitialized()) exec.add(b.getStart(), b.getEnd());

        for (int round = 1; round <= 20 && !monitor.isCancelled(); round++) {
            int t0 = tables, c0 = cases, p0 = ptrFuncs;
            resolveSwitches();
            if (!wide()) { readTables16(); offsetTables16(); }
            pointerOnlyCode();
            analyzeChanges(currentProgram);
            printf("round %d: switchTables=%d cases=%d pointerFunctions=%d%n", round, tables - t0, cases - c0, ptrFuncs - p0);
            if (tables == t0 && cases == c0 && ptrFuncs == p0) break;
        }
        if (!wide()) printf("RECOVER3 offsetTables16=%d readTables16=%d%n", offsetTables, readTables);
        markRecords();
        printf("RECOVER3 switchTables=%d cases=%d pointerFunctions=%d bccRecords=%d functionsNow=%d%n",
                tables, cases, ptrFuncs, records, fm.getFunctionCount());
    }
}
