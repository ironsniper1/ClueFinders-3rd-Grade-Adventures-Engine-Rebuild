// Disassembles at arg 0 and prints the error bookmarks it produced (then undoes it).
// @category Analysis
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;

public class Probe extends GhidraScript {
    @Override
    public void run() throws Exception {
        Address a = toAddr(getScriptArgs()[0]);
        DisassembleCommand cmd = new DisassembleCommand(a, null, true);
        cmd.applyTo(currentProgram, monitor);
        AddressSetView made = cmd.getDisassembledAddressSet();
        printf("PROBE made=%s%n", made);
        BookmarkManager bm = currentProgram.getBookmarkManager();
        for (Address x : bm.getBookmarkAddresses(BookmarkType.ERROR).getAddresses(true)) {
            for (Bookmark b : bm.getBookmarks(x, BookmarkType.ERROR))
                printf("PROBE bookmark %s [%s] %s%n", x, b.getCategory(), b.getComment());
        }
        for (Instruction i : currentProgram.getListing().getInstructions(made, true)) printf("PROBE %s %s%n", i.getAddress(), i);
    }
}
