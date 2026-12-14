// Names script-engine handlers from their registration calls. Two shapes:
//   MOV [EBP-x], handler ; PUSH rec ; PUSH "Name" ; CALL register
//   MOV ECX,[memberPtr] ; MOV [EBP-x],ECX ... ; PUSH rec ; PUSH "Name" ; PUSH obj ; CALL register
// (Borland member-function pointers are records in data whose first dword is the function.)
// A registration function is any callee with >= min (arg 2, default 5) such calls.
// Handlers get script_<Name> (auto-named functions only; others get a comment).
// args: outDir [survey|<callee to debug>|-] [min]
// Writes script_handlers.txt.
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class NameScriptHandlers extends GhidraScript {
    Memory mem; Listing l; FunctionManager fm;

    String ident(long v) {
        try {
            Address a = toAddr(v);
            if (!mem.contains(a) || mem.getBlock(a).isExecute()) return null;
            StringBuilder s = new StringBuilder();
            for (int i = 0; i < 64; i++) {
                byte b = mem.getByte(a.add(i));
                if (b == 0) break;
                if (!(Character.isLetterOrDigit(b) || b == '_')) return null;
                s.append((char) b);
            }
            return s.length() >= 2 && Character.isLetter(s.charAt(0)) ? s.toString() : null;
        } catch (Exception e) { return null; }
    }

    Long imm(Instruction i, int op) {
        if (op >= i.getNumOperands()) return null;
        for (Object o : i.getOpObjects(op)) {
            if (o instanceof Scalar) return ((Scalar) o).getUnsignedValue();
            if (o instanceof Address) return ((Address) o).getOffset();
        }
        return null;
    }

    boolean auto(Function f) { return f.getName().startsWith("FUN_") || f.getSymbol().getSource() == SourceType.DEFAULT; }

    @Override
    public void run() throws Exception {
        mem = currentProgram.getMemory(); l = currentProgram.getListing(); fm = currentProgram.getFunctionManager();
        String[] args = getScriptArgs();
        String mode = args.length > 1 ? args[1] : "-";
        int min = args.length > 2 ? Integer.parseInt(args[2]) : 5;

        Map<Address, List<Object[]>> byCallee = new TreeMap<>();   // callee -> (call site, name, handler)
        for (Instruction call : l.getInstructions(true)) {
            if (!call.getFlowType().isCall() || call.getFlows().length != 1) continue;
            Address callee = call.getFlows()[0];
            Instruction p = call.getPrevious(), namePush = null;
            String name = null;
            for (int pushes = 0, guard = 0; p != null && pushes < 3 && guard < 8; p = p.getPrevious(), guard++) {
                if (p.getFlowType().isCall()) break;
                if (!p.getMnemonicString().equals("PUSH")) continue;
                pushes++;
                if (p.getDefaultOperandRepresentation(0).contains("[")) continue;
                Long sv = imm(p, 0);
                String n = sv == null ? null : ident(sv);
                if (n != null) { name = n; namePush = p; break; }
            }
            if (name == null) continue;
            Set<Address> handlers = new LinkedHashSet<>();
            Instruction q = namePush.getPrevious();
            for (int k = 0; q != null && k < 60 && !q.getFlowType().isCall(); k++, q = q.getPrevious()) {
                if (!(q.getMnemonicString().equals("MOV") || q.getMnemonicString().equals("PUSH"))) continue;
                int opn = q.getMnemonicString().equals("MOV") ? 1 : 0;
                String rep = q.getDefaultOperandRepresentation(opn);
                Long hv = imm(q, opn);
                if (hv == null) continue;
                try {
                    Address h = toAddr(hv);
                    if (rep.contains("[")) {
                        if (!rep.matches(".*\\[0x[0-9a-fA-F]+\\].*") || !mem.contains(h) || mem.getBlock(h).isExecute()) continue;
                        h = toAddr(mem.getInt(h) & 0xffffffffL);
                    }
                    if (fm.getFunctionAt(h) != null) handlers.add(h);
                } catch (Exception e) { }
            }
            if (callee.toString().equals(mode)) printf("DEBUG %s %s handlers=%s%n", call.getAddress(), name, handlers);
            for (Address h : handlers) byCallee.computeIfAbsent(callee, k -> new ArrayList<>()).add(new Object[] { call.getAddress(), name, h });
        }

        int named = 0, commented = 0, regs = 0;
        Map<Address, Set<String>> handlerNames = new TreeMap<>();
        try (PrintWriter o = new PrintWriter(new FileWriter(new File(args[0], "script_handlers.txt")))) {
            for (Map.Entry<Address, List<Object[]>> e : byCallee.entrySet()) {
                Set<String> distinct = new TreeSet<>();
                for (Object[] r : e.getValue()) distinct.add((String) r[1]);
                if (mode.equals("survey")) {
                    StringBuilder ex = new StringBuilder();
                    int i = 0; for (String s : distinct) { if (i++ >= 5) break; ex.append(s).append(' '); }
                    printf("SURVEY callee=%s names=%d e.g. %s%n", e.getKey(), distinct.size(), ex);
                }
                if (distinct.size() < min) continue;
                regs++;
                Function reg = fm.getFunctionAt(e.getKey());
                if (!mode.equals("survey") && reg != null && auto(reg)) reg.setName("registerScriptName_" + e.getKey(), SourceType.ANALYSIS);
                o.printf("== registration function %s (%d names)%n", e.getKey(), distinct.size());
                for (Object[] r : e.getValue()) {
                    o.printf("%-34s handler=%s  (registered at %s)%n", r[1], r[2], r[0]);
                    handlerNames.computeIfAbsent((Address) r[2], k -> new TreeSet<>()).add((String) r[1]);
                }
            }
        }
        if (!mode.equals("survey")) {
            for (Map.Entry<Address, Set<String>> h : handlerNames.entrySet()) {
                Function f = fm.getFunctionAt(h.getKey());
                String joined = String.join("_", h.getValue());
                if (joined.length() > 60) joined = joined.substring(0, 60) + "_etc";
                if (auto(f)) { f.setName("script_" + joined, SourceType.ANALYSIS); named++; }
                else {
                    String c = f.getComment();
                    f.setComment((c == null ? "" : c + "\n") + "Script handler for: " + String.join(", ", h.getValue()));
                    commented++;
                }
            }
        }
        printf("SCRIPTNAMES registrationFunctions=%d handlers=%d named=%d commented=%d%n", regs, handlerNames.size(), named, commented);
    }
}
