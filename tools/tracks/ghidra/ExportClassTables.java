// [CHOSEN, not recovered] Read-only x86 class-table evidence without RTTI.
// -process <PE> -noanalysis -readOnly -postScript ExportClassTables.java <out-dir>
// A candidate starts at a read-only code-pointer array stored through an object
// register. Every referenced data address bounds a table, including secondary
// address points. Literal image strings are never exported.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.address.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.scalar.Scalar;
import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

public class ExportClassTables extends GhidraScript {
  public void run() throws Exception {
    if (!currentProgram.getLanguageID().toString().startsWith("x86:LE:32:"))
      throw new IllegalArgumentException("expected x86 PE32");
    Path out = Paths.get(getScriptArgs()[0]);
    Files.createDirectories(out);
    Memory mem = currentProgram.getMemory();
    Listing listing = currentProgram.getListing();
    FunctionManager fm = currentProgram.getFunctionManager();
    TreeSet<Address> labels = new TreeSet<>();
    for (Address a : currentProgram.getReferenceManager().getReferenceDestinationIterator(currentProgram.getMinAddress(), true)) {
      MemoryBlock b = mem.getBlock(a);
      if (b != null && b.isRead() && !b.isWrite() && !b.isExecute()) labels.add(a);
    }
    TreeMap<Address, List<String>> stores = new TreeMap<>();
    for (Instruction i : listing.getInstructions(true)) {
      if (!i.getMnemonicString().equals("MOV") || i.getNumOperands() != 2) continue;
      String dst = i.getDefaultOperandRepresentation(0);
      // The base register names the object/subobject. Stack/local and absolute
      // global stores are excluded. Retain the displacement as raw evidence.
      if (!dst.matches("dword ptr \\[E(?:AX|BX|CX|DX|SI|DI)(?: \\+ 0x[0-9a-fA-F]+)?\\]")) continue;
      Scalar value = i.getScalar(1);
      if (value == null) continue;
      Address a = toAddr(value.getUnsignedValue());
      MemoryBlock b = mem.getBlock(a);
      if (b == null || !b.isRead() || b.isWrite() || b.isExecute() || a.getOffset() % 4 != 0) continue;
      Function f = fm.getFunctionContaining(i.getAddress());
      if (f == null) continue;
      stores.computeIfAbsent(a, k -> new ArrayList<>()).add(
          "0x" + f.getEntryPoint() + "\t0x" + i.getAddress() + "\t" + dst);
      labels.add(a);
    }
    int count = 0;
    try (PrintWriter tables = new PrintWriter(Files.newBufferedWriter(out.resolve("class-tables.tsv"), StandardCharsets.UTF_8));
         PrintWriter writers = new PrintWriter(Files.newBufferedWriter(out.resolve("class-stores.tsv"), StandardCharsets.UTF_8))) {
      tables.println("table\tslot\ttarget");
      writers.println("table\tfunction\tstore\toperand");
      for (Address a : stores.keySet()) {
        List<Address> slots = new ArrayList<>();
        Address bound = labels.higher(a);
        MemoryBlock block = mem.getBlock(a);
        for (Address pos = a; block.contains(pos.add(3)) && (bound == null || pos.compareTo(bound) < 0); pos = pos.add(4)) {
          Address target = toAddr(Integer.toUnsignedLong(mem.getInt(pos)));
          MemoryBlock tb = mem.getBlock(target);
          if (tb == null || !tb.isExecute()) break;
          // Never accept a pointer into an established function body.
          Function owner = fm.getFunctionContaining(target);
          if (owner != null && !owner.getEntryPoint().equals(target)) break;
          if (listing.getInstructionAt(target) == null) break;
          slots.add(target);
        }
        if (slots.isEmpty()) continue;
        count++;
        for (int n = 0; n < slots.size(); n++) tables.printf("0x%s\t%d\t0x%s%n", a, n, slots.get(n));
        for (String s : stores.get(a)) writers.printf("0x%s\t%s%n", a, s);
      }
    }
    println("CLASS-TABLES " + currentProgram.getName() + " " + currentProgram.getLanguageID() + " tables=" + count);
  }
}
