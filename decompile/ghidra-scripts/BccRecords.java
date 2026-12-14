// Shapes of the Borland C++ 5 data records that live inside .text.
import ghidra.program.model.address.*;
import ghidra.program.model.mem.*;

public class BccRecords {
    static int u(byte b) { return b & 0xff; }

    /** true if the bytes at a look like a Borland RTTI / exception-handling record */
    public static boolean isRecord(Memory mem, AddressSetView exec, Address a) throws Exception {
        byte[] b = new byte[16];
        if (mem.getBytes(a, b) < 16) return false;
        // exception table: dword n, word 3, word 0x20|0x30
        if (b[2] == 0 && b[3] == 0 && b[4] == 3 && b[5] == 0 && (b[6] == 0x20 || b[6] == 0x30) && b[7] == 0) return true;
        // type descriptor: dword 4, word 0x10|0x90|0x03, word 0x0C, then a pointer
        if (b[0] == 4 && b[1] == 0 && b[2] == 0 && b[3] == 0 && b[5] == 0 && b[6] == 0x0C && b[7] == 0
                && (b[4] == 0x10 || u(b[4]) == 0x90 || b[4] == 0x03)) return true;
        // class descriptor: pointer into code block, dword 0, dword 3
        long p = (u(b[0]) | u(b[1]) << 8 | u(b[2]) << 16 | (long) u(b[3]) << 24);
        if (b[4] == 0 && b[5] == 0 && b[6] == 0 && b[7] == 0 && b[8] == 3 && b[9] == 0 && b[10] == 0 && b[11] == 0) {
            try { if (exec.contains(a.getNewAddress(p))) return true; } catch (Exception e) { }
        }
        // type-name record: small word then an identifier "T\0OMTrinketDialog\0"
        if (b[1] == 0 && u(b[0]) >= 0x10) {
            int letters = 0;
            for (int i = 2; i < 16 && (Character.isLetterOrDigit(b[i]) || b[i] == '_' || b[i] == ' ' || b[i] == '*'); i++) letters++;
            if (letters >= 6 && Character.isLetter(b[2])) return true;
        }
        return false;
    }
}
