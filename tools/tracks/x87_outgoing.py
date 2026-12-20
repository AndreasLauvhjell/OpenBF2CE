#!/usr/bin/env python3
"""List compare-and-pop survivors reaching outgoing x87 argument stores.

[CHOSEN, not recovered] Conservative inspection aid, not an equivalence check.
Follows local branches until the next call/return, for at most 128 instructions.
Initial stack depth is unknown: candidates require manual stack reconstruction.
"""
import argparse
import csv
from pathlib import Path
import re
import subprocess
import sys

POPS = {"fucompi", "fucomip", "fcompi", "fcomip", "fcompp", "fucompp"}


def procedures(text):
    headers = list(re.finditer(r"^([0-9a-f]+) <[^\n]+>:\s*$", text, re.M))
    result = {}
    for i, header in enumerate(headers):
        end = headers[i + 1].start() if i + 1 < len(headers) else len(text)
        instructions = []
        for line in text[header.end():end].splitlines():
            match = re.match(r"\s*([0-9a-f]+):\s+(\S+)\s*(.*)", line)
            if match:
                instructions.append((int(match[1], 16), match[2], match[3]))
        result[int(header[1], 16)] = instructions
    return result


def survivors(instructions):
    """Yield (comparison, store) sites; only surviving values carry the tag."""
    addresses = {instruction[0]: i for i, instruction in enumerate(instructions)}
    found = set()
    for origin, (comparison, operation, _) in enumerate(instructions):
        if operation not in POPS:
            continue
        # Seven possible surviving entries after one pop, six after two.
        pending = [(origin + 1, (True,) * (6 if operation.endswith("pp") else 7), 0)]
        seen = set()
        while pending:
            index, incoming, distance = pending.pop()
            if index >= len(instructions) or distance >= 128 or (index, incoming) in seen:
                continue
            seen.add((index, incoming))
            address, op, operands = instructions[index]
            if op.startswith(("call", "ret")):
                continue
            stack = list(incoming)
            regs = [int(n or 0) for n in re.findall(r"%st(?:\((\d+)\))?", operands)]
            try:
                if op == "fld":
                    stack.insert(0, stack[regs[0]])
                elif op.startswith(("fld", "fild")) and op != "fldcw":
                    stack.insert(0, False)
                elif op == "fxch":
                    n = regs[0] if regs else 1
                    stack[0], stack[n] = stack[n], stack[0]
                elif op in ("fst", "fstp"):
                    stack[regs[0]] = stack[0]
                    if op == "fstp":
                        stack.pop(0)
                elif op.startswith(("fstp", "fistp", "fsts", "fstl")):
                    if stack[0] and re.search(r"\(%esp\)", operands):
                        found.add((comparison, address))
                    if op.startswith(("fstp", "fistp")):
                        stack.pop(0)
                elif op in ("fcompp", "fucompp"):
                    del stack[:2]
                elif op in POPS or op in ("fcomp", "fcomps", "fcompl", "fucomp"):
                    stack.pop(0)
                elif re.match(r"fi?(add|subr?|mul|divr?)(p|s|l)?$", op) or op == "fpatan":
                    destination = regs[-1] if len(regs) == 2 else (1 if op.endswith("p") or op == "fpatan" else 0)
                    stack[destination] = stack[destination] or stack[0]
                    if op.endswith("p") or op == "fpatan":
                        stack.pop(0)
                elif op.startswith("fcmov"):
                    stack[0] = stack[0] or stack[regs[0]]
            except IndexError:
                continue
            # Unknown initial depth adds phantom bottom entries. Eight is not a
            # safe cap for this padded stack even though the real FPU has eight slots.
            if len(stack) > 15:
                continue
            outgoing = tuple(stack)
            if op.startswith("j"):
                target = re.match(r"(?:0x)?([0-9a-f]+)\b", operands)
                if target and int(target[1], 16) in addresses:
                    pending.append((addresses[int(target[1], 16)], outgoing, distance + 1))
                if op.startswith("jmp"):
                    continue
            pending.append((index + 1, outgoing, distance + 1))
    return sorted(found)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--table", type=Path, default=Path(__file__).resolve().parents[2] / "docs/tracks/bf2/physics-arithmetic.csv")
    parser.add_argument("--priorities", nargs="+", default=["8", "9", "11"])
    parser.add_argument("--extra-addresses", nargs="*", default=[], type=lambda value: int(value, 0),
                        help="also inspect supporting functions outside the selected table groups")
    args = parser.parse_args()
    text = subprocess.check_output(["objdump", "-d", "--no-show-raw-insn", str(args.binary)], text=True)
    functions = procedures(text)
    rows = list(csv.DictReader(args.table.open()))
    writer = csv.writer(sys.stdout)
    writer.writerow(["function", "elf_address", "compare_pop", "outgoing_store"])
    selected = {int(row["elf_address"], 16): row for row in rows
                if row["priority"] in args.priorities and row["verdict"] == "corrected"}
    for address in args.extra_addresses:
        selected.setdefault(address, {"elf_address": f"0x{address:08x}",
                                     "function": f"supporting ELF function 0x{address:08x}"})
    inspected = 0
    for row in selected.values():
        address = int(row["elf_address"], 16)
        if address not in functions:
            raise ValueError("missing ELF function " + row["elf_address"])
        inspected += 1
        for comparison, store in survivors(functions[address]):
            writer.writerow([row["function"], row["elf_address"], f"0x{comparison:08X}", f"0x{store:08X}"])
    print(f"Inspected {inspected} corrected functions", file=sys.stderr)


if __name__ == "__main__":
    main()
