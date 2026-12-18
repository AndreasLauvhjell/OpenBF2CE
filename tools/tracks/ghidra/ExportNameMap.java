// Export exact function-body calls and hashed string xrefs for name_map.py.
// analyzeHeadless <project-dir> <project> -process <image> -noanalysis -readOnly
//   -scriptPath tools/tracks/ghidra -postScript ExportNameMap.java <output-dir>
// Exports contain no literal strings. Thunks are deliberately not resolved: a
// call to an adapter is not evidence for its target's cross-platform identity.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;

public class ExportNameMap extends GhidraScript {
  public void run() throws Exception {
    Path out = Paths.get(getScriptArgs()[0]);
    Files.createDirectories(out);
    Listing listing = currentProgram.getListing();
    FunctionManager fm = currentProgram.getFunctionManager();
    MessageDigest digest = MessageDigest.getInstance("SHA-256");
    Map<Address, String> strings = new HashMap<>();
    for (Data d : listing.getDefinedData(true)) {
      if (!d.hasStringValue() || !(d.getValue() instanceof String)) continue;
      String value = (String)d.getValue();
      if (value.length() < 4) continue;
      StringBuilder hash = new StringBuilder();
      for (byte b : digest.digest(value.getBytes(StandardCharsets.UTF_8)))
        hash.append(String.format("%02x", b & 255));
      strings.put(d.getAddress(), hash.toString());
    }
    try (PrintWriter calls = new PrintWriter(Files.newBufferedWriter(out.resolve("calls.tsv"), StandardCharsets.UTF_8));
         PrintWriter refs = new PrintWriter(Files.newBufferedWriter(out.resolve("strings.tsv"), StandardCharsets.UTF_8));
         PrintWriter meta = new PrintWriter(Files.newBufferedWriter(out.resolve("image.tsv"), StandardCharsets.UTF_8))) {
      meta.println("image\tformat\tlanguage\tbase");
      meta.printf("%s\t%s\t%s\t0x%s%n", currentProgram.getName(), currentProgram.getExecutableFormat(),
                  currentProgram.getLanguageID(), currentProgram.getImageBase());
      calls.println("entry\tcallees");
      refs.println("hash\tentry");
      for (Function f : fm.getFunctions(true)) {
        LinkedHashSet<String> targets = new LinkedHashSet<>();
        TreeSet<String> hashes = new TreeSet<>();
        InstructionIterator it = listing.getInstructions(f.getBody(), true);
        while (it.hasNext()) {
          Instruction ins = it.next();
          if (ins.getFlowType().isCall() && !ins.getFlowType().isComputed()) {
            for (Address a : ins.getFlows()) targets.add("0x" + a);
          }
          for (Reference r : ins.getReferencesFrom()) {
            String hash = strings.get(r.getToAddress());
            if (hash != null) hashes.add(hash);
          }
        }
        calls.printf("0x%s\t%s%n", f.getEntryPoint(), String.join(",", targets));
        for (String hash : hashes) refs.printf("%s\t0x%s%n", hash, f.getEntryPoint());
      }
    }
    println("NAME-MAP " + currentProgram.getName() + " " + currentProgram.getLanguageID()
            + " functions=" + fm.getFunctionCount() + " strings=" + strings.size());
  }
}
