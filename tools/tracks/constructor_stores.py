#!/usr/bin/env python3
"""Conservative x86 ELF constructor store inventory, without executing the image.

[CHOSEN, not recovered] analysis tooling. Values are bit patterns, not guessed
C++ types. Unknown register provenance is never treated as `this`. Calls remain
boundaries; only a single level of branch-free, call-free member constructors is
expanded. Indexed stores and cyclic instructions are reported, never unrolled.
"""

import argparse
import collections
import dataclasses
import json
from pathlib import Path
import re
import struct
import subprocess

from constructor_ranges import bounded_events


@dataclasses.dataclass(frozen=True)
class Value:
    kind: str
    number: int


@dataclasses.dataclass(frozen=True)
class Instruction:
    address: int
    mnemonic: str
    operands: tuple
    text: str

    @property
    def target(self):
        m = re.match(r"(?:0x)?([0-9a-f]+)(?:\s|$)", self.text)
        return int(m[1], 16) if m else None


def operands(text):
    return tuple(x.strip() for x in re.split(r",(?![^()]*\))", text))


def normalize_demangled(text):
    """Stable display spelling; symbol identity always uses the mangled name.

    Keep explicit container allocators, as LLVM does, and contract only the
    standard string typedefs with their default traits and allocator.
    """
    text = re.sub(r">\s+(?=>)", ">", text)
    for char, alias in (("char", "string"), ("wchar_t", "wstring")):
        text = text.replace(
            f"std::basic_string<{char}, std::char_traits<{char}>, std::allocator<{char}>>",
            "std::" + alias)
    return text


PREFIXES = {"lock", "rep", "repe", "repz", "repne", "repnz",
            "cs", "ds", "es", "fs", "gs", "ss", "data16", "data32", "addr16", "addr32"}


def normalize_instruction(mnemonic, text):
    """Use LLVM-style AT&T size suffixes, preserving ambiguous instructions."""
    # [CHOSEN, not recovered] listing syntax policy, independent of the host.
    # Symbol annotations are useful on calls, but are not part of a memory operand.
    control = mnemonic.startswith(("call", "j"))
    if not control:
        text = re.sub(r"\s*<[^>]*>", "", text)
    text = re.sub(r"%st([0-7])\b", r"%st(\1)", text)
    ops = operands(text) if text else ()
    ops = tuple(re.sub(r"\s+", "", op) if "<" not in op else op for op in ops)
    # Absolute addresses and branch targets are printed in hexadecimal by objdump;
    # immediates/displacements without a prefix are decimal unless they contain a-f.
    def number(match):
        token = match[0]
        return hex(int(token, 16)) if re.search(r"[a-f]", token) else token
    ops = tuple(re.sub(r"(?<![\w%])(-?[0-9a-f]+)(?![\w])", number, op)
                if "<" not in op else op for op in ops)
    if ops and (control or re.fullmatch(r"[0-9a-f]+", ops[0])):
        ops = (re.sub(r"^(?:0x)?([0-9a-f]+)(?=\s|$)",
                      lambda m: hex(int(m[1], 16)), ops[0]),) + ops[1:]

    if mnemonic in PREFIXES:
        nested = re.match(r"(\w+)\s*(.*)", text)
        if nested:
            inner, inner_ops, inner_text = normalize_instruction(nested[1], nested[2])
            # Keep the prefix visible to the range-store matcher. A lock prefix
            # does not change the exchange instruction's provenance effects.
            if not mnemonic.startswith("rep"):
                return inner, inner_ops, inner_text
            mnemonic = {"repe": "repz", "repne": "repnz"}.get(mnemonic, mnemonic)
            return mnemonic, operands(inner + " " + inner_text), inner + " " + inner_text

    sized = {"mov", "lea", "push", "pop", "add", "sub", "inc", "dec", "xor",
             "and", "or", "adc", "sbb", "neg", "not", "shl", "shr", "sal", "sar",
             "rol", "ror", "rcl", "rcr", "imul", "mul", "idiv", "div", "cmp", "test",
             "xchg", "xadd", "cmpxchg", "stos", "movs", "nop"}
    if mnemonic in sized:
        registers = [op for op in ops if re.fullmatch(r"%\w+", op)]
        suffix = None
        for reg in reversed(registers):
            if reg in REGISTERS:
                suffix = "l"
            elif reg in ALIASES or reg in ("%si", "%di", "%sp", "%bp"):
                suffix = "b" if reg[-1] in "lh" else "w"
            if suffix:
                break
        # Immediate pushes and operand-free string ops use the ELF32 default.
        if suffix is None and mnemonic in ("push", "pop", "stos", "movs", "nop"):
            suffix = "l"
        if suffix:
            mnemonic += suffix
    mnemonic = {"call": "calll", "ret": "retl", "jmpl": "jmp", "leavel": "leave",
                "fildq": "fildll", "fistpq": "fistpll"}.get(mnemonic, mnemonic)
    return mnemonic, ops, ", ".join(ops)


def inert_instruction(raw, mnemonic, ops):
    """Recognize i386 instructions that preserve register and memory provenance.

    Bytes take precedence over display syntax. With no byte column, accept only
    explicit NOPs, self-register moves/exchanges and identity effective addresses.
    Flags are not tracked by this inventory.
    """
    if raw is None:
        if (mnemonic in PREFIXES and not ops) or re.fullmatch(r"nop[wl]?", mnemonic):
            return True
        if len(ops) != 2:
            return False
        if re.fullmatch(r"(?:mov|xchg)[bwl]?", mnemonic):
            return ops[0] == ops[1] and ops[0] in (*REGISTERS, *ALIASES, "%si", "%di", "%sp", "%bp")
        if mnemonic in ("lea", "leal"):
            pm = memory(ops[0])
            return bool(pm and pm[0] == 0 and pm[1] == ops[1] and pm[2] is None)
        return False

    # Segment and operand/address-size prefixes alone have no provenance effect.
    pos = 0
    while pos < len(raw) and raw[pos] in (0x26, 0x2e, 0x36, 0x3e, 0x64, 0x65, 0x66, 0x67, 0xf2, 0xf3):
        pos += 1
    prefix = raw[:pos]
    code = raw[pos:]
    if not code or code == b"\x90":
        return True
    if len(code) == 2 and code[0] in (0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b):
        modrm = code[1]
        return modrm >> 6 == 3 and (modrm >> 3) & 7 == modrm & 7

    nop = code[:2] == b"\x0f\x1f"
    if not nop and code[0] != 0x8d:
        return False
    start = 2 if nop else 1
    if len(code) <= start:
        return False
    modrm = code[start]
    mod, reg, base = modrm >> 6, (modrm >> 3) & 7, modrm & 7
    if nop and reg != 0:
        return False  # only 0f 1f /0 is a NOP
    if mod == 3:
        return nop and len(code) == start + 1
    pos = start + 1
    if 0x67 in prefix:
        # 16-bit addressing is valid for NOP, but is not a 32-bit identity LEA.
        displacement = (2 if base == 6 else 0) if mod == 0 else (1 if mod == 1 else 2)
        return nop and len(code) == pos + displacement
    indexed = False
    if base == 4:
        if len(code) <= pos:
            return False
        sib = code[pos]
        pos += 1
        indexed, base = (sib >> 3) & 7 != 4, sib & 7
    absolute = mod == 0 and base == 5
    displacement = (4 if absolute else 0) if mod == 0 else (1 if mod == 1 else 4)
    if len(code) != pos + displacement:
        return False
    return nop or (not absolute and not indexed and base == reg and not any(code[pos:]))


def parse_listing(text):
    """Join standalone prefixes so the instruction starts at its first byte."""
    result = []
    prefixes = []
    prefix_bytes = b""
    prefix_address = None
    for line in text.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+((?:[0-9a-f]{2}\s+)*)([a-z][a-z0-9]*)\s*(.*?)\s*(?:#.*)?$", line)
        if m and not (re.fullmatch(r"[0-9a-f]{2}", m[3]) and not m[4]):
            address = int(m[1], 16)
            raw = bytes.fromhex(m[2]) if m[2].strip() else None
            if m[3] in PREFIXES and not m[4]:
                if not prefixes:
                    prefix_address = address
                prefixes.append(m[3])
                prefix_bytes = prefix_bytes + raw if prefix_bytes is not None and raw is not None else None
                continue
            mn, args = m[3], m[4]
            for prefix in reversed(prefixes):
                mn, args = prefix, mn + " " + args
            mn, ops, args = normalize_instruction(mn, args)
            raw = prefix_bytes + raw if prefix_bytes is not None and raw is not None else None
            if inert_instruction(raw, mn, ops):
                mn, ops, args = "nopl", (), ""
            result.append(Instruction(prefix_address if prefixes else address, mn, ops, args))
            prefixes, prefix_address = [], None
            prefix_bytes = b""
        elif line.strip() and not re.match(r"\s*[0-9a-f]+:\s+(?:[0-9a-f]{2}\s*)+$", line):
            prefixes, prefix_address = [], None
            prefix_bytes = b""
    if prefixes:
        result.append(Instruction(prefix_address, "nopl", (), ""))
    return result


class Image:
    """Read ELF32 sections/symbols and obtain instructions from local objdump."""

    def __init__(self, path):
        self.path = str(path)
        self.data = Path(path).read_bytes()
        if self.data[:7] != b"\x7fELF\x01\x01\x01" or struct.unpack_from("<H", self.data, 18)[0] != 3:
            raise ValueError("expected little-endian x86 ELF32")
        shoff = struct.unpack_from("<I", self.data, 32)[0]
        entsize, count, strings = struct.unpack_from("<HHH", self.data, 46)
        headers = [struct.unpack_from("<10I", self.data, shoff + i * entsize) for i in range(count)]
        names = headers[strings][4]
        self.sections = []
        self.symbols = []
        for h in headers:
            name = self.cstring(names + h[0])
            self.sections.append(dict(name=name, type=h[1], flags=h[2], address=h[3], offset=h[4], size=h[5]))
            if h[1] == 2:
                string_offset = headers[h[6]][4]
                for pos in range(h[4], h[4] + h[5], h[9]):
                    n, address, size, info, other, section = struct.unpack_from("<IIIBBH", self.data, pos)
                    if n and section:
                        self.symbols.append(dict(name=self.cstring(string_offset + n), address=address,
                                                 size=size, function=(info & 15) == 2, object=(info & 15) == 1))
        names = [s["name"] for s in self.symbols]
        demangled = subprocess.run(["c++filt", "-n"], input="\n".join(names) + "\n", text=True,
                                   capture_output=True, check=True).stdout.splitlines()
        if len(names) != len(demangled):
            raise ValueError("incomplete c++filt output")
        self.by_address = collections.defaultdict(list)
        for s, dem in zip(self.symbols, demangled):
            s["demangled"] = normalize_demangled(dem)
            self.by_address[s["address"]].append(s)
        self.vtables = [s for s in self.symbols if s["name"].startswith("_ZTV")]
        self.objects = [s for s in self.symbols if s["object"] and s["size"]]
        self.cache = {}
        version = subprocess.run(["objdump", "--version"], text=True,
                                 capture_output=True, check=True).stdout
        self.objdump_options = ["-M", "suffix"] if "GNU objdump" in version else []

    def cstring(self, offset):
        return self.data[offset:self.data.index(b"\0", offset)].decode("latin1")

    def constant(self, address, width):
        for s in self.sections:
            if (s["type"] != 8 and not s["flags"] & 1 and s["flags"] & 2 and
                    s["address"] <= address and address + width <= s["address"] + s["size"]):
                off = s["offset"] + address - s["address"]
                return int.from_bytes(self.data[off:off + width], "little")
        return None

    def name(self, address, mangled=False):
        key = "name" if mangled else "demangled"
        if address and address in self.by_address:
            return self.by_address[address][0][key]
        for s in self.vtables:
            if s["address"] < address < s["address"] + s["size"]:
                return s[key] + "+0x%x" % (address - s["address"])
        for s in self.objects:
            if s["address"] < address < s["address"] + s["size"]:
                return s[key] + "+0x%x" % (address - s["address"])
        return ""

    def instructions(self, address):
        if address not in self.cache:
            sizes = {s["size"] for s in self.by_address.get(address, []) if s["function"] and s["size"]}
            if len(sizes) != 1:
                raise ValueError("no unique function extent at 0x%x" % address)
            end = address + next(iter(sizes))
            text = subprocess.run(["objdump", *self.objdump_options, "-d", "--start-address=0x%x" % address,
                                   "--stop-address=0x%x" % end, self.path], text=True,
                                  capture_output=True, check=True).stdout
            self.cache[address] = parse_listing(text)
        return self.cache[address]


REGISTERS = ("%eax", "%ebx", "%ecx", "%edx", "%esi", "%edi", "%esp", "%ebp")
VECTOR_REGISTERS = tuple(f"%xmm{n}" for n in range(8)) + tuple(f"%mm{n}" for n in range(8))
ALIASES = {"%" + stem + suffix: "%e" + stem + "x" for stem in "abcd" for suffix in ("l", "h", "x")}


def memory(op):
    m = re.fullmatch(r"(-?(?:0x[0-9a-f]+|[0-9]+))?\((%\w+)(?:,(%\w+)(?:,([1248]))?)?\)", op)
    # LLVM prints the SIB no-index encoding as %eiz; it is not an unknown register.
    return (int(m[1] or "0", 0), m[2], None if m[3] == "%eiz" else m[3], int(m[4] or "1")) if m else None


def width(mn):
    if mn.startswith("set"):
        return 1
    if mn.endswith("ll"):
        return 8
    if mn in ("movaps", "movups", "movapd", "movupd", "movdqa", "movdqu"):
        return 16
    if mn in ("movq", "movsd"):
        return 8
    if mn == "movss":
        return 4
    if mn.endswith("b"):
        return 1
    if mn.endswith("w"):
        return 2
    if mn.endswith("s"):
        return 4
    if mn.endswith("t"):
        return 10
    if mn.endswith("l"):
        return 8 if mn.startswith(("fld", "fst")) else 4
    return None


def graph(insns, entry=0):
    index = {i.address: n for n, i in enumerate(insns)}
    edges = []
    for n, i in enumerate(insns):
        nxt = [n + 1] if n + 1 < len(insns) else []
        if i.mnemonic.startswith("ret") or i.mnemonic in ("ud2", "hlt"):
            nxt = []
        elif i.mnemonic.startswith("j"):
            nxt = ([index[i.target]] if i.target in index else []) + ([] if i.mnemonic in ("jmp", "jmpl") else nxt)
        edges.append(nxt)
    reachable, todo = set(), [entry] if insns else []
    while todo:
        n = todo.pop()
        if n not in reachable:
            reachable.add(n)
            todo.extend(edges[n])
    preds = {n: set() for n in reachable}
    for n in reachable:
        for t in edges[n]:
            preds[t].add(n)
    # Bitsets keep the exhaustive consumer scan bounded on large methods too.
    all_nodes = sum(1 << n for n in reachable)
    dom = {n: (1 << entry if n == entry else all_nodes) for n in reachable}
    changed = True
    while changed:
        changed = False
        for n in sorted(reachable - {entry}):
            common = all_nodes
            for predecessor in preds[n]:
                common &= dom[predecessor]
            value = (1 << n) | common
            if value != dom[n]:
                dom[n], changed = value, True
    exits = [n for n in reachable if not edges[n]]
    always_bits = all_nodes if exits else 0
    for n in exits:
        always_bits &= dom[n]
    always = {n for n in reachable if always_bits & (1 << n)}
    # Iterative strongly connected components recognize irreducible loops as
    # well as natural loops, without a traversal from every instruction.
    finished, seen = [], set()
    for start in sorted(reachable):
        if start in seen:
            continue
        todo = [(start, False)]
        while todo:
            n, expanded = todo.pop()
            if expanded:
                finished.append(n)
            elif n not in seen:
                seen.add(n)
                todo.append((n, True))
                todo.extend((t, False) for t in reversed(edges[n]) if t not in seen)
    cyclic, assigned = set(), set()
    for start in reversed(finished):
        if start in assigned:
            continue
        component, todo = set(), [start]
        while todo:
            n = todo.pop()
            if n not in assigned:
                assigned.add(n)
                component.add(n)
                todo.extend(preds[n] - assigned)
        if len(component) > 1 or start in edges[start]:
            cyclic.update(component)
    return edges, always, cyclic


def extract(insns, image=None, factory=False, include_reads=False, argument_word=None, receiver_members=None,
            immutable_receiver=False, audit_provenance=False, call_returns=None, receiver_arguments=None,
            this_word=4, entry_state=None, state_observer=None):
    """Fixed-point register/stack provenance with intersection at every CFG join.

    Optional entry facts and read-only snapshots support consumer/copy audits.
    The observer runs only after convergence, on a copy of each incoming state;
    it cannot affect extraction or turn a discovery alias into a write proof.
    """
    if this_word not in (4, 8):
        raise ValueError("this must occupy the first argument word or follow an attested return buffer")
    if not insns:
        return []
    allocations = [n for n, i in enumerate(insns) if i.mnemonic.startswith("call") and
                   re.search(r"<_Znwj(?:@plt)?>", i.text)] if factory else []
    if factory and len(allocations) != 1:
        raise ValueError("factory needs exactly one symbol-proven scalar operator new call")
    allocation = allocations[0] if factory else None
    # A factory may refuse before allocating. Conditionality of its member
    # stores is measured on paths where the object has actually been created.
    edges, always, cyclic = graph(insns, allocation+1 if factory else 0)
    initial = {"%esp": Value("stack", 0)}
    if not factory:
        initial[("stack", this_word)] = Value("object", 0)
        if argument_word is not None:
            initial[("stack", this_word + 4)] = Value("constant", argument_word)
        for offset, cls in (receiver_arguments or {}).items():
            if offset <= this_word or offset % 4:
                raise ValueError("receiver arguments must be distinct i386 argument words after this")
            if offset == this_word + 4 and argument_word is not None:
                raise ValueError("argument cannot be both a constant and a receiver")
            initial[("stack", offset)] = Value("receiver:" + cls + "@arg%x" % offset, 0)
    initial.update(entry_state or {})
    incoming = {0: initial}
    todo = collections.deque([0])
    instruction_addresses = {i.address for i in insns}

    def step(n, state, report=False):
        state = dict(state)
        i = insns[n]
        mn, ops = i.mnemonic, i.operands
        events = []

        def forget_outgoing():
            for key in list(state):
                if isinstance(key, tuple) and key[0] == "outgoing":
                    state.pop(key, None)

        def retain_receiver(key):
            # Optional discovery aid for C++ member consumers that reload this
            # after passing local output buffers. Never used for default-value
            # equality: strict extraction still invalidates all possibly aliased
            # stack words. Saved copies of this need the same treatment as the
            # formal argument. Explicit writes to those slots remain effective.
            value = state.get(key)
            return (immutable_receiver and isinstance(key, tuple) and key[0] == "stack"
                    and value and value.kind == "object" and value.number == 0)

        def address(op):
            pm = memory(op)
            if pm:
                off, reg, ix, scale = pm
                base = state.get(reg)
                if base and not ix:
                    return Value("absolute" if base.kind == "constant" else base.kind, base.number + off)
            if re.fullmatch(r"0x[0-9a-f]+", op):
                return Value("absolute", int(op, 16))
            return None

        def value(op, w=4):
            if op.startswith("$"):
                try:
                    return Value("constant", int(op[1:], 0))
                except ValueError:
                    return None
            if op in state:
                if op in VECTOR_REGISTERS and state.get("width:" + op) != Value("constant", w):
                    return None  # scalar moves do not establish the upper lanes
                return state[op]
            if op in ALIASES:
                v = state.get(ALIASES[op])
                if v and v.kind == "constant":
                    return Value("constant", (v.number >> (8 if op.endswith("h") else 0)) & ((1 << (8 * w)) - 1))
            a = address(op)
            if audit_provenance and a and a.kind in ("stack", "absolute"):
                events.append(dict(kind="nonmember load", address=i.address, operand=op,
                                   offset=None, width=w))
            if include_reads and a and (a.kind == "object" or a.kind.startswith("receiver:")):
                event = dict(kind="load", address=i.address, offset=a.number,
                                   width=w, value=None, value_kind="member load",
                                   indexed=False, operand=op)
                if a.kind.startswith("receiver:"):
                    event["receiver_class"], event["receiver_root"] = a.kind[len("receiver:"):].rsplit("@", 1)
                events.append(event)
            elif include_reads:
                pm = memory(op)
                base = state.get(pm[1]) if pm else None
                if pm and base and (base.kind in ("object", "object range") or base.kind.startswith("receiver:")):
                    event = dict(kind="load", address=i.address,
                                       offset=base.number + pm[0] if base.kind != "object range" else None,
                                       width=w, value=None, value_kind="indexed member load",
                                       indexed=True, operand=op)
                    if base.kind.startswith("receiver:"):
                        event["receiver_class"], event["receiver_root"] = base.kind[len("receiver:"):].rsplit("@", 1)
                    events.append(event)
            if a and a.kind == "stack":
                return state.get(("stack", a.number)) if w == 4 else None
            if a and a.kind == "object" and w == 4 and a.number in (receiver_members or {}):
                return Value("receiver:" + receiver_members[a.number] + "@%x" % a.number, 0)
            if a and a.kind == "absolute" and image and w:
                v = image.constant(a.number, w)
                if v is not None:
                    return Value("constant", v)
            return None

        def write(dst, v, w):
            if dst in VECTOR_REGISTERS:
                state[dst] = v
                state["width:" + dst] = Value("constant", w) if w else None
                return
            if dst in REGISTERS or dst in ALIASES:
                r = ALIASES.get(dst, dst)
                if r == "%esp":
                    forget_outgoing()
                old = state.get(r)
                for alias, full in ALIASES.items():
                    if full == r:
                        state.pop(alias, None)
                if dst in ALIASES and w != 4:
                    state.pop(r, None)
                    if v and v.kind == "constant" and w:
                        mask = (1 << (8*w))-1
                        state[dst] = Value("constant", v.number & mask)
                        if old and old.kind == "constant":
                            shift = 8 if dst.endswith("h") else 0
                            state[r] = Value("constant", (old.number & ~(mask << shift)) | ((v.number & mask) << shift))
                elif v is None:
                    state.pop(r, None)
                else:
                    state[r] = v
                return
            a = address(dst)
            pm = memory(dst)
            if audit_provenance and a and a.kind in ("stack", "absolute"):
                events.append(dict(kind="nonmember store", address=i.address, operand=dst,
                                   offset=None, width=w, destination=a.kind, destination_offset=a.number))
            # Candidate discovery can lose ESP's frame displacement at a join
            # after a callee-popped aggregate result. A fresh ESP-relative
            # argument store still proves the next call's receiver. Keep this
            # separate from strict constructor-value extraction.
            if immutable_receiver and pm and pm[1] == "%esp" and not pm[2]:
                key = ("outgoing", pm[0])
                state[key] = v if w == 4 else None
            base = state.get(pm[1]) if pm else None
            indexed = bool(pm and pm[2])
            if a and a.kind == "stack":
                key = ("stack", a.number)
                for previous in list(state):
                    if (isinstance(previous, tuple) and previous[0] == "stack" and
                            w and previous[1] < a.number+w and a.number < previous[1]+4):
                        state.pop(previous, None)
                if v is None or w != 4:
                    state.pop(key, None)
                else:
                    state[key] = v
            elif base and base.kind.startswith("receiver:") and a:
                receiver_class, receiver_root = base.kind[len("receiver:"):].rsplit("@", 1)
                events.append(dict(kind="receiver store", address=i.address, offset=a.number, width=w,
                                   value=None, indexed=False, receiver_class=receiver_class,
                                   receiver_root=receiver_root, operand=dst))
            elif base and base.kind in ("object", "object range"):
                # An indexed destination denotes a family, not one field.
                events.append(dict(kind="store", address=i.address,
                                   offset=base.number + pm[0] if base.kind == "object" else None, width=w,
                                   value=v.number & ((1 << (8*w)) - 1) if v and v.kind == "constant" and w else None,
                                   value_kind=v.kind if v else "computed", indexed=indexed or base.kind == "object range", operand=dst))
            elif pm and pm[1] not in ("%esp", "%ebp"):
                forget_outgoing()
                events.append(dict(kind="unattributed store", address=i.address, offset=None, width=w,
                                   value=None, value_kind="unknown destination", indexed=indexed, operand=dst))
                for key in list(state):
                    if isinstance(key, tuple) and key[0] == "stack" and not retain_receiver(key):
                        state.pop(key, None)  # the unknown destination may alias a cached local

        if include_reads:
            # A consumer need not materialize a load in a register: comparisons,
            # x87 arithmetic and memory read/modify/write instructions also read
            # members. LEA and pure destinations do not read their contents.
            read_ops = ops
            if (mn.startswith(("lea", "fst", "fist", "fbst", "fnst", "pop", "nop", "set", "stos"))
                    or (mn.startswith("rep") and re.search(r"\bstos[blw]\b", i.text))):
                read_ops = ()
            elif mn.startswith("mov"):
                read_ops = ops[:1]
            load_width = {"movzbl": 1, "movzwl": 2, "movsbl": 1, "movswl": 2}.get(mn, width(mn) or 4)
            for op in read_ops:
                if memory(op):
                    value(op, load_width)
            copied = re.search(r"\bmovs([blw])\b", mn + " " + i.text)
            if copied and (mn.startswith("rep") or mn.startswith("movs")):
                value("(%esi)", {"b": 1, "w": 2, "l": 4}[copied[1]])

        string_store = re.search(r"\b(stos|movs)([blw])\b", mn + " " + i.text)
        if string_store and (mn.startswith("rep") or mn.startswith("stos")):
            forget_outgoing()
            base = state.get("%edi")
            if base and base.kind == "stack":
                for key in list(state):
                    if isinstance(key, tuple) and key[0] == "stack" and not retain_receiver(key):
                        state.pop(key, None)
            if base and base.kind in ("object", "object range"):
                w = {"b": 1, "w": 2, "l": 4}[string_store[2]]
                v = value("%eax") if string_store[1] == "stos" else None
                events.append(dict(kind="store", address=i.address,
                                   offset=base.number if base.kind == "object" else None, width=w,
                                   value=v.number & ((1 << (8*w))-1) if v and v.kind == "constant" else None,
                                   value_kind="constant" if v and v.kind == "constant" else "computed",
                                   indexed=mn.startswith("rep"), operand=i.text))
            if base and base.kind in ("object", "object range"):
                state["%edi"] = Value("object range", 0)  # count and direction are not evaluated
            else:
                state.pop("%edi", None)
            if mn.startswith("rep"):
                state.pop("%ecx", None)
        elif mn.startswith("call") or (mn in ("jmp", "jmpl") and i.target not in instruction_addresses):
            tail = mn in ("jmp", "jmpl")
            sp = state.get("%esp")
            receiver = state.get(("stack", sp.number + (4 if tail else 0))) if sp and sp.kind == "stack" else None
            if immutable_receiver and receiver is None:
                receiver = state.get(("outgoing", 4 if tail else 0))
            if receiver and receiver.kind.startswith("receiver:"):
                receiver_class, receiver_root = receiver.kind[len("receiver:"):].rsplit("@", 1)
                events.append(dict(kind="receiver call", address=i.address, offset=receiver.number,
                                   target=i.target, receiver_class=receiver_class, receiver_root=receiver_root,
                                   callee=(image.name(i.target) or i.text) if image and i.target is not None else i.text))
            if receiver and receiver.kind in ("object", "object range"):
                argument = (state.get(("stack", sp.number + (8 if tail else 4)))
                            if sp and sp.kind == "stack" else None)
                if immutable_receiver and argument is None:
                    argument = state.get(("outgoing", 8 if tail else 4))
                events.append(dict(kind="tail call" if tail else "call", address=i.address,
                                   offset=receiver.number if receiver.kind == "object" else None, target=i.target,
                                   argument_word=argument.number if argument and argument.kind == "constant" else None,
                                   callee=(image.name(i.target) or i.text) if image and i.target is not None else i.text))
                if image and i.target is not None:
                    events[-1]["callee_mangled"] = image.name(i.target, mangled=True)
            # A call may overwrite outgoing argument words and locals passed
            # by address. Never reuse a cached output-buffer value as a literal.
            escaped_stack = any(isinstance(key, tuple) and v is not None and v.kind == "stack"
                                for key, v in state.items())
            forget_outgoing()
            for key in list(state):
                if isinstance(key, tuple) and key[0] == "stack" and (key[1] != this_word or escaped_stack) and not retain_receiver(key):
                    state.pop(key, None)
            for r in ("%eax", "%ecx", "%edx"):
                write(r, None, 4)
            for r in VECTOR_REGISTERS:
                write(r, None, None)
            for key in list(state):
                if isinstance(key, str) and key.startswith("st"):
                    state.pop(key, None)
            if n == allocation:
                state["%eax"] = Value("object", 0)
            elif i.target in (call_returns or {}):
                state["%eax"] = Value("constant", call_returns[i.target])
        elif mn == "pushl" and ops:
            v, sp = value(ops[0]), state.get("%esp")
            forget_outgoing()
            if sp:
                state["%esp"] = Value("stack", sp.number - 4)
                write("(%esp)", v, 4)
        elif mn == "popl" and ops:
            v, sp = value("(%esp)"), state.get("%esp")
            forget_outgoing()
            write(ops[0], v, 4)
            if sp:
                state["%esp"] = Value("stack", sp.number + 4)
        elif mn in ("leave", "leavel"):
            frame = state.get("%ebp")
            write("%ebp", state.get(("stack", frame.number)) if frame and frame.kind == "stack" else None, 4)
            write("%esp", Value("stack", frame.number + 4) if frame and frame.kind == "stack" else None, 4)
        elif mn.startswith("mov") and len(ops) == 2:
            load_width = {"movzbl": 1, "movzwl": 2, "movsbl": 1, "movswl": 2}.get(mn, width(mn) or 4)
            v = value(ops[0], load_width)
            if v and v.kind == "constant" and mn in ("movsbl", "movswl"):
                bits = 8*load_width
                v = Value("constant", (v.number ^ (1 << (bits-1))) - (1 << (bits-1)))
            write(ops[1], v, width(mn) or 4)
        elif mn == "leal" and len(ops) == 2:
            write(ops[1], address(ops[0]), 4)
        elif mn == "xorl" and len(ops) == 2 and ops[0] == ops[1]:
            write(ops[1], Value("constant", 0), 4)
        elif mn in ("addl", "subl", "incl", "decl") and ops:
            dst = ops[-1]
            old = value(dst)
            delta = value(ops[0]) if len(ops) == 2 else Value("constant", 1)
            v = None
            if old and (old.kind in ("object", "object range", "stack") or old.kind.startswith("receiver:")) and delta and delta.kind == "constant":
                v = Value(old.kind, old.number + delta.number * (-1 if mn in ("subl", "decl") else 1))
            write(dst, v, 4)
        elif mn in ("flds", "fldl", "fldz", "fld1"):
            for depth in range(7, 0, -1):
                for key in ("st", "st_width"):
                    prev = key + (str(depth - 1) if depth > 1 else "0" if key == "st" else "")
                    dst = key + str(depth)
                    if prev in state:
                        state[dst] = state[prev]
                    else:
                        state.pop(dst, None)
            state["st0"] = (Value("constant", 0 if mn == "fldz" else 0x3f800000) if mn in ("fldz", "fld1")
                              else value(ops[0], width(mn)))
            v = state["st0"]
            if v and mn in ("flds", "fldl"):
                fraction = 23 if mn == "flds" else 52
                exponent = 8 if mn == "flds" else 11
                if ((v.number >> fraction) & ((1 << exponent)-1)) == (1 << exponent)-1 and v.number & ((1 << fraction)-1):
                    state["st0"] = None  # NaN quieting/payload conversion is not a literal copy.
            state["st_width"] = Value("constant", 4 if mn in ("flds", "fldz", "fld1") else 8)
        elif mn.startswith(("fsts", "fstps", "fstl", "fstpl", "fstpt")) and ops:
            v = state.get("st0")
            w = width(mn)
            sw = state.get("st_width")
            if v and sw and sw.number != w:
                # Narrowing depends on the active x87 rounding mode and NaN
                # payload rules. It is a computed value, not a literal copy.
                v = None
            write(ops[0], v, w)
            if "p" in mn:
                for depth in range(8):
                    for key in ("st", "st_width"):
                        dst = key + (str(depth) if depth or key == "st" else "")
                        nxt = key + str(depth+1)
                        if nxt in state:
                            state[dst] = state[nxt]
                        else:
                            state.pop(dst, None)
        elif mn.startswith(("xchg", "xadd", "cmpxchg")) and ops:
            for operand in ops:
                write(operand, None, width(mn))
            if mn.startswith("cmpxchg"):
                write("%eax", None, 4)
        elif mn.startswith(("fist", "fbst", "fnst")) and ops:
            # Integer conversion/status writes are visible stores too, but
            # this inventory never evaluates their computed result.
            write(ops[-1], None, width(mn))
            state.pop("st0", None)
        elif mn.startswith("f") and mn not in ("fnstcw", "fldcw", "fnstsw", "fwait"):
            for key in list(state):
                if isinstance(key, str) and key.startswith("st"):
                    state.pop(key, None)
        elif ops and not mn.startswith(("cmp", "test", "j", "ret", "nop")):
            # Other ALU operations have a computed result, including memory RMW.
            if ops[-1] in REGISTERS or ops[-1] in ALIASES or ops[-1] in VECTOR_REGISTERS or memory(ops[-1]):
                write(ops[-1], None, width(mn))
        if audit_provenance and mn.startswith("ret"):
            result = state.get("%eax")
            events.append(dict(kind="return constant", address=i.address, offset=None,
                               value=result.number if result and result.kind == "constant" else None))
        for event in events:
            event.update(conditional=n not in always or bool(string_store and mn.startswith("rep")),
                         loop=n in cyclic or bool(string_store and mn.startswith("rep")))
            event["offset_hex"] = hex(event["offset"]) if event.get("offset") is not None else None
            if event.get("value") is not None and event.get("width"):
                event["bits"] = "0x%0*x" % (2*event["width"], event["value"])
            if event.get("value") is not None and image:
                event["symbol"] = image.name(event["value"])
                event["symbol_mangled"] = image.name(event["value"], mangled=True)
        return state, events

    while todo:
        n = todo.popleft()
        out, _ = step(n, incoming[n])
        for t in edges[n]:
            old = incoming.get(t)
            if old is None:
                new = out
            else:
                new = {}
                for key, v in old.items():
                    other = out.get(key)
                    if other == v:
                        new[key] = v
                    elif (v is not None and other is not None and
                          v.kind in ("object", "object range") and other.kind in ("object", "object range")):
                        new[key] = Value("object range", 0)
            if new != old:
                incoming[t] = new
                todo.append(t)
    result = []
    for n in sorted(incoming):
        if state_observer is not None:
            state_observer(insns[n], dict(incoming[n]))
        emitted = []
        for event in step(n, incoming[n], True)[1]:
            if event not in emitted:
                emitted.append(event)
                result.append(event)
    return result


def constructor(image, address, factory=False):
    result = bounded_events(image, address, extract(image.instructions(address), image, factory=factory))
    expanded = []
    for call in result:
        expanded.append(call)
        if call["kind"] not in ("call", "tail call"):
            continue
        if call["offset"] is None:
            continue
        target = call.get("target")
        names = image.by_address.get(target, [])
        if not any(re.search(r"C[12]E", s["name"]) for s in names):
            continue
        body = image.instructions(target)
        if any(i.mnemonic.startswith(("call", "j")) for i in body):
            continue
        leaves = extract(body, image)
        if any(e["kind"] != "store" or e["value"] is None or e["indexed"] for e in leaves):
            continue
        for leaf in leaves:
            offset = leaf["offset"] + call["offset"]
            expanded.append(dict(leaf, offset=offset, offset_hex=hex(offset), kind="member store",
                                 subobject_offset=call["offset"], callee=call["callee"],
                                 call_address=call["address"], conditional=call["conditional"], loop=call["loop"]))
    return expanded


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--factory", action="store_true", help="trace a single-allocation ELF factory instead of an out-of-line constructor")
    parser.add_argument("address", type=lambda s: int(s, 0))
    args = parser.parse_args()
    print(json.dumps(constructor(Image(args.binary), args.address, factory=args.factory), indent=2))


if __name__ == "__main__":
    main()
