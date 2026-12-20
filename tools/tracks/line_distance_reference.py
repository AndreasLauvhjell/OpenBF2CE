#!/usr/bin/env python3
"""[CHOSEN, not recovered] Derive numeric segment-distance and capsule-edge oracles.

The output contains addresses, operation classes and numeric operands only. The
test interpreter executes the image's arithmetic without using the C++ solver.
"""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "Code/Tests/line_distance_program.inc"
CAPSULE_OUTPUT = ROOT / "Code/Tests/capsule_edge_program.inc"
BASIS_OUTPUT = ROOT / "Code/Tests/orthonormal_basis_program.inc"
LOOK_OUTPUT = ROOT / "Code/Tests/look_at_program.inc"
IMAGE_SHA256 = "375142257fd35ccef948701755ec133015251664eb8bdf8b5c1ef0b95379d675"
START, END = 0x083AA890, 0x083AAE40
REGISTERS = {name: index for index, name in enumerate(("eax", "ebx", "ecx", "edx", "ebp", "esp", "xmm0", "xmm1"))}
REGISTERS.update(esi=8, edi=9)
REGISTERS.update(xmm2=10)


def memory(operand):
    match = re.fullmatch(r"(-?0x[0-9a-f]+)?\(%(\w+)\)", operand)
    if match:
        return REGISTERS[match[2]], int(match[1] or "0", 16)
    if re.fullmatch(r"0x[0-9a-f]+", operand):
        return -1, int(operand, 16)
    raise ValueError("unsupported memory operand: " + operand)


def stack(operand):
    if operand == "%st":
        return 0
    match = re.fullmatch(r"%st\((\d)\)", operand)
    if not match or int(match[1]) > 7:
        raise ValueError("unsupported stack operand: " + operand)
    return int(match[1])


def classify(operation, operand, start=START, end=END):
    """Return operation, destination/source stack indices and memory descriptor."""
    empty = (-1, 0)
    if operation == "flds":
        return "LoadFloat", 0, 0, memory(operand)
    if operation == "fld":
        return "LoadStack", 0, stack(operand), empty
    if operation in ("fld1", "fldz"):
        return ("LoadOne" if operation == "fld1" else "LoadZero"), 0, 0, empty
    if operation == "fxch":
        return "Swap", stack(operand), 0, empty
    if operation in ("fstp", "fsts", "fstps"):
        if operand.startswith("%st"):
            return "StoreStackPop", stack(operand), 0, empty
        indexed = re.fullmatch(r"\(%(\w+),%(\w+),(\d)\)", operand)
        if indexed:
            return ("StoreFloatPop" if operation == "fstps" else "StoreFloat"), int(indexed[3]), REGISTERS[indexed[2]], (REGISTERS[indexed[1]], 0)
        return ("StoreFloatPop" if operation == "fstps" else "StoreFloat"), 0, 0, memory(operand)
    if operation in ("fabs", "fchs", "fsqrt"):
        return {"fabs": "Absolute", "fchs": "Negate", "fsqrt": "SquareRoot"}[operation], 0, 0, empty
    if operation in ("fucomi", "fucompi"):
        return ("ComparePop" if operation == "fucompi" else "Compare"), 0, stack(operand.split(",")[0]), empty
    binary = {"fadd": "Add", "fmul": "Multiply", "fsub": "Subtract", "fsubr": "ReverseSubtract", "fdiv": "Divide", "fdivr": "ReverseDivide"}
    if operation in binary:
        source, destination = operand.split(", ")
        return binary[operation], stack(destination), stack(source), empty
    if operation.endswith("s") and operation[:-1] in binary:
        return binary[operation[:-1]] + "Float", 0, 0, memory(operand)
    # LLVM's AT&T pop-subtract/divide spellings reverse the Intel mnemonic.
    pop = {"faddp": "AddPop", "fmulp": "MultiplyPop", "fsubp": "ReverseSubtractPop", "fsubrp": "SubtractPop", "fdivp": "ReverseDividePop", "fdivrp": "DividePop"}
    if operation in pop:
        return pop[operation], stack(operand.split(", ")[1]), 0, empty
    if operation == "movss":
        source, destination = operand.split(", ")
        if destination.startswith("%xmm"):
            return "LoadBits", REGISTERS[destination[1:]], 0, memory(source)
        return "StoreBits", REGISTERS[source[1:]], 0, memory(destination)
    if operation == "andnps":
        source, destination = operand.split(", ")
        return "AndNot", REGISTERS[destination[1:]], REGISTERS[source[1:]], empty
    if operation == "ucomiss":
        source, destination = operand.split(", ")
        if source.startswith("%"):
            return "CompareRegisters", REGISTERS[destination[1:]], REGISTERS[source[1:]], empty
        return "CompareFloat", REGISTERS[destination[1:]], 0, memory(source)
    if operation == "xorb":
        source, destination = operand.split(", ")
        if source != "$-0x80":
            raise ValueError("unexpected byte mask")
        return "FlipSignByte", 0, 0, memory(destination)
    if operation == "movl":
        source, destination = operand.split(", ")
        if destination in ("%ebp", "%esp"):
            return None  # the interpreter supplies a fixed logical call frame
        if destination.startswith("%"):
            register = REGISTERS[destination[1:]]
            if source.startswith("$"):
                return "LoadImmediate", register, 0, (-1, int(source[1:], 0))
            if source.startswith("%"):
                return "CopyRegister", register, REGISTERS[source[1:]], empty
            return "LoadPointer", register, 0, memory(source)
        if source.startswith("%"):
            return "StoreRegister", REGISTERS[source[1:]], 0, memory(destination)
        if source.startswith("$"):
            base,offset=memory(destination)
            return "StoreImmediate", int(source[1:],0)&0xffffffff, 0, (base,offset)
        raise ValueError("unexpected immediate memory store")
    if operation == "leal":
        source, destination = operand.split(", ")
        if "%eiz" in source:
            return None
        if source == "(" + destination + ")":
            return None
        return "Address", REGISTERS[destination[1:]], 0, memory(source)
    if operation in ("xorl", "xorps"):
        source, destination = operand.split(", ")
        if source != destination:
            raise ValueError("unexpected nonzeroing xor")
        return "ZeroRegister", REGISTERS[destination[1:]], int(operation == "xorps"), empty
    if operation == "incl":
        return "Increment", REGISTERS[operand[1:]], 0, empty
    if operation == "cmpl":
        source, destination = operand.split(", ")
        if not source.startswith("$"):
            raise ValueError("unexpected comparison operand")
        return "CompareInteger", REGISTERS[destination[1:]], 0, (-1, int(source[1:], 0))
    if operation in ("jmp", "jb", "jbe", "ja", "jae", "je", "jne", "jp"):
        target = int(operand.split()[0], 16)
        if not start <= target < end:
            raise ValueError("branch leaves the inspected function")
        return {"jmp": "Jump", "jb": "Below", "jbe": "BelowEqual", "ja": "Above", "jae": "AboveEqual", "je": "Equal", "jne": "NotEqual", "jp": "Unordered"}[operation], 0, 0, (-1, target)
    if operation == "calll":
        if operand.split()[0] == "0x83aaf90":
            return "Basis", 0, 0, empty
        if operand.split()[0] != "0x804f3e0":
            raise ValueError("unexpected call")
        return "SquareRootFloat", 0, 0, (REGISTERS["esp"], 0)
    if operation == "retl":
        return "Return", 0, 0, empty
    if operation in ("pushl", "popl", "subl", "addl", "nop"):
        return None
    raise ValueError("unsupported instruction class: " + operation)


def derive(image, capsule=False, basis=False, look=False):
    raw = Path(image).read_bytes()
    if hashlib.sha256(raw).hexdigest() != IMAGE_SHA256:
        raise ValueError("expected the original bf2 ia-32 image")
    start, end, last = (0x083AB170, 0x083AB9C0, 0x083AB9BB) if capsule else (START, END, 0x083AAE3D)
    if basis:start,end,last=0x083B9840,0x083B9D70,0x083B9D64
    if look:start,end,last=0x083B7230,0x083B75C8,0x083B75C4
    listing = subprocess.check_output(["objdump", "-d", "--no-show-raw-insn", f"--start-address={start}", f"--stop-address={end}", str(image)], text=True)
    instructions, absolute = [], set()
    for line in listing.splitlines():
        match = re.match(r"^\s*([0-9a-f]+):\s+(\w+)\s*(.*?)\s*$", line)
        if not match:
            continue
        address = int(match[1], 16)
        if not start <= address < end:
            continue
        decoded = classify(match[2], match[3].split("#")[0].strip(), start, end)
        if decoded is None:
            continue
        operation, destination, source, (base, offset) = decoded
        if base == -1 and (operation.endswith("Float") or operation == "LoadBits"):
            absolute.add(offset)
        instructions.append((address, operation, destination, source, base, offset))
    if not instructions or instructions[-1][0] != last:
        raise ValueError("incomplete function instruction range")
    phoff, count = struct.unpack_from("<I", raw, 28)[0], struct.unpack_from("<H", raw, 44)[0]
    segments = [struct.unpack_from("<8I", raw, phoff + i * 32) for i in range(count)]
    constants = []
    for address in sorted(absolute):
        segment = next((s for s in segments if s[0] == 1 and s[2] <= address <= s[2] + s[4] - 4), None)
        if not segment:
            raise ValueError("constant has no file mapping")
        constants.append((address, struct.unpack_from("<I", raw, segment[1] + address - segment[2])[0]))
    prefix = "look_" if look else "basis_" if basis else "capsule_" if capsule else ""
    lines = ["// [TEMP] [CHOSEN, not recovered] Numeric instruction oracle data.", "// bf2 SHA-256 " + IMAGE_SHA256, f"static const Word {prefix}constants[] = {{"]
    lines += [f"    {{0x{address:08X},0x{bits:08X}}}," for address, bits in constants]
    lines += ["};", f"static const Instruction {prefix}program[] = {{"]
    for address, operation, destination, source, base, offset in instructions:
        encoded = f"0x{offset:X}" if offset >= 0 else str(offset)
        lines.append(f"    {{0x{address:08X},Op::{operation},{destination},{source},{base},{encoded}}},")
    return "\n".join(lines + ["};", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", required=True, type=Path)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--write", action="store_true")
    group.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for capsule,output in ((False,OUTPUT),(True,CAPSULE_OUTPUT)):
        result = derive(args.image,capsule)
        if args.write:
            output.write_text(result)
        elif output.read_text() != result:
            raise SystemExit(output.name + " differs from the original image")
    result=derive(args.image,basis=True)
    if args.write:BASIS_OUTPUT.write_text(result)
    elif BASIS_OUTPUT.read_text()!=result:raise SystemExit(BASIS_OUTPUT.name+" differs from the original image")
    result=derive(args.image,look=True)
    if args.write:LOOK_OUTPUT.write_text(result)
    elif LOOK_OUTPUT.read_text()!=result:raise SystemExit(LOOK_OUTPUT.name+" differs from the original image")
    print("geometry references: original functions and constants agree")


if __name__ == "__main__":
    main()
