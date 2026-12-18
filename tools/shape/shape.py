#!/usr/bin/env python3
"""Compare name-matched ELF function shapes without executing either image.

Requires Python 3.10+, GNU objdump, nm and c++filt. See README.md for the
instruction model, coverage limitations, scoring and reproducibility contract.
"""
from __future__ import annotations

import argparse
import bisect
import collections
import csv
import dataclasses
import difflib
import hashlib
import io
import inspect
import itertools
import json
import os
import posixpath
from pathlib import Path
import re
import struct
import subprocess
import sys

VERSION = 3
DETAIL_LIMIT = 300
OPS = ("add", "subtract", "multiply", "divide", "sqrt", "compare", "to_integer")
COMPONENTS = ("call_multiset", "call_order", "floats", "integers", "strings",
              "arithmetic", "branches", "loops", "fields_read", "fields_written")
WEIGHTS = dict(zip(COMPONENTS, (8, 4, 24, 8, 12, 30, 4, 2, 4, 4)))
HEADER = re.compile(r"^([0-9a-f]+) <(.*)>:$")
INSTRUCTION = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)(?:\s+(.*))?$")
REGISTER = re.compile(r"^(?:[re]?(?:ax|bx|cx|dx|si|di|bp|sp)|[abcd][lh]|[sd]il|[bs]pl|r\d+[dwb]?|[xyz]mm\d+)$")
# Recognized scalar instructions contribute only the features described in README.md.
SCALAR_INSTRUCTIONS = frozenset("""adc add and bsf bsr bswap bt btc btr bts call cbw cdq cdqe clc cld cmc cmp
cmpxchg cmpxchg8b cmpxchg16b cpuid cqo cwd cwde dec div enter hlt idiv imul inc incsspd incsspq int int3
lahf lea leave lfence mfence mov movabs movsx movsxd movzx mul neg nop not
or pause pop popf popfd popfq push pushf pushfd pushfq rcl rcr rdrand rdseed
rdsspd rdsspq rdtsc rdtscp ret retf retq rol ror sahf sal sar sbb sfence shl
shld shr shrd stc std sub syscall sysenter test ud2 xadd xchg xor
endbr32 endbr64 movs movsb movsw movsd movsq stos stosb stosw stosd stosq
cmps cmpsb cmpsw cmpsd cmpsq scas scasb scasw scasd scasq
""".split())
CONDITIONS = frozenset("a ae b be c e g ge l le na nae nb nbe nc ne ng nge nl nle no np ns nz o p pe po s z".split())
SCALAR_INSTRUCTIONS |= frozenset(p + c for p in ("j", "set", "cmov") for c in CONDITIONS)
SCALAR_INSTRUCTIONS |= frozenset("jmp jcxz jecxz jrcxz loop loope loopne loopz loopnz".split())
X87_INSTRUCTIONS = frozenset("""fabs fadd faddp fiadd fsub fsubp fsubr fsubrp fisub fisubr fmul fmulp fimul
fdiv fdivp fdivr fdivrp fidiv fidivr fsqrt fcom fcomp fcompp fcomi fcomip
fucom fucomp fucompp fucomi fucomip ficom ficomp fist fistp fisttp fild fld
fld1 fldz fldpi fldl2e fldl2t fldlg2 fldln2 fst fstp fldcw fstcw fnstcw
fstsw fnstsw fchs fxch ffree fnop fwait wait finit fninit fclex fnclex
fcmovb fcmovbe fcmove fcmovnb fcmovnbe fcmovne fcmovnu fcmovu
""".split())
VECTOR_MOVES = frozenset("movaps movups movapd movupd movdqa movdqu movss movsd movd movq".split())
VECTOR_AUX = frozenset("pxor pand pandn por pcmpeqd".split())
COMPARE_PREDICATES = frozenset("""eq lt le unord neq nlt nle ord eq_uq nge ngt false
neq_oq ge gt true eq_os lt_oq le_oq unord_s neq_us nlt_uq nle_uq ord_s eq_us
nge_uq ngt_uq false_os neq_os ge_oq gt_oq true_us""".split())
VECTOR_FLOAT = frozenset(op + form for op in (
    "add", "sub", "mul", "div", "sqrt", "min", "max",
    *("cmp" + p for p in COMPARE_PREDICATES)) for form in ("ss", "sd", "ps", "pd"))
VECTOR_FLOAT |= frozenset(op + form for op in ("and", "andn", "or", "xor") for form in ("ps", "pd"))
VECTOR_FLOAT |= frozenset(op + form for op in ("comi", "ucomi") for form in ("ss", "sd"))
VECTOR_CONVERSIONS = frozenset("""cvtsi2ss cvtsi2sd cvtss2sd cvtsd2ss
cvtss2si cvtsd2si cvttss2si cvttsd2si cvtps2dq cvttps2dq""".split())
PREFIXES = frozenset("lock rep repz repnz repe repne bnd notrack data16 addr32 cs ds es ss fs gs".split())


def command(args, **kwargs):
    return subprocess.check_output(args, text=True, encoding="utf-8", errors="replace",
                                   env={**os.environ, "LC_ALL": "C"}, **kwargs)


def normalize(name):
    """Normalize ABI spellings only; never erase overload parameter widths."""
    name = re.sub(r"@(?:plt|GLIBC[^ ]*|GLIBCXX[^ ]*|CXXABI[^ ]*)$", "", name)
    name = name.replace("[abi:cxx11]", "").replace("std::__cxx11::", "std::")
    name = name.replace("std::basic_string<char, std::char_traits<char>, std::allocator<char> >", "std::string")
    return name


def reg(s):
    s = s.strip()
    aliases = {"eax": "rax", "ax": "rax", "al": "rax", "ah": "rax",
               "ebx": "rbx", "bx": "rbx", "bl": "rbx", "bh": "rbx",
               "ecx": "rcx", "cx": "rcx", "cl": "rcx", "ch": "rcx",
               "edx": "rdx", "dx": "rdx", "dl": "rdx", "dh": "rdx",
               "esi": "rsi", "si": "rsi", "sil": "rsi", "edi": "rdi", "di": "rdi", "dil": "rdi",
               "ebp": "rbp", "bp": "rbp", "esp": "rsp", "sp": "rsp"}
    return aliases.get(s, re.sub(r"^(r\d+)[dwb]$", r"\1", s))


def number(s):
    if s is None:
        return None
    try:
        return int(s.strip(), 0)
    except ValueError:
        return None


def operands(s):
    # Commas inside an addressing expression are not used by Intel syntax.
    return [x.strip() for x in s.split(",")] if s else []


@dataclasses.dataclass(frozen=True)
class Symbol:
    address: int
    size: int
    raw: str
    name: str


@dataclasses.dataclass
class Section:
    name: str
    address: int
    offset: int
    size: int
    flags: int
    kind: int


class ELF:
    """Read allocated ELF sections; reject unsupported byte orders/machines."""
    def __init__(self, path):
        self.path = Path(path)
        self.data = self.path.read_bytes()
        if self.data[:4] != b"\x7fELF" or self.data[5] != 1:
            raise ValueError(f"not a little-endian ELF: {path}")
        self.bits = {1: 32, 2: 64}[self.data[4]]
        if struct.unpack_from("<H", self.data, 18)[0] not in (3, 62):
            raise ValueError(f"not an x86 ELF: {path}")
        if self.bits == 32:
            off = struct.unpack_from("<I", self.data, 32)[0]
            width, count, names = struct.unpack_from("<HHH", self.data, 46)
            fmt = "<IIIIIIIIII"
        else:
            off = struct.unpack_from("<Q", self.data, 40)[0]
            width, count, names = struct.unpack_from("<HHH", self.data, 58)
            fmt = "<IIQQQQIIQQ"
        if not count or names == 0xffff:
            raise ValueError("extended section numbering is not supported")
        headers = [struct.unpack_from(fmt, self.data, off + i * width) for i in range(count)]
        strings = headers[names]
        names_data = self.data[strings[4]:strings[4] + strings[5]]
        self.sections = []
        for h in headers:
            end = names_data.find(b"\0", h[0])
            self.sections.append(Section(names_data[h[0]:end].decode("ascii", "replace"),
                                         h[3], h[4], h[5], h[2], h[1]))
        self.allocated = sorted((s for s in self.sections if s.flags & 2 and s.size), key=lambda s: s.address)
        self.starts = [s.address for s in self.allocated]

    def section(self, address):
        i = bisect.bisect_right(self.starts, address) - 1
        if i >= 0 and address < self.allocated[i].address + self.allocated[i].size:
            return self.allocated[i]
        return None

    def read(self, address, size, readonly=False):
        s = self.section(address)
        if not s or s.kind == 8 or address + size > s.address + s.size:
            return None
        if readonly and (s.flags & 1 or s.flags & 4):
            return None
        off = s.offset + address - s.address
        return self.data[off:off + size]

    def string(self, address):
        s = self.section(address)
        if not s or s.flags & 5 or s.kind == 8:
            return None
        raw = self.read(address, min(4096, s.address + s.size - address))
        if not raw or b"\0" not in raw:
            return None
        raw = raw.split(b"\0", 1)[0]
        if len(raw) < 3 or any(b < 32 and b not in (9, 10, 13) for b in raw):
            return None
        try:
            return raw.decode("utf-8")
        except UnicodeDecodeError:
            return None


def symbols(path):
    rows = []
    for line in command(["nm", "-n", "-S", "--defined-only", str(path)]).splitlines():
        p = line.split()
        if len(p) == 4 and p[2] in "TtWw":
            rows.append((int(p[0], 16), int(p[1], 16), p[3]))
        elif len(p) == 3 and p[1] in "TtWw":
            rows.append((int(p[0], 16), 0, p[2]))
    names = command(["c++filt"], input="\n".join(r[2] for r in rows) + "\n").splitlines()
    # Unsized labels end at the next text symbol, bounded by their executable section.
    image = ELF(path)
    starts = sorted(set(r[0] for r in rows))
    result = []
    for (address, size, raw), name in zip(rows, names):
        section = image.section(address)
        if not section or not section.flags & 4:
            continue
        if not size:
            j = bisect.bisect_right(starts, address)
            size = min(starts[j] if j < len(starts) else section.address + section.size,
                       section.address + section.size) - address
        result.append(Symbol(address, size, raw, normalize(name)))
    return image, result


@dataclasses.dataclass
class Shape:
    calls: list = dataclasses.field(default_factory=list)
    floats: list = dataclasses.field(default_factory=list)
    integers: list = dataclasses.field(default_factory=list)
    strings: list = dataclasses.field(default_factory=list)
    arithmetic: dict = dataclasses.field(default_factory=lambda: dict.fromkeys(OPS, 0))
    branches: int = 0
    loops: int = 0
    fields_read: list = dataclasses.field(default_factory=list)
    fields_written: list = dataclasses.field(default_factory=list)
    instructions: int = 0
    unknown_indirect: int = 0
    this_candidate: bool = False
    evidence: list = dataclasses.field(default_factory=list)
    entry_target: str = ""
    guards: list = dataclasses.field(default_factory=list)
    string_wrapper: bool = False
    structural_folds: list = dataclasses.field(default_factory=list)
    outline_targets: list = dataclasses.field(default_factory=list)
    unsupported: list = dataclasses.field(default_factory=list)


def arithmetic(mnemonic, ops):
    m = mnemonic.removesuffix("q") if mnemonic.startswith("f") else mnemonic
    if m.startswith(("fadd", "fiadd")) or re.fullmatch(r"v?add(?:ss|sd|ps|pd)", m):
        return "add"
    if m.startswith(("fsub", "fisub")) or re.fullmatch(r"v?sub(?:ss|sd|ps|pd)", m):
        return "subtract"
    if m.startswith(("fmul", "fimul")) or re.fullmatch(r"v?mul(?:ss|sd|ps|pd)", m):
        return "multiply"
    if m.startswith(("fdiv", "fidiv")) or re.fullmatch(r"v?div(?:ss|sd|ps|pd)", m):
        return "divide"
    if m == "fsqrt" or re.fullmatch(r"v?sqrt(?:ss|sd|ps|pd)", m):
        return "sqrt"
    if m.startswith(("fcom", "fucom", "ficom")) or re.fullmatch(r"v?(?:u?comi|cmp[a-z_]*)(?:ss|sd|ps|pd)", m):
        return "compare"
    if m.startswith("fist") or re.fullmatch(r"v?cvtt?(?:ss|sd|ps|pd)2(?:si|dq|pi)", m):
        return "to_integer"
    # Integer arithmetic is separate from FP: pointer/index arithmetic is noisy.
    return None


def memory(operand, regs, comment=""):
    """Return (provenance, offset) for simple base+constant addressing."""
    match = re.search(r"\[([^\]]+)\]", operand)
    if match:
        expr = match[1].replace(" ", "")
        if expr.startswith("rip"):
            target = re.match(r"\s*([0-9a-f]+)", comment)
            return ("address", int(target[1], 16)) if target else (None, 0)
        direct = number(expr)
        if direct is not None:
            return "address", direct
        base = re.fullmatch(r"([a-z][a-z0-9]*)([+-](?:0x[0-9a-f]+|\d+))?", expr)
        if base:
            kind, offset = regs.get(reg(base[1]), (None, 0))
            return kind, offset + (number(base[2]) or 0)
    absolute = re.search(r"(?:ds:|cs:)(0x[0-9a-f]+)", operand)
    return ("address", int(absolute[1], 16)) if absolute else (None, 0)


def vector_width(args):
    """Return vector bytes from the explicit registers, or zero without one."""
    widths = {"xmm": 16, "ymm": 32, "zmm": 64}
    return max((widths[r] for a in args for r in re.findall(r"\b([xyz]mm)\d+\b", a)), default=0)


def float_form(m):
    """Return source element bytes and whether all vector lanes are consumed."""
    conversion = re.fullmatch(r"v?cvtt?(ss|sd|ps|pd)2(?:si|dq|pi|ss|sd)", m)
    suffix = conversion[1] if conversion else m[-2:]
    if suffix in ("ss", "sd", "ps", "pd"):
        return (4 if suffix in ("ss", "ps") else 8), suffix in ("ps", "pd")
    return 0, False


def instruction_problem(m, args):
    """Reject unknown mnemonics and vector encodings outside the feature model."""
    # A direct target's demangled name can contain braces and register-like names.
    args = operands(",".join(args).split(" <", 1)[0])
    if m in PREFIXES:
        nested = args[0].split(None, 1) if args else []
        return instruction_problem(nested[0], operands((nested[1] if len(nested) > 1 else "") +
                                   ("," + ",".join(args[1:]) if len(args) > 1 else ""))) if nested else "empty prefix"
    text = ",".join(args)
    if (m in SCALAR_INSTRUCTIONS or m in X87_INSTRUCTIONS) and not any(
            token in text for token in ("mm", "{", "}")):
        return ""
    if re.search(r"[{}]|\b(?:k[0-7]|mm\d+|tmm\d+)\b", text):
        return "masked, broadcast, MMX or tile operand"
    width = vector_width(args)
    base = m.removeprefix("v")
    vector_op = base in VECTOR_FLOAT or base in VECTOR_CONVERSIONS or base in VECTOR_MOVES or base in VECTOR_AUX
    scalar_integer = bool(re.fullmatch(r"cvtt?(?:ss|sd)2si", base))
    if width or m.startswith("v") or vector_op:
        if m in ("vzeroupper", "vzeroall") and not args:
            return ""
        if not vector_op or not (width or scalar_integer):
            return "unknown vector instruction"
        if re.fullmatch(r"cvtt?pd2dq", base):
            return "narrowing packed conversion"
        if width > 16 and not m.startswith("v"):
            return "wide register requires a vector encoding"
        element, packed = float_form(m)
        if element and not packed and width != 16 and not (scalar_integer and width == 0):
            return "scalar floating form requires xmm registers"
        widths = {r for a in args for r in re.findall(r"\b([xyz]mm)\d+\b", a)}
        if len(widths) != 1 and not (scalar_integer and not widths):
            return "mixed vector register widths"
        if base in ("movd", "movq") and width != 16:
            return "integer transfer requires xmm registers"
        expected = 2
        if m.startswith("v") and (base in VECTOR_AUX or
                re.fullmatch(r"(?:add|sub|mul|div|min|max|andn?|or|xor|cmp[a-z_]*)(?:ss|sd|ps|pd)", base)):
            expected = 3
        if m.startswith("v") and (base in ("sqrtss", "sqrtsd", "cvtsi2ss", "cvtsi2sd", "cvtss2sd", "cvtsd2ss")):
            expected = 3
        if len(args) != expected and not (m in ("vmovss", "vmovsd") and len(args) == 3):
            return "unsupported vector operand count"
        mem_widths = {"DWORD": 4, "QWORD": 8, "XMMWORD": 16, "YMMWORD": 32, "ZMMWORD": 64}
        for arg in args:
            if "[" not in arg and not re.search(r"(?:ds:|cs:)0x", arg):
                continue
            if re.search(r"\b[xyz]mm\d+\b", arg):
                return "vector-indexed memory"
            size = re.match(r"(\w+) PTR", arg)
            if not size or size[1] not in mem_widths:
                return "unknown vector memory width"
            wanted = element if element and not packed else width
            if base in ("movd", "movq"):
                wanted = 4 if base == "movd" else 8
            if base in ("cvtsi2ss", "cvtsi2sd"):
                wanted = mem_widths[size[1]] if size[1] in ("DWORD", "QWORD") else 0
            if base in ("cvtss2sd", "cvtsd2ss"):
                wanted = 4 if base == "cvtss2sd" else 8
            if mem_widths[size[1]] != wanted:
                return "memory width disagrees with instruction form"
        return ""
    if m in SCALAR_INSTRUCTIONS or m in X87_INSTRUCTIONS:
        return ""
    return "unknown instruction"


def floating_width(m, operand, args):
    if m.startswith(("fi", "fn", "fstcw", "fldcw")):
        return 0
    if m.startswith(("fld", "fst", "fadd", "fsub", "fmul", "fdiv", "fcom", "fucom")):
        return 8 if "QWORD PTR" in operand else 4 if "DWORD PTR" in operand else 0
    if re.fullmatch(r"v?cvtt?(?:ss|sd|ps|pd)2(?:si|dq|pi|ss|sd)", m):
        element, packed = float_form(m)
        return vector_width(args) if packed else element
    if re.search(r"(?:ss|ps)$", m):
        return vector_width(args) if m.endswith("ps") else 4
    if re.search(r"(?:sd|pd)$", m):
        return vector_width(args) if m.endswith("pd") else 8
    if m.removeprefix("v") in ("movaps", "movups", "movapd", "movupd", "movdqa", "movdqu"):
        return vector_width(args)
    return 0


def extract(symbol, instructions, image, by_address):
    shape = Shape()
    regs = {"rsp": ("stack", 0)}
    stack = {}
    ptr = image.bits // 8
    # A demangled scope is insufficient to prove a nonstatic method. Report this
    # explicitly as candidate provenance, never as a recovered layout.
    shape.this_candidate = "::" in symbol.name and "(" in symbol.name and not symbol.name.startswith("std::")
    if shape.this_candidate and image.bits == 64:
        regs["rdi"] = ("this", 0)
    read, written = set(), set()
    targets = set()
    for address, m, text in instructions:
        if m.startswith("j") or m.startswith("loop"):
            target = re.match(r"([0-9a-f]+)\b", text)
            if target:
                targets.add(int(target[1], 16))
    incoming = {}
    fallthrough = True
    function_refs = {}
    guard_targets = []
    literal_registers, literal_stores, literal_immediates = {}, {}, set()
    def flush_literals():
        for chunks in literal_stores.values():
            if 0 not in chunks:
                continue
            end = 0
            while end in chunks and chunks[end] != 0:
                end += 1
            if end >= 3 and (chunks.get(end) == 0 or end in shape.integers):
                shape.strings.append(bytes(chunks[i] for i in range(end)).decode("ascii"))
        literal_stores.clear()
    for address, m, text in instructions:
        # Intersect proven register/stack facts at forward joins; do not propagate
        # linear fallthrough facts from an unconditional jump or return.
        if address in incoming:
            states = incoming[address] + ([(regs, stack)] if fallthrough else [])
            regs = {k: v for k, v in states[0][0].items() if all(s[0].get(k) == v for s in states[1:])}
            stack = {k: v for k, v in states[0][1].items() if all(s[1].get(k) == v for s in states[1:])}
            fallthrough = True
        shape.instructions += 1
        op_text, _, comment = text.partition("#")
        args = operands(op_text.strip())
        problem = instruction_problem(m, args)
        if problem:
            shape.unsupported.append(f"{hex(address)}: {m} {op_text.strip()}: {problem}")
        if m.startswith("j"):
            target = re.match(r"([0-9a-f]+)\s+<(.*)>", op_text.strip())
            if target:
                name = normalize(re.sub(r"\+0x[0-9a-f]+$", "", target[2]))
                root = re.sub(r" \[clone \.(?:part\.\d+|cold(?:\.\d+)?)\]$", "", name)
                if root == symbol.name and root != name and name not in shape.outline_targets:
                    shape.outline_targets.append(name)
        # GCC's speculative devirtualization compares a loaded slot with a
        # concrete function address before retaining an indirect fallback.
        if len(args) == 2:
            ref = number(args[1])
            if m == "lea" and "rip" in args[1]:
                ref = memory(args[1], regs, comment)[1]
            if ref in by_address:
                function_refs[reg(args[0])] = by_address[ref][0].name
            if m == "cmp":
                name = by_address[ref][0].name if ref in by_address else function_refs.get(reg(args[1]))
                if name:
                    kind, slot = regs.get(reg(args[0]), (None, 0))
                    if kind == "vslot" and slot % ptr == 0:
                        guard_targets.append([f"virtual, slot {slot // ptr}", name])
            elif REGISTER.fullmatch(args[0]) and m not in ("mov", "movabs", "lea"):
                function_refs.pop(reg(args[0]), None)
        op = arithmetic(m, args)
        if op:
            element, packed = float_form(m)
            lanes = vector_width(args) // element if packed else 1
            shape.arithmetic[op] += lanes
        if m in ("fld1", "fldz", "fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2"):
            # x87 built-ins are recorded at double precision; float/double bit
            # patterns stay distinct in the raw evidence and comparison.
            values = {"fld1": 1.0, "fldz": 0.0, "fldpi": 3.141592653589793,
                      "fldl2e": 1.4426950408889634, "fldl2t": 3.321928094887362,
                      "fldlg2": 0.3010299956639812, "fldln2": 0.6931471805599453}
            shape.floats.append("f64:" + struct.pack("<d", values[m])[::-1].hex())
        if m in ("movd", "movq") and len(args) == 2 and args[0].startswith("xmm"):
            kind, value = regs.get(reg(args[1]), (None, 0))
            if kind == "address" and image.section(value) is None:
                width = 4 if m == "movd" else 8
                shape.floats.append(f"f{width * 8}:" + (value % (1 << (width * 8))).to_bytes(width, "big").hex())
        mems = [memory(a, regs, comment) for a in args]
        if len(args) == 2 and m.startswith(("mov", "vmov")):
            dest, src = args
            if REGISTER.fullmatch(dest):
                copied = literal_registers.get(reg(src))
                literal_registers.pop(reg(dest), None)
                value = number(src)
                if value is not None and m in ("mov", "movabs"):
                    raw = (value % (1 << 64)).to_bytes(8, "little").rstrip(b"\0")
                    if raw and all(32 <= c < 127 for c in raw):
                        literal_registers[reg(dest)] = raw
                elif copied:
                    literal_registers[reg(dest)] = copied
                if mems[1][0] == "address" and m.removeprefix("v") in ("movdqa", "movdqu", "movaps", "movups"):
                    raw = image.read(mems[1][1], vector_width(args), readonly=True)
                    if raw and all(32 <= c < 127 for c in raw):
                        literal_registers[reg(dest)] = raw
            store = re.search(r"\[([a-z][a-z0-9]*)(\+0x[0-9a-f]+)?\]", dest)
            raw = literal_registers.get(reg(src))
            value = number(src)
            if store and value is not None:
                width = 1 if dest.startswith("BYTE PTR") else 2 if dest.startswith("WORD PTR") else 4 if dest.startswith("DWORD PTR") else 8
                raw = (value % (1 << (width * 8))).to_bytes(width, "little")
                if not all(32 <= c < 127 or c == 0 for c in raw):
                    raw = None
            if store and raw:
                if len(raw.rstrip(b"\0")) >= 3:
                    literal_immediates.add(int.from_bytes(raw, "little"))
                key = reg(store[1])
                offset = number(store[2]) or 0
                chunks = literal_stores.setdefault(key, {})
                chunks.update({offset + i: c for i, c in enumerate(raw)})
        for index, (arg, (kind, offset)) in enumerate(zip(args, mems)):
            is_mem = "[" in arg or bool(re.search(r"(?:ds:|cs:)0x", arg))
            if not is_mem:
                continue
            writes = index == 0 and (m.startswith(("mov", "vmov", "fst", "fist", "set")) or
                                    m in ("add", "sub", "and", "or", "xor", "inc", "dec", "xchg", "not", "neg"))
            reads = not (writes and m.startswith(("mov", "vmov", "fst", "fist", "set"))) and m != "lea"
            if kind == "this":
                if reads:
                    read.add(offset)
                if writes:
                    written.add(offset)
            if kind == "address" and reads:
                width = floating_width(m, arg, args)
                if width:
                    raw = image.read(offset, width, readonly=True)
                    copy_literal = m.removeprefix("v") in ("movdqa", "movdqu", "movaps", "movups") and raw and all(32 <= c < 127 for c in raw)
                    if raw and not copy_literal:
                        element, _ = float_form(m)
                        lane = element or (4 if width == 4 else 8)
                        for i in range(0, width, lane):
                            shape.floats.append(f"f{lane * 8}:" + raw[i:i + lane][::-1].hex())
            if kind == "address" and m == "lea":
                literal = image.string(offset)
                if literal is not None:
                    shape.strings.append(literal)
        for i, arg in enumerate(args):
            value = number(arg)
            if value is None:
                continue
            literal = image.string(value)
            if literal is not None and m in ("mov", "movabs", "push"):
                shape.strings.append(literal)
                continue
            # Immediates used as addresses, stack adjustments, bit masks and
            # small bounds are omitted. Displacements never enter this path.
            if image.section(value) or abs(value) <= 16 or m in ("and", "or", "xor", "test", "shl", "shr", "sar", "sal"):
                continue
            if args and reg(args[0]) in ("rsp", "rbp") and m in ("add", "sub", "lea", "enter"):
                continue
            if m in ("mov", "movabs", "push", "cmp", "add", "sub", "imul", "idiv", "div"):
                shape.integers.append(value)
                # Untyped immediate stores can be float bits. Keep an explicit
                # candidate, not a claim that all DWORD stores are floating point.
                if i == 1 and ("DWORD PTR" in args[0] or "QWORD PTR" in args[0]):
                    width = 8 if "QWORD PTR" in args[0] else 4
                    raw = (value % (1 << (width * 8))).to_bytes(width, "little")
                    fp = struct.unpack("<d" if width == 8 else "<f", raw)[0]
                    if 1e-20 <= abs(fp) <= 1e20:
                        shape.floats.append(f"candidate_f{width * 8}:" + raw[::-1].hex())
        is_call = m.startswith("call")
        is_jump = m == "jmp"
        if is_call or is_jump or m.startswith("ret"):
            flush_literals()
            literal_registers.clear()
        if is_call or is_jump:
            direct = re.match(r"([0-9a-f]+)\s+<(.*)>", op_text.strip())
            callee = None
            if direct:
                target, name = int(direct[1], 16), direct[2]
                if is_call or not (symbol.address <= target < symbol.address + symbol.size):
                    candidates = by_address.get(target)
                    callee = candidates[0].name if candidates else normalize(name)
                    # Branches into another function's interior are not calls.
                    if re.search(r"\+0x[0-9a-f]+$", callee):
                        callee = "interior:" + re.sub(r"\+0x[0-9a-f]+$", "", callee)
            elif args:
                kind, offset = mems[0]
                if "[" not in args[0]:
                    kind, offset = regs.get(reg(args[0]), (None, 0))
                    if kind == "vslot":
                        callee = f"virtual, slot {offset // ptr}" if offset % ptr == 0 else f"indirect, offset {offset}"
                    elif kind == "address" and offset in by_address:
                        callee = by_address[offset][0].name
                elif kind == "vtable":
                    callee = f"virtual, slot {offset // ptr}" if offset % ptr == 0 else f"indirect, offset {offset}"
                if callee is None:
                    callee = "indirect, unresolved"
                    shape.unknown_indirect += 1
            if callee:
                shape.calls.append(callee)
                shape.evidence.append([hex(address), "call", callee])
                if callee.startswith("virtual, slot "):
                    for guard in guard_targets[:]:
                        if guard[0] == callee:
                            shape.guards.append(guard)
                            guard_targets.remove(guard)
            if is_call:
                for r in (("rax", "rcx", "rdx") if image.bits == 32 else
                          ("rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11")):
                    regs.pop(r, None)
        branch = m.startswith("j") and m != "jmp" or m.startswith("loop")
        target_match = re.match(r"([0-9a-f]+)\b", op_text.strip()) if m.startswith(("j", "loop")) else None
        if branch:
            shape.branches += 1
        if target_match:
            target = int(target_match[1], 16)
            if symbol.address <= target <= address:
                shape.loops += 1
            elif target > address:
                incoming.setdefault(target, []).append((dict(regs), dict(stack)))
        if m == "push":
            kind, offset = regs.get("rsp", ("stack", 0))
            regs["rsp"] = (kind, offset - ptr)
        if m == "pop":
            kind, offset = regs.get("rsp", ("stack", 0))
            regs["rsp"] = (kind, offset + ptr)
        if len(args) == 2 and m in ("mov", "movabs", "lea", "movsxd", "movsx", "movzx"):
            dest, src = args
            value = regs.get(reg(src)) if REGISTER.fullmatch(src) else None
            skind, soff = mems[1]
            if m == "lea":
                value = (skind, soff) if skind else None
            elif "[" in src or re.search(r"(?:ds:|cs:)0x", src):
                if skind == "stack":
                    value = stack.get(soff)
                    if shape.this_candidate and image.bits == 32 and soff == ptr:
                        value = ("this", 0)
                elif skind in ("this", "object") and soff == 0:
                    value = ("vtable", 0)
                elif skind == "vtable":
                    value = ("vslot", soff)
                else:
                    # Any loaded object pointer can be the receiver of a virtual
                    # call, but never inherits this-relative field provenance.
                    value = ("object", 0)
            elif number(src) is not None:
                value = ("address", number(src))
            if REGISTER.fullmatch(dest):
                if value is None:
                    regs.pop(reg(dest), None)
                else:
                    regs[reg(dest)] = value
            elif mems[0][0] == "stack":
                if value is None:
                    stack.pop(mems[0][1], None)
                else:
                    stack[mems[0][1]] = value
        elif args and REGISTER.fullmatch(args[0]) and m not in ("cmp", "test", "push", "call", "jmp", "nop"):
            dest = reg(args[0])
            if m in ("add", "sub") and len(args) == 2 and number(args[1]) is not None and dest in regs:
                kind, offset = regs[dest]
                regs[dest] = (kind, offset + number(args[1]) * (1 if m == "add" else -1))
            else:
                regs.pop(dest, None)
        if m in ("jmp", "ret", "retq", "ud2"):
            regs, stack = {}, {}
            fallthrough = False
    shape.fields_read, shape.fields_written = sorted(read), sorted(written)
    shape.integers = [v for v in shape.integers if v not in literal_immediates]
    flush_literals()
    # An adjustor thunk / entry trampoline has no conditional path or call:
    # only receiver adjustment, moves, padding and one terminal direct jump.
    meaningful = [i for i in instructions if i[1] not in ("nop", "nopl", "nopw", "endbr64", "endbr32")
                  and not (i[1] in ("data16", "cs") and "nop" in i[2])
                  and not (i[1] == "xchg" and i[2] in ("ax,ax", "eax,eax"))]
    jumps = [i for i in meaningful if i[1] == "jmp"]
    balanced = sum(i[1] == "push" for i in meaningful) == sum(i[1] in ("pop", "leave") for i in meaningful)
    if len(jumps) == 1 and meaningful[-1] == jumps[0] and len(shape.calls) == 1 and balanced and all(
            i[1] in ("add", "sub", "lea", "mov", "jmp", "push", "pop", "leave") and
            (i[1] == "jmp" or "[" not in i[2].split(",")[0] or
             bool(re.search(r"\[(?:esp|ebp|rsp|rbp)(?:[+-]|\])", i[2].split(",")[0])))
            for i in meaningful):
        shape.entry_target = shape.calls[0]
    # A narrow literal-result hypothesis. No user call, loop or numeric
    # operation is allowed; allocation/length branches belong to the string ABI.
    shape.string_wrapper = bool(shape.strings) and not shape.loops and not any(
        shape.arithmetic[k] for k in OPS if k != "compare") and all(string_call(c) for c in shape.calls)
    return shape


def string_call(name):
    return (name.startswith(("std::string::", "std::basic_string<", "std::__throw_", "operator new(",
                             "operator delete(", "_Unwind_", "__cxa_")) or
            name in ("memcpy", "memmove", "strlen", "__stack_chk_fail"))


def extract_image(path, cache=None):
    digest = hashlib.sha256(Path(path).read_bytes()).hexdigest()
    extraction_code = "\n".join(inspect.getsource(item) for item in (
        command, normalize, reg, number, operands, Symbol, Section, ELF, symbols,
        Shape, arithmetic, memory, vector_width, float_form, instruction_problem,
        floating_width, extract, string_call))
    extraction_code += repr((VERSION, OPS, HEADER.pattern, INSTRUCTION.pattern, REGISTER.pattern))
    extraction_code += repr(tuple(tuple(sorted(s)) for s in (
        SCALAR_INSTRUCTIONS, X87_INSTRUCTIONS, VECTOR_MOVES, VECTOR_AUX,
        VECTOR_FLOAT, VECTOR_CONVERSIONS, PREFIXES)))
    extractor = hashlib.sha256(extraction_code.encode()).hexdigest()
    cache_path = Path(cache) / f"v{VERSION}-{extractor[:16]}-{digest}.json" if cache else None
    if cache_path and cache_path.exists():
        data = json.loads(cache_path.read_text())
        return data
    image, syms = symbols(path)
    by_address = collections.defaultdict(list)
    for s in syms:
        by_address[s.address].append(s)
    ordered = sorted(by_address)
    shapes = {}
    current, lines = None, []

    def flush():
        if current is None:
            return
        group = by_address[current]
        for s in group:
            subset = [i for i in lines if i[0] < s.address + s.size]
            shapes[f"{s.address:x}:{s.raw}"] = dataclasses.asdict(extract(s, subset, image, by_address))

    proc = subprocess.Popen(["objdump", "-d", "-w", "-C", "-Mintel", "--no-show-raw-insn", str(path)],
                            stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace",
                            env={**os.environ, "LC_ALL": "C"})
    for line in proc.stdout:
        match = INSTRUCTION.match(line)
        if not match:
            continue
        address = int(match[1], 16)
        i = bisect.bisect_right(ordered, address) - 1
        owner = ordered[i] if i >= 0 else None
        if owner != current:
            flush()
            current, lines = owner, []
        if owner is not None:
            lines.append((address, match[2], match[3] or ""))
    flush()
    if proc.wait():
        raise RuntimeError("objdump failed")
    data = {"sha256": digest, "bits": image.bits, "symbols": [dataclasses.asdict(s) for s in syms], "shapes": shapes}
    if cache_path:
        cache_path.parent.mkdir(parents=True, exist_ok=True)
        cache_path.write_text(json.dumps(data, separators=(",", ":")) + "\n")
    return data


def shape_for(image, symbol):
    s = Shape(**image["shapes"][f'{symbol["address"]:x}:{symbol["raw"]}'])
    s.strings = [public_literal(value) for value in s.strings]
    return s


def public_literal(value):
    """Keep source paths relative and redact other absolute machine paths."""
    if re.search(r"/(?:home|Users|root|tmp|mnt)/|[A-Za-z]:[\\/]", value):
        path = value.replace("\\", "/")
        if "/Code/" in path and not any(c in path for c in "\n\t"):
            return posixpath.normpath("Code/" + path.split("/Code/", 1)[1])
        return "<absolute-path:" + hashlib.sha256(value.encode()).hexdigest()[:16] + ">"
    return value


def components(s):
    calls = [c for c in s.calls if not c.startswith(("std::string::", "std::basic_string<"))]
    return {"call_multiset": collections.Counter(calls), "call_order": calls,
            "floats": collections.Counter(s.floats), "integers": collections.Counter(s.integers),
            "strings": collections.Counter(set(s.strings)), "arithmetic": s.arithmetic,
            "branches": s.branches, "loops": s.loops,
            "fields_read": len(s.fields_read), "fields_written": len(s.fields_written)}


def distance(a, b):
    if isinstance(a, (dict, collections.Counter)):
        keys = a.keys() | b.keys()
        return sum(abs(a.get(k, 0) - b.get(k, 0)) for k in keys) / max(1, sum(max(a.get(k, 0), b.get(k, 0)) for k in keys))
    if isinstance(a, list):
        return 1 - difflib.SequenceMatcher(None, a, b, autojunk=False).ratio()
    return abs(a - b) / max(1, a, b)


def fold(s, other, definitions):
    """Inline one level of locally defined callees absent from the other call list."""
    result = dataclasses.replace(s, calls=[], floats=list(s.floats), integers=list(s.integers),
                                 strings=list(s.strings), arithmetic=dict(s.arithmetic),
                                 fields_read=list(s.fields_read), fields_written=list(s.fields_written))
    folded = []
    for callee in s.calls:
        body = definitions.get(callee)
        if callee not in other.calls and body and not body.unsupported and 0 < body.instructions <= 256 and callee not in body.calls:
            folded.append(callee)
            result.calls.extend(body.calls)
            result.floats.extend(body.floats)
            result.integers.extend(body.integers)
            result.strings.extend(body.strings)
            for op in OPS:
                result.arithmetic[op] += body.arithmetic[op]
            result.branches += body.branches
            result.loops += body.loops
            result.unknown_indirect += body.unknown_indirect
            # Callee fields have a different receiver; do not merge offsets.
        else:
            result.calls.append(callee)
    return result, folded


def combine(s, body, same_receiver=False):
    """Add an outlined/inlined body without claiming its receiver identity."""
    result = dataclasses.replace(s, calls=s.calls + body.calls,
        floats=s.floats + body.floats, integers=s.integers + body.integers,
        strings=s.strings + body.strings,
        arithmetic={k: s.arithmetic[k] + body.arithmetic[k] for k in OPS},
        branches=s.branches + body.branches, loops=s.loops + body.loops,
        instructions=s.instructions + body.instructions,
        unknown_indirect=s.unknown_indirect + body.unknown_indirect,
        guards=s.guards + body.guards, unsupported=s.unsupported + body.unsupported)
    if same_receiver:
        result.fields_read = sorted(set(s.fields_read + body.fields_read))
        result.fields_written = sorted(set(s.fields_written + body.fields_written))
    return result


def speculative(s, other, definitions):
    """Expand the fallback slot at a concrete-target guard on the other side."""
    result = s
    names = []
    # Only one occurrence of a given slot can be attributed without CFG/type
    # evidence. Ambiguous repeated sites retain their raw comparison.
    for slot, name in other.guards:
        body = definitions.get(name)
        if (sum(g[0] == slot for g in other.guards) == 1 and s.calls.count(slot) == 1
                and other.calls.count(slot) == 1
                and body and not body.unsupported and 0 < body.instructions <= 256 and not body.guards
                and slot not in body.calls and name not in body.calls):
            index = result.calls.index(slot)
            calls = result.calls[:index] + body.calls + result.calls[index + 1:]
            result = combine(result, dataclasses.replace(body, calls=[]))
            result.calls = calls
            names.append("guarded:" + name)
    return result, names


def guarded_view(s, names):
    slots = [slot for slot, name in s.guards if "guarded:" + name in names]
    calls = list(s.calls)
    for slot in slots:
        calls.remove(slot)
    return dataclasses.replace(s, calls=calls, branches=max(0, s.branches - len(slots)))


def literal_view(s):
    return Shape(strings=list(set(s.strings)), instructions=s.instructions)


def compare(a, b, definitions_a=None, definitions_b=None, entry_a=None, entry_b=None):
    if any(s and s.unsupported for s in (a, b, entry_a, entry_b)):
        return "not_compared", 0, dict.fromkeys(COMPONENTS, "not_compared"), [], []
    if entry_a is not None and not entry_a.structural_folds:
        entry_a = None
    if entry_b is not None and not entry_b.structural_folds:
        entry_b = None
    if entry_a is not None or entry_b is not None:
        # Keep a matching pair of forwarding wrappers comparable without
        # importing unrelated compiler noise from their shared callee. Its own
        # inventory row still compares the callee body independently.
        views = [(a, b)]
        if entry_a is not None:
            views.append((entry_a, b))
        if entry_b is not None:
            views.append((a, entry_b))
        if entry_a is not None and entry_b is not None:
            views.append((entry_a, entry_b))
        results = [(compare(x, y, definitions_a, definitions_b), x, y) for x, y in views]
        def cost(item):
            result, x, y = item
            return result[1] * max(1.0, (max(x.instructions, y.instructions) / 80) ** 0.5)
        result, x, y = min(results, key=cost)
        verdict, score, per_component, fa, fb = result
        ca, cb = components(a), components(b)
        per_component = {k: "equal_after_folding" if v == "equal" and ca[k] != cb[k] else v
                         for k, v in per_component.items()}
        return verdict, score, per_component, fa, fb
    pairs = [(a, b, [], [])]
    fa, names_a = fold(a, b, definitions_a or {})
    fb, names_b = fold(b, a, definitions_b or {})
    if names_a:
        pairs.append((fa, b, names_a, []))
    if names_b:
        pairs.append((a, fb, [], names_b))
    if names_a and names_b:
        pairs.append((fa, fb, names_a, names_b))
    sa, na = speculative(a, b, definitions_a or {})
    sb, nb = speculative(b, a, definitions_b or {})
    if na:
        pairs.append((sa, guarded_view(b, na), na, []))
    if nb:
        pairs.append((guarded_view(a, nb), sb, [], nb))
    # String construction is compared by literal set only for two restricted
    # wrappers, with a string ABI call present on at least one side.
    if a.string_wrapper and b.string_wrapper and any("string" in c for c in a.calls + b.calls):
        pairs.append((literal_view(a), literal_view(b), ["literal-result"], ["literal-result"]))
    def metric(pair):
        ca, cb = components(pair[0]), components(pair[1])
        return sum(WEIGHTS[k] * distance(ca[k], cb[k]) for k in COMPONENTS)
    best = min(pairs, key=metric)
    ca, cb = components(best[0]), components(best[1])
    base_a, base_b = components(a), components(b)
    verdicts = {k: ("different" if ca[k] != cb[k] else "equal" if base_a[k] == base_b[k] else "equal_after_folding")
                for k in COMPONENTS}
    complete = a.instructions and b.instructions and not (best[0].unknown_indirect or best[1].unknown_indirect)
    verdict = ("different" if "different" in verdicts.values() else
               "equal_after_folding" if "equal_after_folding" in verdicts.values() or
               a.structural_folds or b.structural_folds or best[2] or best[3] else "equal")
    if not a.instructions or not b.instructions:
        verdict = "unavailable"
    elif not complete and verdict != "different":
        verdict = "incomplete"
    # Bigger bodies offer more opportunities for incidental compiler differences.
    # Reduce their priority, keeping every raw mismatch in the table.
    complexity = max(1.0, (max(a.instructions, b.instructions) / 80) ** 0.5)
    score = metric(best) / complexity
    return verdict, round(score, 4), verdicts, a.structural_folds + best[2], b.structural_folds + best[3]


def definitions(image):
    grouped = collections.defaultdict(list)
    for s in image["symbols"]:
        grouped[s["name"]].append(s)
    result = {}
    for name, rows in grouped.items():
        # Ambiguous overload aliases or clones cannot supply a folding body.
        if len({s["address"] for s in rows}) == 1:
            result[name] = shape_for(image, rows[0])
    def parent(name):
        return re.sub(r" \[clone \.(?:part\.\d+|cold(?:\.\d+)?)\]$", "", name)

    expanded = {}
    def expand(name, seen=()):
        if name in expanded:
            return expanded[name]
        s = result[name]
        if name in seen or len(seen) >= 8:
            return s
        if s.entry_target in result and s.entry_target not in seen + (name,):
            body = expand(s.entry_target, seen + (name,))
            value = dataclasses.replace(body, unsupported=s.unsupported + body.unsupported,
                                        structural_folds=["entry:" + s.entry_target] + body.structural_folds)
        else:
            value = dataclasses.replace(s, calls=[], structural_folds=list(s.structural_folds))
            included = set()
            for callee in s.calls:
                target = callee.removeprefix("interior:")
                if (target in result and parent(target) == parent(name) and target != name
                        and target not in seen and parent(target) != target):
                    body = expand(target, seen + (name,))
                    if target not in included:
                        value = combine(value, body, same_receiver=True)
                        value.structural_folds = value.structural_folds + ["outline:" + target] + body.structural_folds
                        included.add(target)
                else:
                    value.calls.append(callee)
            for target in s.outline_targets:
                if target in result and target not in included and target not in seen + (name,):
                    body = expand(target, seen + (name,))
                    value = combine(value, body, same_receiver=True)
                    value.structural_folds = value.structural_folds + ["outline:" + target] + body.structural_folds
        expanded[name] = value
        return value
    for name in result:
        expand(name)
    return expanded


def match_symbols(original, rebuilt):
    """Prefer exact mangling (including C1/C2/D0/D1/D2) before normalized names."""
    raw = collections.defaultdict(list)
    names = collections.defaultdict(list)
    for s in rebuilt["symbols"]:
        raw[s["raw"]].append(s)
        names[s["name"]].append(s)
    for s in original["symbols"]:
        if re.search(r"(?:^|::)ConsoleClass\d+::", s["name"]):
            yield s, None, "unstable_name"
            continue
        candidates, kind = raw[s["raw"]], "mangled"
        if not candidates:
            candidates, kind = names[s["name"]], "normalized_demangled"
        addresses = {x["address"] for x in candidates}
        if len(addresses) == 1:
            yield s, sorted(candidates, key=lambda x: x["raw"])[0], kind
        elif candidates:
            yield s, None, "ambiguous"
        else:
            yield s, None, "missing"


def generate(original, rebuilt, ledger=None, reviews=None, compact=True):
    ledger_rows = {}
    if ledger:
        with open(ledger, newline="") as f:
            ledger_rows = {int(r["address"], 16): r for r in csv.DictReader(f)}
    review_rows = {}
    if reviews:
        with open(reviews, newline="") as f:
            review_rows = {r["original_address"]: r for r in csv.DictReader(f)}
    da, db = definitions(original), definitions(rebuilt)
    rows = []
    for sa, sb, match in match_symbols(original, rebuilt):
        address = f'0x{sa["address"]:08x}'
        lr, review = ledger_rows.get(sa["address"], {}), review_rows.get(address, {})
        row = {"function": sa["name"], "original_address": address,
               "rebuilt_address": f'0x{sb["address"]:x}' if sb else "",
               "original_symbol": sa["raw"], "rebuilt_symbol": sb["raw"] if sb else "",
               "match": match, "ledger_status": lr.get("status", ""), "source": lr.get("file", ""),
               "original_sha256": original["sha256"], "rebuilt_sha256": rebuilt["sha256"],
               "schema": VERSION, "reason": ""}
        if sb:
            a, b = shape_for(original, sa), shape_for(rebuilt, sb)
            verdict, score, per_component, fold_a, fold_b = compare(a, b, da, db,
                da.get(sa["name"]), db.get(sb["name"]))
            row.update(verdict=verdict, score=score, **per_component)
            if verdict == "not_compared":
                row["reason"] = "; ".join(f"{side}: {reason}" for side, s in (
                    ("original", a), ("rebuilt", b),
                    ("original expansion", da.get(sa["name"])), ("rebuilt expansion", db.get(sb["name"])))
                    if s for reason in s.unsupported)
            for side, shape in (("original", a), ("rebuilt", b)):
                row[f"{side}_shape"] = json.dumps(dataclasses.asdict(shape), sort_keys=True, separators=(",", ":"))
            row["folded_original"] = json.dumps(fold_a, separators=(",", ":"))
            row["folded_rebuilt"] = json.dumps(fold_b, separators=(",", ":"))
        else:
            row.update(verdict=match, score=0, **dict.fromkeys(COMPONENTS, "unavailable"))
            row.update(original_shape="", rebuilt_shape="", folded_original="[]", folded_rebuilt="[]")
        if review and (review.get("original_sha256") != original["sha256"] or
                       review.get("rebuilt_sha256") != rebuilt["sha256"]):
            row.update(hand_verdict="stale_observation",
                       hand_evidence="Observation belongs to a different or unspecified binary snapshot; compare again.")
        else:
            row.update(hand_verdict=review.get("hand_verdict", ""), hand_evidence=review.get("hand_evidence", ""))
        rows.append(row)
    rows.sort(key=lambda r: (-float(r["score"]), r["function"], r["original_symbol"], r["original_address"]))
    for i, row in enumerate(rows, 1):
        row["rank"] = i
    if compact:
        return compact_table(rows, original["sha256"], rebuilt["sha256"], set(review_rows)), rows
    return full_table(rows), rows


def full_table(rows):
    fields = ["rank", "function", "original_address", "rebuilt_address", "original_symbol", "rebuilt_symbol",
              "match", "ledger_status", "source", "verdict", "score", *COMPONENTS, "folded_original", "folded_rebuilt",
              "original_shape", "rebuilt_shape", "hand_verdict", "hand_evidence", "reason", "schema", "original_sha256", "rebuilt_sha256"]
    buffer = io.StringIO(newline="")
    writer = csv.DictWriter(buffer, fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return buffer.getvalue()


COMPONENT_CODES = {"equal": "E", "equal_after_folding": "F", "different": "D",
                   "unavailable": "U", "not_compared": "N"}


def compact_table(rows, original_hash, rebuilt_hash, observed):
    """Serialize stable address-ordered verdicts with selected full evidence."""
    buffer = io.StringIO(newline="")
    metadata = {"version": VERSION, "original_sha256": original_hash,
                "rebuilt_sha256": rebuilt_hash, "detail_limit": DETAIL_LIMIT,
                "component_codes": COMPONENT_CODES}
    buffer.write("# " + json.dumps(metadata, sort_keys=True, separators=(",", ":")) + "\n")
    fields = ["original_address", "rebuilt_address", "function", "verdict", "score",
              *COMPONENTS, "reason", "evidence"]
    writer = csv.DictWriter(buffer, fields, lineterminator="\n")
    writer.writeheader()
    for row in sorted(rows, key=lambda r: (int(r["original_address"], 16), r["original_symbol"])):
        selected = {k: row[k] for k in fields if k in row}
        selected.update({k: COMPONENT_CODES[row[k]] for k in COMPONENTS})
        selected["evidence"] = ""
        if row["rank"] <= DETAIL_LIMIT or row["original_address"] in observed:
            detail = {k: json.loads(row[k]) if row[k] else None for k in (
                "original_shape", "rebuilt_shape", "folded_original", "folded_rebuilt")}
            detail.update({k: row[k] for k in ("hand_verdict", "hand_evidence") if row[k]})
            selected["evidence"] = json.dumps(detail, sort_keys=True, separators=(",", ":"))
        writer.writerow(selected)
    return buffer.getvalue()


def table_rows(path):
    """Read either table format, expanding compact component verdict codes."""
    csv.field_size_limit(32 * 1024 * 1024)
    decode = {v: k for k, v in COMPONENT_CODES.items()}
    with Path(path).open(newline="") as f:
        first = f.readline()
        while first.startswith("#"):
            first = f.readline()
        for row in csv.DictReader(itertools.chain([first], f)):
            for k in COMPONENTS:
                if k in row:
                    row[k] = decode.get(row[k], row[k])
            yield row


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path, default=Path.home() / "bf2-re/retail-linux/ia-32/bf2")
    parser.add_argument("--rebuilt", type=Path, default=Path("out/build/linux-x64/bin_linux/bf2"))
    parser.add_argument("--ledger", type=Path, default=Path("docs/tracks/bf2/ledger.csv"))
    parser.add_argument("--output", type=Path, default=Path("docs/tracks/bf2/function-shapes-summary.csv"),
                        help="compact table destination (also the --check reference)")
    parser.add_argument("--full-output", type=Path, nargs="?", const=Path("out/shape/function-shapes.csv"),
                        help="also write the complete table, by default under out/shape")
    parser.add_argument("--reviews", type=Path, default=Path(__file__).with_name("reviews.csv"))
    parser.add_argument("--cache", type=Path, default=Path("out/shape/cache"))
    parser.add_argument("--check", action="store_true", help="regenerate in memory and fail if the table differs")
    args = parser.parse_args(argv)
    if args.check and args.full_output:
        parser.error("--full-output cannot be combined with --check")
    if args.full_output and args.full_output.resolve() == args.output.resolve():
        parser.error("compact and complete output paths must differ")
    try:
        original = extract_image(args.original, args.cache)
        print(f'original: {len(original["symbols"])} text symbols', file=sys.stderr)
        rebuilt = extract_image(args.rebuilt, args.cache)
        print(f'rebuilt: {len(rebuilt["symbols"])} text symbols', file=sys.stderr)
        data, rows = generate(original, rebuilt, args.ledger, args.reviews if args.reviews.exists() else None)
        summary = collections.Counter(r["verdict"] for r in rows)
        print(json.dumps(dict(sorted(summary.items())), sort_keys=True))
        if args.check:
            if not args.output.exists() or args.output.read_bytes() != data.encode():
                print(f"stale or missing: {args.output}", file=sys.stderr)
                return 1
        else:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_bytes(data.encode())
            if args.full_output:
                args.full_output.parent.mkdir(parents=True, exist_ok=True)
                args.full_output.write_bytes(full_table(rows).encode())
        return 0
    except (OSError, ValueError, KeyError, IndexError, RuntimeError, csv.Error,
            struct.error, subprocess.CalledProcessError) as e:
        print(f"shape: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
