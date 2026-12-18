// Supplement a private project with positive-size client ledger entries, or
// their dedicated counterparts when the optional second argument is "dedicated".
// Entries inside another function, data or instructions that cannot form a safe
// function are left alone. No original image or public ledger is modified.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.nio.file.*;

public class SeedNameMapFunctions extends GhidraScript {
  public void run() throws Exception {
    int added = 0, contained = 0, refused = 0;
    boolean dedicated = getScriptArgs().length > 1 && getScriptArgs()[1].equals("dedicated");
    for (String line : Files.readAllLines(Paths.get(getScriptArgs()[0]))) {
      if (!line.startsWith("BF2.exe,")) continue;
      String[] fields = line.split(",", 4);
      if (Long.parseLong(fields[2]) <= 0) continue;
      String entry = dedicated ? line.substring(line.lastIndexOf(',') + 1) : fields[1];
      if (entry.isEmpty()) continue;
      Address a = toAddr(Long.decode(entry));
      if (getFunctionContaining(a) != null) { contained++; continue; }
      disassemble(a);
      Function f = createFunction(a, null);
      if (f == null) { refused++; continue; }
      added++;
    }
    println("NAME-MAP-SEED added=" + added + " contained=" + contained + " refused=" + refused);
  }
}
