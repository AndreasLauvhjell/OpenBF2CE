// [CHOSEN, not recovered] Read-only function references and exact body ranges.
// -process <image> -noanalysis -readOnly -postScript ExportClientClassify.java <out-dir>
// No literal strings are exported. References into a function retain the actual
// destination, so an interior entry cannot masquerade as an independent helper.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;

public class ExportClientClassify extends GhidraScript {
  public void run() throws Exception {
    if (!currentProgram.getLanguageID().toString().startsWith("x86:LE:32:"))
      throw new IllegalArgumentException("expected x86 32-bit image");
    Path out = Paths.get(getScriptArgs()[0]);
    Files.createDirectories(out);
    try (PrintWriter image = new PrintWriter(Files.newBufferedWriter(out.resolve("effects-image.tsv"), StandardCharsets.UTF_8))) {
      image.println("image\tlanguage\tsha256");
      image.printf("%s\t%s\t%s%n", currentProgram.getName(), currentProgram.getLanguageID(), currentProgram.getExecutableSHA256());
    }
    FunctionManager fm = currentProgram.getFunctionManager();
    ReferenceManager rm = currentProgram.getReferenceManager();
    try (PrintWriter ranges = new PrintWriter(Files.newBufferedWriter(out.resolve("effects-ranges.tsv"), StandardCharsets.UTF_8));
         PrintWriter refs = new PrintWriter(Files.newBufferedWriter(out.resolve("effects-refs.tsv"), StandardCharsets.UTF_8))) {
      ranges.println("entry\taddress\tsize");
      refs.println("function\ttarget\tfrom\ttype");
      for (Function f : fm.getFunctions(true)) {
        for (AddressRange r : f.getBody().getAddressRanges())
          ranges.printf("0x%s\t0x%s\t%d%n", f.getEntryPoint(), r.getMinAddress(), r.getLength());
      }
      for (Address a : rm.getReferenceDestinationIterator(currentProgram.getMinAddress(), true)) {
        Function f = fm.getFunctionContaining(a);
        if (f == null) continue;
        for (Reference r : rm.getReferencesTo(a)) {
          if (f.getBody().contains(r.getFromAddress())) continue;
          refs.printf("0x%s\t0x%s\t0x%s\t%s%n", f.getEntryPoint(), a, r.getFromAddress(), r.getReferenceType());
        }
      }
    }
    println("CLIENT-CLASSIFY " + currentProgram.getName() + " " + currentProgram.getLanguageID());
  }
}
