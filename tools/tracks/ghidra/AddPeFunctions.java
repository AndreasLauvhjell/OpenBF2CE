// Add only externally established entry points from a TSV (address, evidence).
// Use on a private project, then ExportFunctions.java and ExportPeCoverage.java.
// Existing functions and their bodies are never replaced.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.nio.file.*;

public class AddPeFunctions extends GhidraScript {
    public void run() throws Exception {
        for (String line : Files.readAllLines(Paths.get(getScriptArgs()[0]))) {
            if (line.isEmpty() || line.startsWith("address")) continue;
            Address a = toAddr(Long.decode(line.split("\t")[0]));
            Function existing = getFunctionContaining(a);
            if (existing != null) {
                println("ALREADY " + a + " in " + existing.getEntryPoint());
                continue;
            }
            disassemble(a);
            Function f = createFunction(a, null);
            if (f == null) throw new IllegalStateException("cannot create function at " + a);
            println("ADDED " + a + " " + f.getBody().getNumAddresses());
        }
    }
}
