// Lists defined data inside executable blocks (what Finish/Recover3 turned into data),
// merged into runs, with the first bytes and the label. args: outFile
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.io.*;

public class ListData extends GhidraScript {
    @Override
    public void run() throws Exception {
        PrintWriter w = new PrintWriter(new FileWriter(getScriptArgs()[0]));
        Listing l = currentProgram.getListing();
        Memory mem = currentProgram.getMemory();
        for (MemoryBlock b : mem.getBlocks()) {
            if (!b.isExecute() || !b.isInitialized()) continue;
            AddressSet runs = new AddressSet();
            for (Data d : l.getDefinedData(new AddressSet(b.getStart(), b.getEnd()), true)) runs.add(d.getMinAddress(), d.getMaxAddress());
            for (AddressRange r : runs) {
                int n = (int) Math.min(24, r.getLength());
                byte[] h = new byte[n];
                mem.getBytes(r.getMinAddress(), h);
                StringBuilder s = new StringBuilder();
                for (byte x : h) s.append(String.format("%02X ", x));
                Data d = l.getDataAt(r.getMinAddress());
                String lab = d != null && d.getLabel() != null ? d.getLabel() : "";
                String type = d != null ? d.getDataType().getName() : "";
                w.printf("%s\t%d\t%s\t%s\t%s%n", r.getMinAddress(), r.getLength(), lab, type, s.toString().trim());
            }
        }
        w.close();
    }
}
