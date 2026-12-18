// Private instruction/reference export for source attribution. Output belongs under out/.
// Exported literals and instructions are never inputs to public documentation verbatim.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;

public class ExportAudioEvidence extends GhidraScript {
    public void run() throws Exception {
        Path out = Paths.get(getScriptArgs()[0]);
        Files.createDirectories(out);
        println("AUDIO-IMAGE " + currentProgram.getExecutablePath() + " " +
                currentProgram.getLanguageID() + " " + currentProgram.getExecutableSHA256());
        try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(out.resolve("instructions.tsv"),
                StandardCharsets.UTF_8))) {
            w.println("entry\taddress\tinstruction\treferences");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                for (Instruction i : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                    StringBuilder refs = new StringBuilder();
                    for (Reference r : i.getReferencesFrom()) {
                        if (refs.length() > 0) refs.append(";");
                        refs.append(r.getReferenceType()).append(":").append(r.getToAddress());
                    }
                    w.printf("0x%08X\t0x%08X\t%s\t%s%n", f.getEntryPoint().getOffset(),
                            i.getAddress().getOffset(), i.toString().replace('\t', ' '), refs);
                }
            }
        }
        try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(out.resolve("strings.tsv"),
                StandardCharsets.UTF_8))) {
            w.println("address\tvalue");
            for (Data d : currentProgram.getListing().getDefinedData(true)) {
                if (d.hasStringValue()) {
                    String s = d.getValue().toString().replace("\\", "\\\\")
                            .replace("\t", "\\t").replace("\r", "\\r").replace("\n", "\\n");
                    w.printf("0x%08X\t%s%n", d.getAddress().getOffset(), s);
                }
            }
        }
    }
}
