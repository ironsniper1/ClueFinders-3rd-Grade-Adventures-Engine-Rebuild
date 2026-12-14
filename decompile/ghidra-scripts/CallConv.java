// Reports calling conventions in use and the parameter storage of a few functions.
// usage: -postScript CallConv.java [funcName...]
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import java.util.*;

public class CallConv extends GhidraScript {
    @Override
    protected void run() throws Exception {
        Map<String, Integer> conv = new TreeMap<>(), storage = new TreeMap<>();
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            conv.merge(f.getCallingConventionName() + (f.hasCustomVariableStorage() ? "+custom" : ""), 1, Integer::sum);
            Parameter[] ps = f.getParameters();
            storage.merge(ps.length > 0 ? ps[0].getVariableStorage().toString() : "(none in DB)", 1, Integer::sum);
        }
        println("CONV " + conv);
        println("CONV firstParamStorage " + storage);
        println("CONV default=" + currentProgram.getCompilerSpec().getDefaultCallingConvention().getName()
            + " available=" + Arrays.toString(currentProgram.getFunctionManager().getCallingConventionNames().toArray()));
        for (String n : getScriptArgs())
            for (Function f : getGlobalFunctions(n)) printParams(f);
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            if (getScriptArgs().length > 0) break;
        }
    }
    void printParams(Function f) {
        StringBuilder sb = new StringBuilder();
        for (Parameter p : f.getParameters()) sb.append(" ").append(p.getName()).append("@").append(p.getVariableStorage());
        println("CONV " + f.getName(true) + " conv=" + f.getCallingConventionName() + " custom=" + f.hasCustomVariableStorage() + sb);
    }
}
