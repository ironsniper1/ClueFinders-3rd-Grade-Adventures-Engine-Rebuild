// Pass 4: the last unknown bytes. For each undefined stretch that is not
// padding, disassemble from its first non-padding byte (undo if it hits bad
// bytes or instructions Borland never emits). Code that jumps into, or is
// jumped to from, the function right before it joins that function;
// otherwise it becomes a function of its own (exception handlers and unused
// runtime-library routines end up here).
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;

public class Recover4 extends GhidraScript {
    /** 32-bit program: the Win32-only junk checks apply */
    boolean wide() { return currentProgram.getDefaultPointerSize() >= 4; }
    Listing l; Memory mem; FunctionManager fm; BookmarkManager bm; ReferenceManager rm;
    AddressSet exec = new AddressSet();
    boolean debug;

    // Borland prologues, 32-bit and 16-bit (same list as Recover2)
    static final byte[][] PROLOGUES = {
        { (byte) 0x8C, (byte) 0xD0, (byte) 0x90, 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x1E, 0x58, (byte) 0x90, 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x45, 0x55, (byte) 0x8B, (byte) 0xEC },
        { 0x55, (byte) 0x8B, (byte) 0xEC },
    };
    boolean prologueAt(Address x) {
        if (l.getCodeUnitAt(x) == null || !(l.getUndefinedDataAt(x) != null)) return false;
        byte[] p = new byte[7];
        int n;
        try { n = mem.getBytes(x, p); } catch (Exception e) { return false; }
        outer:
        for (byte[] pat : PROLOGUES) {
            if (n < pat.length) continue;
            for (int i = 0; i < pat.length; i++) if (p[i] != pat[i]) continue outer;
            return true;
        }
        return false;
    }

    boolean isPad(byte v) { return v == 0 || v == (byte) 0x90 || v == (byte) 0xCC; }

    boolean looksWrong(AddressSetView s) {
        for (Instruction i : l.getInstructions(s, true)) {
            String m = i.getMnemonicString();
            if ((m.startsWith("IN") && !m.equals("INC") && !m.equals("INT3") && !m.equals("INT")) || m.startsWith("OUT")
                    || m.equals("HLT") || m.equals("ARPL") || m.equals("BOUND") || (wide() && (m.equals("LES") || m.equals("LDS")))
                    || m.equals("SALC") || m.equals("AAM") || m.equals("AAD") || m.equals("DAA") || m.equals("DAS")
                    || m.equals("AAA") || m.equals("AAS") || m.equals("INTO") || (wide() && m.equals("RETF")) || m.equals("IRET")
                    || (wide() && (m.equals("CLI") || m.equals("STI"))))
                return true;
        }
        return false;
    }

    /** an error bookmark in s that means bad bytes. In 16-bit code, "conflicting data" only means the
     *  flow ran into bytes Ghidra had already guessed were data (often strings in a code segment). */
    boolean hasError(AddressSetView s) {
        boolean w16 = currentProgram.getDefaultPointerSize() < 4;
        for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).intersect(s).getAddresses(true))
            for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR))
                if (!(w16 && b.getComment() != null && (b.getComment().contains("conflicting data") || b.getComment().contains("non-existing memory")))) return true;
        return false;
    }
    void undo(AddressSetView s) {
        for (AddressRange r : s) l.clearCodeUnits(r.getMinAddress(), r.getMaxAddress(), false);
        try { bm.removeBookmarks(s, BookmarkType.ERROR, monitor); } catch (Exception e) { }
    }

    @Override
    public void run() throws Exception {
        l = currentProgram.getListing(); mem = currentProgram.getMemory(); fm = currentProgram.getFunctionManager();
        bm = currentProgram.getBookmarkManager(); rm = currentProgram.getReferenceManager();
        for (MemoryBlock b : mem.getBlocks()) if (b.isExecute() && b.isInitialized()) exec.add(b.getStart(), b.getEnd());
        int joined = 0, created = 0, undone = 0, loose = 0;
        debug = getScriptArgs().length > 0 && getScriptArgs()[0].equals("debug");

        for (int round = 1; round <= 2000 && !monitor.isCancelled(); round++) {
            int j0 = joined, c0 = created;
            for (AddressRange r : l.getUndefinedRanges(exec, false, monitor)) {
                Address p = r.getMinAddress();
                while (p != null && p.compareTo(r.getMaxAddress()) <= 0 && isPad(mem.getByte(p))) p = p.next();
                if (p == null || p.compareTo(r.getMaxAddress()) > 0) continue;
                // the stretch may begin with data (a string) and hold a real function further on:
                // if the first byte fails, retry at each prologue inside the stretch
                AddressSetView made = null;
                for (Address q = p; q != null && q.compareTo(r.getMaxAddress()) <= 0; ) {
                    if (q.equals(p) || prologueAt(q)) {
                        DisassembleCommand cmd = new DisassembleCommand(q, null, true);
                        cmd.applyTo(currentProgram, monitor);
                        AddressSetView m = cmd.getDisassembledAddressSet();
                        if (m != null && !m.isEmpty()) {
                            if (!hasError(m) && !looksWrong(m)) { made = m; p = q; break; }
                            if (debug) {
                                StringBuilder why = new StringBuilder();
                                for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).intersect(m).getAddresses(true))
                                    for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR)) why.append(" [").append(x).append(' ').append(b.getComment()).append(']');
                                if (why.length() == 0) for (Instruction i : l.getInstructions(m, true)) {
                                    String mn = i.getMnemonicString();
                                    if ((mn.startsWith("IN") && !mn.equals("INC") && !mn.equals("INT") && !mn.equals("INT3")) || mn.startsWith("OUT") || mn.equals("HLT")
                                            || mn.equals("ARPL") || mn.equals("BOUND") || mn.equals("SALC") || mn.startsWith("AA") || mn.equals("DAA") || mn.equals("DAS")
                                            || mn.equals("INTO") || mn.equals("IRET")) why.append(" {").append(i.getAddress()).append(' ').append(i).append('}');
                                }
                                printf("UNDO %s len=%d%s%n", q, m.getNumAddresses(), why.length() > 240 ? why.substring(0, 240) : why);
                            }
                            undo(m); undone++;
                        }
                    }
                    q = q.next();
                }
                if (made == null) continue;
                if (false) {
                    if (debug) {
                        StringBuilder why = new StringBuilder();
                        for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).intersect(made).getAddresses(true))
                            for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR)) why.append(" [").append(x).append(' ').append(b.getComment()).append(']');
                        for (Instruction i : l.getInstructions(made, true)) {
                            String m = i.getMnemonicString();
                            if (m.startsWith("IN") || m.startsWith("OUT") || m.equals("HLT") || m.equals("ARPL") || m.equals("BOUND") || m.startsWith("AA")
                                    || m.equals("SALC") || m.equals("DAA") || m.equals("DAS") || m.equals("INTO") || m.equals("IRET") || m.equals("CLI") || m.equals("STI")
                                    || m.equals("LES") || m.equals("LDS") || m.equals("RETF"))
                                if (!m.equals("INC") && !m.equals("INT") && !m.equals("INT3")) why.append(" {").append(i.getAddress()).append(' ').append(i).append('}');
                        }
                        printf("UNDO %s len=%d%s%n", p, made.getNumAddresses(), why.length() > 300 ? why.substring(0, 300) : why);
                    }
                    undo(made); undone++; continue;
                }

                Instruction prev = l.getInstructionBefore(p);
                Function owner = prev == null ? null : fm.getFunctionContaining(prev.getAddress());
                boolean linked = false;
                if (owner != null) {
                    for (Instruction i : l.getInstructions(made, true)) {
                        for (Address t : i.getFlows()) if (owner.getBody().contains(t)) linked = true;
                        if (linked) break;
                    }
                    if (!linked) for (Address x : made.getAddresses(true)) {
                        for (Reference ref : rm.getReferencesTo(x))
                            if (ref.getReferenceType().isFlow() && owner.getBody().contains(ref.getFromAddress())) { linked = true; break; }
                        if (linked) break;
                    }
                }
                if (linked) {
                    owner.setBody(owner.getBody().union(made));
                    CreateFunctionCmd.fixupFunctionBody(currentProgram, owner, monitor);
                    joined++;
                } else if (fm.getFunctionContaining(p) == null && createFunction(p, null) != null) {
                    created++;
                } else if (fm.getFunctionContaining(p) == null) {
                    loose++;
                }
            }
            if (round <= 20 || round % 50 == 0) printf("round %d: joined=%d created=%d%n", round, joined - j0, created - c0);
            if (joined == j0 && created == c0) break;
        }
        analyzeChanges(currentProgram);
        printf("RECOVER4 joined=%d created=%d undone=%d stillLoose=%d functionsNow=%d%n", joined, created, undone, loose, fm.getFunctionCount());
    }
}
