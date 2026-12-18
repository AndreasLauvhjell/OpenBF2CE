// Export exact function body ranges; sizes alone do not describe fragmented bodies.
// Run after ExportFunctions.java in the same program. Output contains addresses and sizes only.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;

public class ExportPeCoverage extends GhidraScript {
    public void run() throws Exception {
        Path out = Paths.get(getScriptArgs()[0]);
        Files.createDirectories(out);
        try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(out.resolve("ranges.tsv"),
                                                                    StandardCharsets.UTF_8))) {
            w.println("entry\taddress\tsize");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                AddressRangeIterator ranges = f.getBody().getAddressRanges();
                while (ranges.hasNext()) {
                    AddressRange r = ranges.next();
                    w.printf("0x%08X\t0x%08X\t%d%n", f.getEntryPoint().getOffset(),
                             r.getMinAddress().getOffset(), r.getLength());
                }
            }
        }
    }
}
