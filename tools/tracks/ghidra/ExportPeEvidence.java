// Private instruction/reference export for PE attribution. Keep output under out/.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;

public class ExportPeEvidence extends GhidraScript {
    public void run() throws Exception {
        Path out = Paths.get(getScriptArgs()[0]);
        Files.createDirectories(out);
        Files.writeString(out.resolve("image.tsv"), "image\tlanguage\tsha256\n" +
                currentProgram.getName() + "\t" + currentProgram.getLanguageID() + "\t" +
                currentProgram.getExecutableSHA256() + "\n", StandardCharsets.UTF_8);
        try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(out.resolve("instructions.tsv"),
                StandardCharsets.UTF_8));
             PrintWriter incoming = new PrintWriter(Files.newBufferedWriter(out.resolve("incoming.tsv"),
                StandardCharsets.UTF_8))) {
            w.println("entry\taddress\tinstruction\treferences");
            incoming.println("entry\taddress\ttype");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                for (Reference r : getReferencesTo(f.getEntryPoint()))
                    incoming.printf("0x%08X\t0x%08X\t%s%n", f.getEntryPoint().getOffset(),
                            r.getFromAddress().getOffset(), r.getReferenceType());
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
