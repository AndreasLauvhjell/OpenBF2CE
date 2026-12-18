// Read-only instruction export for console_bindings.py. No image strings are exported.
// analyzeHeadless <project-dir> <project> -process <image> -noanalysis -readOnly
//   -scriptPath tools/tracks/ghidra -postScript ExportConsoleInstructions.java <output.tsv>
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class ExportConsoleInstructions extends GhidraScript {
  public void run() throws Exception {
    if (!currentProgram.getLanguageID().toString().startsWith("x86:LE:32:"))
      throw new IllegalArgumentException("expected x86 PE32");
    // Some dedicated CRT initializers and folded hooks have no Function
    // objects. The optional list contains only actual CRT initializer pointers
    // and console slots validated by console_bindings.py --seed-entries.
    // Changes are in-memory in a read-only run.
    Memory mem = currentProgram.getMemory();
    FunctionManager fm = currentProgram.getFunctionManager();
    if (getScriptArgs().length > 1) {
      for (String line : Files.readAllLines(Paths.get(getScriptArgs()[1]))) {
        Address a = toAddr(Long.decode(line.trim()));
        if (fm.getFunctionContaining(a) == null) {
          disassemble(a);
          createFunction(a, null);
        }
      }
    }
    // Constructors are direct callees of the now-established CRT functions.
    Set<Address> targets = new TreeSet<>();
    for (Instruction i : currentProgram.getListing().getInstructions(true))
      if (i.getFlowType().isCall() && !i.getFlowType().isComputed())
        for (Address a : i.getFlows())
          if (mem.getBlock(a) != null && mem.getBlock(a).isExecute()
              && fm.getFunctionContaining(a) == null) targets.add(a);
    for (Address a : targets) {
      disassemble(a);
      createFunction(a, null);
    }
    try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(
        Paths.get(getScriptArgs()[0]), StandardCharsets.UTF_8))) {
      w.println("address\tfunction\tmnemonic\toperands");
      for (Instruction i : currentProgram.getListing().getInstructions(true)) {
        Function f = currentProgram.getFunctionManager().getFunctionContaining(i.getAddress());
        List<String> ops = new ArrayList<>();
        for (int n = 0; n < i.getNumOperands(); n++) ops.add(i.getDefaultOperandRepresentation(n));
        w.printf("0x%s\t%s\t%s\t%s%n", i.getAddress(),
            f == null ? "" : "0x" + f.getEntryPoint(), i.getMnemonicString(), String.join(";", ops));
      }
    }
    Path callPath = Paths.get(getScriptArgs()[0]).resolveSibling("console-calls.tsv");
    try (PrintWriter w = new PrintWriter(Files.newBufferedWriter(callPath, StandardCharsets.UTF_8))) {
      w.println("entry\tcallees");
      for (Function f : fm.getFunctions(true)) {
        LinkedHashSet<String> calls = new LinkedHashSet<>();
        InstructionIterator it = currentProgram.getListing().getInstructions(f.getBody(), true);
        while (it.hasNext()) {
          Instruction i = it.next();
          if (i.getFlowType().isCall() && !i.getFlowType().isComputed())
            for (Address a : i.getFlows()) calls.add("0x" + a);
        }
        w.printf("0x%s\t%s%n", f.getEntryPoint(), String.join(",", calls));
      }
    }
    println("CONSOLE " + currentProgram.getName() + " " + currentProgram.getLanguageID());
  }
}
