// Finds functions whose decoding started on data just before a real function,
// so that a real "55 8B EC" prologue sits in the middle of a decoded
// instruction. Fix: drop the function, make the leading bytes data, decode
// from the prologue and create the function there.
// arg 0: pass-1 function list (only functions not in it are checked)
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.nio.file.*;
import java.util.*;

public class Realign extends GhidraScript {
    @Override
    public void run() throws Exception {
        Set<String> pass1 = new HashSet<>();
        for (String line : Files.readAllLines(Paths.get(getScriptArgs()[0])))
            if (line.length() >= 8) pass1.add(line.substring(0, 8).toLowerCase());
        Listing l = currentProgram.getListing(); Memory mem = currentProgram.getMemory();
        FunctionManager fm = currentProgram.getFunctionManager();
        List<Address[]> fixes = new ArrayList<>();
        for (Function f : fm.getFunctions(true)) {
            if (pass1.contains(f.getEntryPoint().toString().toLowerCase())) continue;
            if (getReferencesTo(f.getEntryPoint()).length > 0) continue;
            Address s = f.getEntryPoint();
            for (int off = 1; off < 48; off++) {
                Address p = s.add(off);
                Instruction owner = l.getInstructionContaining(p);
                if (owner == null || !f.getBody().contains(owner.getAddress())) break;
                byte[] b = new byte[3];
                if (mem.getBytes(p, b) < 3) break;
                if (b[0] == 0x55 && b[1] == (byte) 0x8B && b[2] == (byte) 0xEC) {
                    Instruction at = l.getInstructionAt(p);
                    Instruction in = l.getInstructionContaining(p);
                    if (at == null && in != null) { fixes.add(new Address[] { s, p }); }
                    break;
                }
            }
        }
        int fixed = 0;
        for (Address[] fx : fixes) {
            Function f = fm.getFunctionAt(fx[0]);
            AddressSetView body = f.getBody();
            fm.removeFunction(fx[0]);
            for (AddressRange r : body) l.clearCodeUnits(r.getMinAddress(), r.getMaxAddress(), false);
            int lead = (int) fx[1].subtract(fx[0]);
            createData(fx[0], new ArrayDataType(ByteDataType.dataType, lead, 1));
            createLabel(fx[0], "const_" + fx[0], true);
            new DisassembleCommand(fx[1], null, true).applyTo(currentProgram, monitor);
            if (createFunction(fx[1], null) != null) fixed++;
            printf("realigned %s -> %s%n", fx[0], fx[1]);
        }
        analyzeChanges(currentProgram);
        printf("REALIGN candidates=%d fixed=%d functionsNow=%d%n", fixes.size(), fixed, fm.getFunctionCount());
    }
}
