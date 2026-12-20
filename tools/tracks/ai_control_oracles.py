#!/usr/bin/env python3
"""[CHOSEN, not recovered] Emit native x87 test oracles from original AI instructions.

Only the scalar regulator bodies are admitted. Integer pointer plumbing is
relocated for native pointers; arithmetic, branches and binary32 stores retain
their original order. No engine or game service runs in these oracles.
"""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess

FUNCTIONS = [("intersection", 0x2b09c0, 0x2b0c2b), ("linear", 0x2b0c30, 0x2b0de8), ("linearDebug", 0x2b0df0, 0x2b0fd8),
             ("angle", 0x2b0fe0, 0x2b1169), ("angleDebug", 0x2b1170, 0x2b1319),
             ("outer", 0x2b1870, 0x2b1922), ("outerDebug", 0x2b1930, 0x2b19f2),
             ("acceleration", 0x2b1a00, 0x2b1ab3), ("accelerationDebug", 0x2b1ac0, 0x2b1b82),
             ("internal", 0x2b1b90, 0x2b1cd4), ("adaptive", 0x2b1ce0, 0x2b1ee3),
             ("simple", 0x2b2030, 0x2b2074)]


def generate(binary):
    data = binary.read_bytes()
    if data[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", data, 18)[0] != 3:
        raise ValueError("expected little-endian ia-32 ELF")
    phoff = struct.unpack_from("<I", data, 28)[0]
    segments = [struct.unpack_from("<8I", data, phoff + i * 32)
                for i in range(struct.unpack_from("<H", data, 44)[0])]
    constants = []

    def constant(address):
        for kind, offset, va, _, size, *_ in segments:
            if kind == 1 and va <= address <= va + size - 4:
                word = struct.unpack_from("<I", data, offset + address - va)[0]
                if word not in constants: constants.append(word)
                return constants.index(word) * 4
        raise ValueError(f"unmapped constant {address:x}")

    functions = []
    for name, start, end in FUNCTIONS:
        text = subprocess.check_output(["objdump", "-d", "-M", "intel", "--no-show-raw-insn",
            f"--start-address={start}", f"--stop-address={end}", str(binary)], text=True)
        code = []
        adaptive = name == "adaptive"
        geometry = name == "intersection"

        def memory(operand):
            operand = re.sub(r"\[ebp \+ 0x([0-9a-f]+)\]", lambda m: f"[rdi + {int(m[1],16)-8}]", operand)
            operand = re.sub(r"\[ebp - 0x([0-9a-f]+)\]", lambda m: f"[rcx + {int(m[1],16)*2}]", operand)
            operand = re.sub(r"\[ebx - 0x([0-9a-f]+)\]", lambda m: f"[rdx + {constant(0x4b30c4-int(m[1],16))}]", operand)
            operand = re.sub(r"\[ecx - 0x([0-9a-f]+)\]", lambda m: f"[rdx + {constant(0x4b30c4-int(m[1],16))}]", operand)
            if geometry:
                for reg, base, offset in (("edx", "rdi", 0), ("ecx", "rdi", 8),
                                           ("esi", "rdi", 16), ("eax", "rdi", 24), ("edi", "rsi", 0)):
                    operand = re.sub(r"\[" + reg + r"(?: \+ 0x([0-9a-f]+))?\]",
                        lambda m: f"[{base} + {offset + int(m[1] or '0',16)}]", operand)
                return operand
            operand = re.sub(r"\[esp(?: \+ 0x([0-9a-f]+))?\]", lambda m: f"[rsi + {int(m[1] or '0',16)}]", operand)
            for a, b in (("[esi]", "[r13]" if adaptive else "[rsi]"), ("[edi]", "[r12]"),
                         ("[eax]", "[r8]" if adaptive else "[rsi]"), ("[edx]", "[r9]")):
                operand = operand.replace(a, b)
            return operand

        for line in text.splitlines():
            m = re.match(r"\s*([0-9a-f]+):\s+(\w+)\s*(.*)", line)
            if not m: continue
            address, op, operand = int(m[1],16), m[2], m[3].strip()
            code.append(f"L{address:x}_%=:")
            if op.startswith("f"):
                code.append(op + " " + memory(operand))
            elif op.startswith("j"):
                target = int(operand.split()[0],16)
                if not start <= target < end: raise ValueError("nonlocal branch")
                code.append(op + f" L{target:x}_%=")
            elif op.startswith("ret"):
                code.append("jmp Lend_%=")
            elif op.startswith("call"):
                if "[edx + 0xc]" in operand:
                    code.append("fld dword ptr [rdi + 64]")
                elif "@plt" in operand and "internalAngle" in operand:
                    code.append("jmp Lend_%=")
                elif "get_pc_thunk" not in operand:
                    raise ValueError("unadmitted call: " + line)
            elif op in ("movss", "ucomiss"):
                code.append(op + " " + memory(operand))
            elif geometry and op == "mov" and operand == "eax, 0x1":
                code.append("mov dword ptr [rsi + 8], 1")
            elif geometry and op == "xor" and operand == "eax, eax":
                code.append("mov dword ptr [rsi + 8], 0")
            elif adaptive and op == "mov" and re.fullmatch(r"(?:eax|edx|edi|esi), dword ptr \[ebp \+ 0x(?:10|14|18|1c|24)\]", operand):
                reg, arg = re.fullmatch(r"(\w+), dword ptr \[ebp \+ 0x(\w+)\]", operand).groups()
                registers = dict(eax="r8", edx="r9", edi="r12", esi="r13")
                offset = {0x10:0, 0x14:4, 0x18:8, 0x1c:12, 0x24:16}[int(arg,16)]
                code.append(f"lea {registers[reg]}, [rsi + {offset}]")
            elif adaptive and op == "mov" and re.search(r"\[ebp - 0x(?:14|18|1c)\]", operand):
                operand = memory(operand).replace("dword ptr", "qword ptr")
                for a,b in (("eax","r8"),("edx","r9")): operand = re.sub(r"\b"+a+r"\b",b,operand)
                code.append(op + " " + operand)
            elif not geometry and op in ("mov", "and") and ("[ebp - 0x" in operand or op == "and"):
                # Integer sign clearing of the outer limit or the stored travel.
                if "ebp - 0x" in operand or operand == "eax, 0x7fffffff":
                    operand = memory(operand).replace("eax", "r8d")
                    code.append(op + " " + operand)
            elif not adaptive and op == "mov" and re.fullmatch(r"eax, dword ptr \[ebp \+ 0x20\]", operand) and name.startswith("outer"):
                code.append("mov r8d, dword ptr [rdi + 24]")
        code += ["Lend_%=:"]
        # Reject surviving original addressing rather than silently emitting a bad oracle.
        if re.search(r"\b(?:ebp|esp|ebx|eax|edx|esi|edi)\b", "\n".join(code)):
            raise ValueError(f"unrelocated operand in {name}")
        lines = [f"inline void {name}(const float* input, float* output)", "{", "    float args[17]; std::memcpy(args, input, sizeof args);", "    alignas(16) unsigned char scratch[1024] = {};", "    __asm__ volatile(", '        ".intel_syntax noprefix\\n"']
        lines += ['        "'+s+'\\n"' for s in code]
        lines += ['        ".att_syntax prefix\\n"', '        : : "D"(args), "S"(output), "d"(constants), "c"(scratch)', '        : "cc", "memory", "r8", "r9", "r12", "r13", "xmm0", "xmm1", "xmm2", "xmm3", "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");', "}"]
        functions.append(f"// Original ELF 0x{start:08X}..0x{end:08X}.\n"+"\n".join(lines))
    functions.append('''// Original ELF 002B6B04..002B6B41, also 002B71AA..002B71E2 and 002B74DE..002B750F.
inline void entryAcceleration(const float* args, float* output)
{
    float timer;
    __asm__ volatile(
        ".intel_syntax noprefix\\n"
        "fld dword ptr [rdi + 64]\\n"
        "fld dword ptr [rdi]\\n"
        "fld dword ptr [rdi + 4]\\n"
        "fxch st(2)\\n"
        "fstp dword ptr [rcx]\\n"
        "fld dword ptr [rcx]\\n"
        "fdivr dword ptr [rdx + ONE]\\n"
        "fmul st(1), st\\n"
        "fmul st(2), st\\n"
        "fmul dword ptr [rdi + 8]\\n"
        "fxch st(1)\\n"
        "fstp dword ptr [rsi]\\n"
        "fxch st(1)\\n"
        "fstp dword ptr [rsi + 4]\\n"
        "fstp dword ptr [rsi + 8]\\n"
        ".att_syntax prefix\\n"
        : : "D"(args), "S"(output), "d"(constants), "c"(&timer)
        : "cc", "memory", "st", "st(1)", "st(2)");
}
'''.replace('ONE', str(constant(0x49cb2c))))
    return ("// [TEMP] [CHOSEN, not recovered] Generated by tools/tracks/ai_control_oracles.py.\n"
            "// Original AI ELF SHA256: " + hashlib.sha256(data).hexdigest() + "\n"
            "#ifndef BF2_TEST_AI_CONTROL_INSTRUCTION_ORACLES_H\n#define BF2_TEST_AI_CONTROL_INSTRUCTION_ORACLES_H\n"
            "#include <cstdint>\n#include <cstring>\n#if defined(__x86_64__) && !defined(_MSC_VER)\nnamespace ai_control_oracle {\n"
            "static const std::uint32_t constants[] = {" + ",".join(f"0x{x:08x}u" for x in constants) + "};\n" +
            "\n".join(functions) + "\n}\n#endif\n#endif\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    generated = generate(args.binary)
    if args.check:
        if args.output.read_text() != generated:
            raise SystemExit("AI control instruction oracle is stale")
        print("AI control instruction oracle matches original ELF")
    else:
        args.output.write_text(generated)


if __name__ == "__main__":
    main()
