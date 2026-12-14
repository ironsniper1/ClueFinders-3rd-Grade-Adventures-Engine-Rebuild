// Borland programs: Ghidra's default convention here is __fastcall (EAX, EDX, ECX, then stack),
// but most functions take everything on the stack (Borland C++'s default). The decompiler can't
// tell, because a __fastcall callee makes the registers look "passed through". So this looks at
// the machine code: walking every path from the entry, is EAX/EDX/ECX read before it is written?
//  - a CALL writes EAX/EDX/ECX (the callee clobbers them); its own inputs are not reads
//  - PUSH reg (often just reserves stack space) and XOR/SUB reg,reg (zeroing) are not reads
// A __fastcall function that never reads them is switched to __stdcall (RET n) or __cdecl,
// keeping its stack parameters in order. One that does read them keeps __fastcall.
// args: [dry]
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.lang.*;
import ghidra.program.model.data.Undefined4DataType;
import ghidra.program.model.listing.*;
import ghidra.program.model.pcode.*;
import ghidra.program.model.symbol.SourceType;
import java.util.*;

public class FixConv extends GhidraScript {
    Register EAX, EDX, ECX;
    boolean trim; int trimmed = 0;

    int bit(Varnode v) {
        if (v == null || !v.isRegister()) return 0;
        Register r = currentProgram.getRegister(v.getAddress(), v.getSize());
        if (r == null) r = currentProgram.getRegister(v.getAddress());
        if (r == null) return 0;
        Register b = r.getBaseRegister();
        return b.equals(EAX) ? 1 : b.equals(EDX) ? 2 : b.equals(ECX) ? 4 : 0;
    }

    /** bitmask of EAX/EDX/ECX read before written on some path from the entry */
    int readsBeforeWrite(Function f) {
        Listing l = currentProgram.getListing();
        int read = 0, steps = 0;
        Deque<long[]> work = new ArrayDeque<>();
        Set<Long> seen = new HashSet<>();
        work.push(new long[] { f.getEntryPoint().getOffset(), 0 });
        AddressSpace sp = f.getEntryPoint().getAddressSpace();
        while (!work.isEmpty() && steps++ < 4000) {
            long[] w = work.pop();
            int written = (int) w[1];
            Address a = sp.getAddress(w[0]);
            if (!seen.add((w[0] << 3) | written)) continue;
            Instruction in = l.getInstructionAt(a);
            if (in == null || !f.getBody().contains(a)) continue;
            String m = in.getMnemonicString();
            boolean selfZero = (m.equals("XOR") || m.equals("SUB")) && in.getNumOperands() == 2
                && in.getRegister(0) != null && in.getRegister(0).equals(in.getRegister(1));
            if (in.getFlowType().isCall()) {
                written |= 7;
            } else if (m.equals("PUSH") && in.getRegister(0) != null) {
                // not a read
            } else {
                for (PcodeOp op : in.getPcode()) {
                    if (!selfZero) for (Varnode v : op.getInputs()) { int b = bit(v); if ((b & ~written) != 0) read |= b & ~written; }
                    written |= bit(op.getOutput());
                }
                if (selfZero) written |= bit(new Varnode(in.getRegister(0).getAddress(), in.getRegister(0).getMinimumByteSize()));
            }
            if (read == 7) break;
            if (in.getFlowType().isTerminal()) continue;
            for (Address t : in.getFlows()) if (!in.getFlowType().isCall()) work.push(new long[] { t.getOffset(), written });
            if (in.hasFallthrough()) work.push(new long[] { in.getFallThrough().getOffset(), written });
        }
        return read;
    }

    @Override
    protected void run() throws Exception {
        boolean dry = Arrays.asList(getScriptArgs()).contains("dry");
        trim = Arrays.asList(getScriptArgs()).contains("trim");
        EAX = currentProgram.getRegister("EAX"); EDX = currentProgram.getRegister("EDX"); ECX = currentProgram.getRegister("ECX");
        int seen = 0, keep = 0, toCdecl = 0, toStd = 0, failed = 0;
        Map<Integer, Integer> masks = new TreeMap<>();
        List<String> sample = new ArrayList<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (!"__fastcall".equals(f.getCallingConventionName()) || f.hasCustomVariableStorage() || f.isThunk() || f.isExternal()) continue;
            seen++;
            int r = readsBeforeWrite(f);
            masks.merge(r, 1, Integer::sum);
            if (r != 0) {
                keep++;
                if (!trim || dry) continue;
                // keep the registers up to the last one read (Borland fills EAX, EDX, ECX in order);
                // keep stack parameters only if the code reads its incoming stack arguments
                int nReg = (r & 4) != 0 ? 3 : (r & 2) != 0 ? 2 : 1;
                boolean stackArgs = false;
                for (Instruction in : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                    for (int op = 0; op < in.getNumOperands() && !stackArgs; op++)
                        for (ghidra.program.model.symbol.Reference ref : in.getOperandReferences(op))
                            if (ref.isStackReference() && ((ghidra.program.model.symbol.StackReference) ref).getStackOffset() > 0) { stackArgs = true; break; }
                    if (stackArgs) break;
                }
                Parameter[] old = f.getParameters();
                List<Variable> ps = new ArrayList<>();
                int regs = 0;
                for (Parameter p : old) {
                    if (p.isRegisterVariable()) { if (regs++ < nReg) ps.add(new ParameterImpl(p.getName(), p.getDataType(), currentProgram)); }
                    else if (stackArgs && nReg == 3) ps.add(new ParameterImpl(p.getName(), p.getDataType(), currentProgram));
                }
                while (regs < nReg) { ps.add(new ParameterImpl("param_" + (ps.size() + 1), Undefined4DataType.dataType, currentProgram)); regs++; }
                if (ps.size() != old.length) {
                    try { f.updateFunction("__fastcall", f.getReturn(), ps, Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.ANALYSIS); trimmed++; }
                    catch (Exception e) { failed++; }
                }
                continue;
            }
            String conv = f.getStackPurgeSize() > 0 ? "__stdcall" : "__cdecl";
            if (conv.equals("__stdcall")) toStd++; else toCdecl++;
            if (sample.size() < 6) sample.add(f.getName(true) + "->" + conv);
            if (dry) continue;
            try {
                List<Variable> ps = new ArrayList<>();
                for (Parameter p : f.getParameters())
                    if (p.isStackVariable()) ps.add(new ParameterImpl(p.getName(), p.getDataType(), currentProgram));
                f.updateFunction(conv, f.getReturn(), ps, Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.ANALYSIS);
            } catch (Exception e) { failed++; }
        }
        printf("FIXCONV fastcall=%d keptFastcall=%d (trimmed %d) toCdecl=%d toStdcall=%d failed=%d%s%n", seen, keep, trimmed, toCdecl, toStd, failed, dry ? " (dry run)" : "");
        printf("FIXCONV readMask(1=EAX,2=EDX,4=ECX) %s%n", masks);
        printf("FIXCONV sample %s%n", sample);
    }
}
