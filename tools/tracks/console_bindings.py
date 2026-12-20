#!/usr/bin/env python3
"""Decode PE console registrations from read-only Ghidra instruction exports.

[CHOSEN, not recovered] analysis tooling. Only public console spellings, addresses
and source locators enter the committed tables. All instruction exports stay in out/.
--game overrides BF2_RETAIL_GAME_DIR, the required original Windows 1.50 folder.
"""
import argparse
import collections
import csv
from dataclasses import dataclass
import io
from pathlib import Path
import re
import struct
import sys

from pe_evidence import PE
import client_ledger as client
import bf2_evidence as be
from input_paths import input_path, require_input

CLIENT, DED = "BF2.exe", "Bf2_w32ded.exe"
SUBDIRS = {CLIENT: "BF2exe", DED: "Bf2_w32ded"}
# Inspected defaults bodies copy arg1, call tolower on its first byte, then store
# static/dynamic/access/category. BF2.exe 004C44A0; Bf2_w32ded.exe 00453260.
DEFAULTS = {CLIENT: (0x4c44a0, 0x9a742c, 0x9a7430),
            DED: (0x453260, 0x84231c, 0x842320)}
# ConsoleObjectBase.h declaration order, also checked against each ELF table.
# GCC has two leading destructors; MSVC has one. No overloads in this interface.
SLOTS = ("~ConsoleClass", "getObject", "getObjectName", "getFunctionName", "getType",
         "getAccess", "getCategory", "getReturnType", "getArgType", "getMinNoArgs",
         "getMaxNoArgs", "isActive", "hasRange", "getRange", "getRangeAsString",
         "getDeltaAsString", "hasReturnValue", "isDynamic", "isSetGet", "hasBundledType",
         "getTypeDescription", "execute", "isObjectActive", "executeObjectMethod",
         "getReturnValueAsString", "setArgFromString", "objectHasRange", "getObjectRange",
         "getObjectDeltaAsString", "getObjectRangeAsString", "checkObjectRange",
         "objectHasBundledType", "getObjectTypeDescription")
FIELDS = ("image,console_name,initializer,constructor,instance,vtable,type,min_args,max_args,"
          "dynamic,members,slots,direct_calls,tail_calls,indirect_calls,fields,linux_class,file,line,macro,source_reason,"
          "source_rule,source_proof").split(",")
PUBLIC_FIELDS = "console_name,image,file,line,macro,tie,target,rule".split(",")
SOURCE_RULES = ("unique", "list", "receiver-cid", "target", "field", "declaration-order", "identical-multiplicity")
REGS = set("EAX EBX ECX EDX ESI EDI EBP ESP".split())
SENTINEL = 1 << 36


def hx(a):
    return f"0x{a:08X}"


def number(op):
    try:
        return int(op, 0)
    except ValueError:
        return None


def memory(op, regs):
    m = re.search(r"\[([^\]]+)\]$", op)
    if not m or "*" in m[1]:
        return None
    parts = m[1].split(" + ")
    vals = [regs.get(p) if p in REGS else number(p) for p in parts]
    return sum(vals) if all(isinstance(v, int) for v in vals) else None


@dataclass(frozen=True)
class Insn:
    address: int
    mnemonic: str
    ops: tuple


def instructions(path):
    funcs = collections.defaultdict(list)
    with open(path, newline="") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            if r["function"]:
                funcs[int(r["function"], 16)].append(Insn(int(r["address"], 16), r["mnemonic"],
                                                        tuple(r["operands"].split(";")) if r["operands"] else ()))
    return funcs


def walk(insns, initial=None, globals_=None, on_call=None):
    """Straight-line constants only; unknown writes/calls/joins discard values.

    This is a metadata-store reader, not an x86 execution engine. Conditional
    control flow invalidates registers; no guessed branch is followed.
    """
    regs = dict(initial or {})
    mem = dict(globals_ or {})
    stores = collections.defaultdict(set)
    stack = []

    def value(op):
        if op in REGS:
            return regs.get(op)
        if op in ("AL", "CL", "DL", "BL"):
            if op in regs:
                return regs[op]
            v = regs.get("E" + op[0] + "X")
            return v & 255 if isinstance(v, int) else None
        a = memory(op, regs)
        if a is not None:
            return mem.get(a, ("global", a)) if a < SENTINEL else mem.get(a)
        return number(op)

    def assign(dst, v):
        if dst in REGS:
            regs[dst] = v
            if dst in ('EAX', 'EBX', 'ECX', 'EDX'):
                regs.pop(dst[1] + 'L', None)
        elif dst in ("AL", "CL", "DL", "BL"):
            full = "E" + dst[0] + "X"
            old = regs.get(full)
            regs[full] = ((old & ~255) | (v & 255)
                          if isinstance(old, int) and isinstance(v, int) else None)
            regs[dst] = v
        else:
            a = memory(dst, regs)
            if a is not None:
                mem[a] = v
                if v is not None:
                    stores[a].add(v)

    for ins in insns:
        op, mn = ins.ops, ins.mnemonic
        if mn == "MOV" and len(op) == 2:
            assign(op[0], value(op[1]))
        elif mn == "LEA" and len(op) == 2:
            assign(op[0], memory(op[1], regs))
        elif mn == "PUSH":
            stack.append(value(op[0]))
        elif mn == "POP":
            assign(op[0], stack.pop() if stack else None)
        elif len(op) == 2 and ((mn == "XOR" and op[0] == op[1]) or (mn == "AND" and number(op[1]) == 0)):
            assign(op[0], 0)
        elif mn in ("INC", "DEC", "ADD", "SUB") and op:
            delta = (1 if mn == "INC" else -1 if mn == "DEC" else value(op[1]))
            if mn == "SUB" and isinstance(delta, int):
                delta = -delta
            if op[0] == "ESP":
                if isinstance(delta, int) and delta > 0:
                    del stack[max(0, len(stack) - delta // 4):]
            else:
                v = value(op[0])
                assign(op[0], v + delta if isinstance(v, int) and isinstance(delta, int) else None)
        elif mn == "CALL":
            result = on_call(ins, regs, stack, mem, stores) if on_call else None
            for r in ("EAX", "ECX", "EDX"):
                regs.pop(r, None)
                regs.pop(r[1] + 'L', None)
            if result is not None:
                regs["EAX"] = result
        elif mn.startswith("J"):
            regs.clear()
            stack.clear()
        elif mn in ("RET", "LEAVE"):
            break
        elif mn not in ("CMP", "TEST", "NOP") and op:
            assign(op[0], None)
    return stores


def crt_initializers(pe, funcs):
    """Read the actual _initterm argument ranges, including its import thunk."""
    iat = {a for a, n in pe.imports.items() if n.endswith("!_initterm")}
    thunks = {f for f, ins in funcs.items() if len(ins) == 1 and ins[0].mnemonic == "JMP"
              and memory(ins[0].ops[0], {}) in iat}
    result = []
    for insns in funcs.values():
        if not any(i.mnemonic == "CALL" and i.ops and
                   (number(i.ops[0]) in thunks or memory(i.ops[0], {}) in iat) for i in insns):
            continue
        def call(i, regs, stack, mem, stores):
            if number(i.ops[0]) in thunks or memory(i.ops[0], {}) in iat:
                if len(stack) < 2 or not all(isinstance(a, int) for a in stack[-2:]):
                    raise ValueError("unresolved _initterm arguments")
                start, end = stack[-1], stack[-2]
                if not start <= end <= start + 100000:
                    raise ValueError("invalid _initterm range")
                result.extend((a, pe.dword(a)) for a in range(start, end, 4) if pe.dword(a))
        walk(insns, on_call=call)
    if not result:
        raise ValueError("no CRT initializer table decoded")
    return list(dict.fromkeys(result))


def pe_slots(pe, va, funcs):
    slots = [pe.dword(va + 4 * n) for n in range(len(SLOTS))]
    if not all(a in funcs for a in slots):
        return None
    # The two distinct name accessors establish the base interface and layout.
    for n, offset in ((2, 8), (3, 12)):
        ins = funcs[slots[n]]
        if [(i.mnemonic, i.ops) for i in ins] != [
                ("MOV", ("EAX", f"dword ptr [ECX + 0x{offset:x}]")), ("RET", ())]:
            return None
    return slots


def seed_entries(pe, funcs):
    """CRT pointers and the two console name accessor bodies establish entries."""
    seeds = {f for _, f in crt_initializers(pe, funcs)}
    for name, va, _, _, size in pe.sections:
        if name != ".rdata":
            continue
        for a in range(va, va + size - 4 * len(SLOTS) + 1, 4):
            x, y = pe.dword(a + 8), pe.dword(a + 12)
            if pe.section(x or 0) != ".text" or pe.section(y or 0) != ".text":
                continue
            xo, yo = pe.off(x), pe.off(y)
            if pe.data[xo:xo + 4] != b"\x8b\x41\x08\xc3" or pe.data[yo:yo + 4] != b"\x8b\x41\x0c\xc3":
                continue
            slots = [pe.dword(a + 4 * n) for n in range(len(SLOTS))]
            if all(pe.section(v or 0) == ".text" for v in slots):
                seeds.update(slots)
    return "".join(hx(a) + "\n" for a in sorted(seeds))


def decode(image, binary, export):
    pe, funcs = PE(binary), instructions(export / "console-instructions.tsv")
    header = struct.unpack_from("<I", pe.data, 0x3c)[0]
    if pe.data[:2] != b"MZ" or struct.unpack_from("<H", pe.data, header + 4)[0] != 0x14c:
        raise ValueError("expected x86 PE32 image")
    metadata, _ = client.read_table(export / "image.tsv", ("image", "language"), "\t")
    if len(metadata) != 1 or metadata[0]["image"] != image or not metadata[0]["language"].startswith("x86:LE:32:"):
        raise ValueError("console export image/architecture mismatch")
    defaults, static, dynamic = DEFAULTS[image]
    if defaults not in funcs:
        raise ValueError("missing inspected defaults constructor")
    # Out-of-line base ctor: arguments 1/2 are stored at this+8/+12.
    # Inspected Bf2_w32ded.exe 00410450; the instruction pattern, not its
    # address, admits the corresponding client body.
    base_ctors = {}
    for f, ins in funcs.items():
        if len(ins) != 10:
            continue
        shape = [(i.mnemonic, i.ops) for i in ins]
        if (shape[:5] == [("PUSH", ("EBP",)), ("MOV", ("EBP", "ESP")),
                          ("MOV", ("EDX", "dword ptr [EBP + 0xc]")),
                          ("MOV", ("EAX", "ECX")), ("MOV", ("ECX", "dword ptr [EBP + 0x8]"))] and
                shape[5][0] == "MOV" and shape[5][1][0] == "dword ptr [EAX]" and
                shape[6:] == [("MOV", ("dword ptr [EAX + 0x8]", "ECX")),
                              ("MOV", ("dword ptr [EAX + 0xc]", "EDX")),
                              ("POP", ("EBP",)), ("RET", ("0x8",))]):
            base_ctors[f] = number(shape[5][1][1])

    def base_call(i, regs, stack, mem, stores):
        if number(i.ops[0]) not in base_ctors:
            return None
        instance = regs.get("ECX")
        if isinstance(instance, int) and len(stack) >= 2:
            for offset, v in ((8, stack[-1]), (12, stack[-2])):
                mem[instance + offset] = v
                if v is not None:
                    stores[instance + offset].add(v)
            del stack[-2:]
        return instance

    templates = {}
    for f, insns in funcs.items():
        if not any(i.mnemonic == "MOV" and len(i.ops) == 2 and
                   number(i.ops[1]) is not None and pe.section(number(i.ops[1])) == ".rdata" and
                   "[" in i.ops[0] for i in insns):
            continue
        stores = walk(insns, {"ECX": SENTINEL}, on_call=base_call)
        vs = stores.get(SENTINEL, set())
        if len(vs) == 1:
            vt = next(iter(vs))
            slots = pe_slots(pe, vt, funcs) if isinstance(vt, int) else None
            if slots and len(stores.get(SENTINEL + 12, ())) == 1:
                templates[f] = (stores, vt, slots)
    result, globals_ = [], {}
    declaration = None
    for position, init in crt_initializers(pe, funcs):
        def call(i, regs, stack, mem, stores):
            nonlocal declaration
            target = number(i.ops[0])
            if target == defaults:
                name = pe.cstr(stack[-1]) if stack and isinstance(stack[-1], int) else None
                if not name or not re.fullmatch(r"[\w.]+", name):
                    raise ValueError("unresolved console object prefix")
                globals_[static] = name
                globals_[dynamic] = name[:1].lower() + name[1:]
                globals_[static + 8] = stack[-2] if len(stack) >= 2 else None
                globals_[static + 12] = stack[-3] if len(stack) >= 3 else None
                declaration = i.address
                del stack[-3:]
            elif target in templates:
                st, vt, slots = templates[target]
                def one(offset):
                    values = st.get(SENTINEL + offset, set())
                    v = next(iter(values)) if len(values) == 1 else None
                    return globals_.get(v[1]) if isinstance(v, tuple) and v[0] == "global" else v
                prefix, member = one(8), one(12)
                member = pe.cstr(member) if isinstance(member, int) else None
                instance = regs.get("ECX")
                if not isinstance(prefix, str) or not member or not re.fullmatch(r"[\w.]+", member) or not isinstance(instance, int):
                    raise ValueError(f"unresolved console metadata {image} {hx(target)}")
                if any(not isinstance(one(offset), int) for offset in (4, 24, 28, 161)):
                    raise ValueError(f"unresolved console shape {image} {hx(target)}")
                result.append(dict(image=image, console_name=prefix + "." + member, initializer=hx(init),
                                   constructor=hx(target), instance=hx(instance), vtable=hx(vt),
                                   type=one(4), min_args=one(24), max_args=one(28), dynamic=one(161),
                                   access=one(16), category=one(20),
                                   member_address=one(12), return_type_address=one(76),
                                   argument_type_addresses=tuple(one(80 + 4*n) for n in range(one(28))),
                                   return_type=pe.cstr(one(76)) if isinstance(one(76), int) else None,
                                   argument_types=tuple(pe.cstr(one(80 + 4*n)) if isinstance(one(80 + 4*n), int) else None
                                                        for n in range(one(28))),
                                   declaration=declaration, position=position,
                                   slots=";".join(map(hx, slots))))
                return instance
        walk(funcs.get(init, []), on_call=call)
    missing = set(templates) - {int(r["constructor"], 16) for r in result}
    if missing:
        raise ValueError("console constructors without decoded CRT registrations: " + ";".join(map(hx, sorted(missing))))
    return result, funcs, len(templates)


def source_sites(root):
    if not (root / "Code/BF2/Core/ConsoleObjectMacro.h").exists():
        return []
    paths = sorted(str(p.relative_to(root)) for p in (root / "Code").rglob("*")
                   if p.suffix in (".h", ".cpp", ".inc", ".hpp", ".inl", ".c") and
                   not {"Tests", "Archive", "Build"} & set(p.relative_to(root).parts))
    common = macro_definitions((root / "Code/BF2/Core/ConsoleObjectMacro.h").read_text())
    common_members = {name: be.macro_members(name, common) for name in common}
    sites = []
    for path in paths:
        raw = (root / path).read_text(errors="replace")
        if "BF2_CONSOLE" not in raw and "BF2_CC_HEAD" not in raw and "ConsoleObjectBaseImpl" not in raw:
            continue
        local = macro_definitions(raw)
        definitions = dict(common, **local)
        import console_sources
        sites.extend(console_sources.sites(raw, path, definitions))
        members = dict(common_members, **{name: be.macro_members(name, definitions) for name in local})
        bindings = {name for name, methods in members.items() if "~ConsoleClass" in methods}
        code, _ = be.srv.bl.blank_code(raw)
        prefix, declared_prefix, access, category = "", "", None, None
        for m in re.finditer(r"\b(SetConsoleClassDefaults\s+\w+|\w+)\s*\(", code):
            name = m[1].split()[0]
            if name not in ("BF2_CONSOLE_OBJECT", "SetConsoleClassDefaults") and name not in bindings:
                continue
            start = code.find("(", m.start())
            end = be.srv.bl.find_matching(code, start, "(", ")")
            if end < 0:
                continue
            args = split_args(raw[start + 1:end])
            if name in ("BF2_CONSOLE_OBJECT", "SetConsoleClassDefaults"):
                name = args[0].strip('"')
                prefix = name[:1].lower() + name[1:]
                declared_prefix = name
                access, category = args[1:3] if len(args) >= 3 else (None, None)
            elif len(args) >= 2:
                sites.append(dict(file=path, line=raw.count("\n", 0, m.start()) + 1,
                                  macro=name, name=args[0].strip('"'), args=args, prefix=prefix,
                                  members=members[name], shape=macro_shape(name, args, definitions),
                                  dynamic=(macro_shape(name, args, definitions, dynamic=True) or (None,))[-1]))
                sites[-1].update(declared_prefix=declared_prefix, access=access, category=category,
                                 definitions=definitions)
    return sites


def macro_definitions(raw):
    """Read each logical directive independently, including adjacent definitions."""
    result = {}
    lines = iter(raw.splitlines(keepends=True))
    for line in lines:
        directive = line
        while directive.rstrip().endswith("\\"):
            extra = next(lines, "")
            if not extra:
                break
            directive += extra
        m = re.match(r"\s*#\s*define\s+(\w+)", directive)
        if m:
            result[m[1]] = directive.strip()
    return result


def split_args(raw):
    """Split macro arguments without treating member arrows as template closers.

    Parentheses/braces/brackets and adjacent C++ template argument lists protect
    their commas. Unsupported expressions fail the later exact arity/shape check.
    """
    code, _ = be.srv.bl.blank_code(raw)
    stack, starts, result = [], 0, []
    for i, char in enumerate(code):
        previous = code[i - 1] if i else ""
        following = code[i + 1] if i + 1 < len(code) else ""
        if char in "([{":
            stack.append(char)
        elif char in ")]}":
            if stack and stack[-1] == {")": "(", "]": "[", "}": "{"}[char]:
                stack.pop()
        elif char == "<" and (previous.isalnum() or previous == "_") and following not in "<=":
            stack.append("<")
        elif char == ">" and previous != "-" and stack and stack[-1] == "<":
            stack.pop()
        elif char == "," and not stack:
            result.append(raw[starts:i].strip())
            starts = i + 1
    result.append(raw[starts:].strip())
    return result


def macro_shape(name, args, definitions, seen=(), dynamic=False):
    """Follow explicit macro expansion to its constructor metadata helper."""
    if name in ("BF2_CC_HEAD", "BF2_CC_HEAD_NAMED"):
        if len(args) != 6:
            return None
        shape = tuple(a.strip() for a in args[1:4])
        return (*shape, {'true': '1', 'false': '0'}.get(args[5].strip())) if dynamic else shape
    if name in seen:
        return None
    definition = definitions.get(name, "")
    m = re.match(r"#define\s+\w+\(([^)]*)\)", definition)
    if not m:
        return None
    params = [p.strip() for p in m[1].split(",")]
    if len(params) != len(args):
        return None
    body = definition[m.end():].replace("\\\n", " ")
    substitutions = dict(zip(params, args))
    body = re.sub(r"\b\w+\b", lambda x: substitutions.get(x[0], x[0]), body)
    for invocation in re.finditer(r"\b(\w+)\s*\(", body):
        if invocation[1] not in definitions and not invocation[1].startswith("BF2_CC_HEAD"):
            continue
        start = body.find("(", invocation.start())
        end = be.srv.bl.find_matching(body, start, "(", ")")
        if end < 0:
            continue
        nested = split_args(body[start + 1:end])
        result = macro_shape(invocation[1], nested, definitions, (*seen, name), dynamic=dynamic)
        if result:
            return result
    return None


def compatible(row, site):
    return bool(site.get("shape") and
                tuple(str(row[k]) for k in ("type", "min_args", "max_args")) == site["shape"])


def source_index(sites):
    result = collections.defaultdict(list)
    for s in sites:
        if s["macro"].startswith("BF2_CONSOLE_") or s.get("shape"):
            result[s["prefix"] + "." + s["name"]].append(s)
    return result


def tie_source(row, index):
    candidates = index.get(row["console_name"], [])
    row.update(file="", line="", macro="", members="", source_reason="no invocation", source_rule="", source_proof="")
    if len(candidates) == 1 and compatible(row, candidates[0]):
        s = candidates[0]
        row.update(file=s["file"], line=s["line"], macro=s["macro"], source_reason="",
                   source_rule="unique",
                   members=";".join(sorted(s["members"] - {"ConsoleClass"})))
    elif candidates:
        row["source_reason"] = "duplicate name" if len(candidates) > 1 else "incompatible macro shape"


def enrich(rows, funcs, sites, linux):
    index = source_index(sites)
    linux_index = collections.defaultdict(list)
    for r in linux:
        linux_index[r["console_name"]].append(r)
    counts = collections.Counter((r["image"], r["console_name"]) for r in rows)
    for r in rows:
        tie_source(r, index)
        lr = linux_index.get(r["console_name"], [])
        r["linux_class"] = (lr[0]["namespace"] + "::ConsoleClass" + lr[0]["class"]
                            if len(lr) == 1 and counts[r["image"], r["console_name"]] == 1 else "")
        slots = [int(a, 16) for a in r["slots"].split(";")]
        insns = funcs[r["image"]].get(slots[SLOTS.index("executeObjectMethod")], [])
        direct, tails, indirect, fields = set(), set(), set(), set()
        addresses = {i.address for i in insns}
        for i in insns:
            if i.mnemonic == "CALL":
                n = number(i.ops[0])
                (direct if n is not None else indirect).add(hx(n) if n is not None else i.ops[0])
            elif i.mnemonic == "JMP":
                n = number(i.ops[0])
                if n is not None and n not in addresses:
                    tails.add(hx(n))
                elif n is None:
                    indirect.add(i.ops[0])
            # Preserve raw offsets, not guessed field identities. ECX/ESI etc
            # may be the binding, receiver or stream; no target claim is made.
            for op in i.ops:
                if "[" in op and re.search(r"\bE(?:AX|BX|CX|DX|SI|DI)\b", op):
                    fields.add(op)
        r.update(direct_calls=";".join(sorted(direct)), tail_calls=";".join(sorted(tails)), indirect_calls=";".join(sorted(indirect)),
                 fields=";".join(sorted(fields)))
    return rows


def read_rows(root, export=None, game=None):
    path = root / "docs/tracks/client/console-bindings.csv"
    # Reconstruct from primary evidence, never require a disposable intermediate
    # to exist or trust its possibly stale source locators during --check.
    return generate_rows(root, export, game) if path.exists() else []


def source_claims(root):
    """Reconstruct current ties; every folded hook's owners must all be tied.

    read_rows rebuilds primary evidence and source locators, including duplicate
    proofs. Unenriched source-only fixtures use the unique-name scan below.
    Equal-multiplicity invocations have explicitly interchangeable locations.
    """
    rows = read_rows(root)
    if rows and not any(r.get("source_proof") for r in rows):
        index = source_index(source_sites(root))
        for r in rows:
            tie_source(r, index)
    owners = collections.defaultdict(list)
    # Include every generated hook even for unbound classes. Inherited base
    # methods are not macro bodies; getObjectDelta is included only if supplied.
    hooks = {"~ConsoleClass", *SLOTS[22:31]} - {"getObjectDeltaAsString"}
    for r in rows:
        if r["image"] != CLIENT:
            continue
        slots = r["slots"].split(";")
        members = set(r["members"].split(";"))
        owners[int(r["constructor"], 16)].append((r, "ConsoleClass"))
        for n, method in enumerate(SLOTS):
            # The inspected client base delta body is 00410C61. A different
            # slot target is an override even when its class has no source site.
            if method in hooks or method in members or (n == 28 and int(slots[n], 16) != 0x410c61):
                owners[int(slots[n], 16)].append((r, method))
    # A handwritten forwarding override can share an inherited base slot with
    # other classes. Those classes still constrain ownership even when they do
    # not declare the method in a supported source construction of their own.
    all_owners = collections.defaultdict(list)
    for r in rows:
        if r["image"] == CLIENT:
            for target in r["slots"].split(";"):
                all_owners[int(target, 16)].append(r)
    claims, mixed = {}, []
    for a, bindings in owners.items():
        if all(r["file"] for r, _ in bindings) and all(r["file"] for r in all_owners[a]):
            claims[a] = sorted({("done", r["file"], r["console_name"] + "::" + method)
                                for r, method in bindings})
        else:
            mixed.append(a)
    return claims, rows, mixed


def csv_text(rows):
    out = io.StringIO(newline="")
    w = csv.DictWriter(out, FIELDS, lineterminator="\n", extrasaction="ignore")
    w.writeheader()
    w.writerows(sorted(rows, key=lambda r: (r["image"], r["console_name"], r["instance"])))
    return out.getvalue()


def generate_rows(root, export=None, game=None):
    export = export or root / "out/name-map/exports"
    game = input_path(game, "BF2_RETAIL_GAME_DIR")
    rows, funcs = [], {}
    for image, sub in SUBDIRS.items():
        from client_classify import verify_image
        verify_image(game / image, export / sub, image)
        decoded, fs, count = decode(image, game / image, export / sub)
        print(f"{image}: {len(decoded)} registrations; {count} constructor templates", file=sys.stderr)
        rows += decoded
        funcs[image] = fs
    linux, _ = client.read_table(root / "docs/tracks/bf2/console-bindings.csv", ("console_name", "namespace", "class"))
    sites = source_sites(root)
    enrich(rows, funcs, sites, linux)
    import client_console_links
    client_console_links.enrich(root, PE(game / CLIENT), funcs[CLIENT], rows, sites)
    client_console_links.dedicated_receivers(PE(game / DED), funcs[DED], rows, sites)
    return rows


def public_csv(rows, linux):
    """Reader-facing locators and proved targets; operands stay private."""
    index = collections.defaultdict(list)
    for r in linux:
        index[r["console_name"]].append(r)
    out = io.StringIO(newline="")
    w = csv.DictWriter(out, PUBLIC_FIELDS, lineterminator="\n")
    w.writeheader()
    for r in sorted(rows, key=lambda r: (r["console_name"], r["image"], r["instance"])):
        lr = index[r["console_name"]]
        direct = {a for k in ("direct_calls", "tail_calls") for a in r[k].split(";") if a}
        computed = [op for op in r["indirect_calls"].split(";") if op and memory(op, {}) is None]
        target = (next(iter(direct)) if len(direct) == 1 and not computed and r["linux_class"]
                  and len(lr) == 1 and lr[0].get("target")
                  and lr[0].get("binary_calls") == lr[0]["target"] else "")
        tie = "+".join(k for k, yes in (("source", r["file"]), ("linux", r["linux_class"])) if yes) or r["source_reason"]
        w.writerow({**{k: r[k] for k in PUBLIC_FIELDS[:5]}, "tie": tie, "target": target,
                    "rule": r.get("source_rule", "")})
    return out.getvalue()


def generate(root, export, game):
    rows = generate_rows(root, export, game)
    linux, _ = client.read_table(root / "docs/tracks/bf2/console-bindings.csv", ("console_name",))
    return public_csv(rows, linux), csv_text(rows)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, default=client.REPO)
    p.add_argument("--export", type=Path, default=Path("out/name-map/exports"))
    p.add_argument("--game", type=Path, help="original Windows images; defaults to $BF2_RETAIL_GAME_DIR")
    p.add_argument("--check", action="store_true")
    p.add_argument("--seed-entries", choices=SUBDIRS,
                   help="write CRT/vtable function entry addresses to stdout, without generating tables")
    a = p.parse_args()
    require_input(p, a, "--game", "BF2_RETAIL_GAME_DIR")
    if a.seed_entries:
        print(seed_entries(PE(a.game / a.seed_entries), instructions(
            a.export / SUBDIRS[a.seed_entries] / "console-instructions.tsv")), end="")
        return 0
    text, raw = generate(a.root, a.export, a.game)
    dest = a.root / "docs/tracks/client/console-bindings.csv"
    if a.check:
        return 0 if client.check_text(dest, text) else 1
    dest.write_text(text)
    private = a.root / "out/name-map/console-bindings-raw.csv"
    private.parent.mkdir(parents=True, exist_ok=True)
    private.write_text(raw)
    return 0


if __name__ == "__main__":
    sys.exit(main())
