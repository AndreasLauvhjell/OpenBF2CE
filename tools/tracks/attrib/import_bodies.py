#!/usr/bin/env python3
"""Check proposed renderer helper classifications against exported instructions and PE bytes.

Only library/runtime family names are published. The audit and sampled complete
listings belong under out/. This tool does not modify source or original inputs.
"""
import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path
import random
import re
import subprocess

from extract import PE
from reviewed import FIELDS, IMAGE_SHA256
from rules import STL_ERRORS as STL_LITERALS

SAMPLE_SEED = 0xBF2150
RAW = re.compile(r"^([0-9a-f]{8}):\s+((?:[0-9a-f]{2} ?)+)\s+([a-z][a-z0-9.]*)(?:\s+(.*))?$")
HEX = re.compile(r"0x[0-9a-f]+")
MEM = re.compile(r"\[(0x[0-9a-f]+)\]")
REG = re.compile(r"e(?:ax|bx|cx|dx|si|di|bp|sp)$")
OPS = set("push pop mov movzx movsx lea add sub inc dec cmp test xor and or not neg sbb adc imul mul idiv div shl shr sar shld shrd xchg cdq cwde ret leave call jmp nop int3 rep repne movsb movsd stosb stosd lodsd cld sahf fnstsw fstsw fld fst fstp fild fistp fadd faddp fsub fsubp fsubr fsubrp fmul fmulp fdiv fdivp fdivr fdivrp fcomp fcompp fucomp fucompp fld1 fldz fabs fchs fldcw fnstcw wait fwait".split())


def rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream, delimiter="\t"))


def disassembly(text):
    result = {}
    for line in text.splitlines():
        m = RAW.match(line)
        if m:
            result[int(m[1], 16)] = (bytes.fromhex(m[2]), m[3], re.sub(r"\s*<[^>]*>", "", m[4] or ""))
    return result


def family(name, kind):
    name = name.lower()
    if kind == "generated":
        for token, label in (("scalar", "scalar-delete"), ("vector deleting", "vector-delete"),
                             ("vector destructor iterator", "vector-destroy"),
                             ("copy", "member-copy"), ("assignment", "member-copy"),
                             ("epilogue", "seh-epilogue"), ("continuation", "stream-continuation"),
                             ("funclet", "cleanup-funclet"), ("fragment", "cleanup-funclet"),
                             ("destructor", "member-destroy")):
            if token in name:
                return label
        return "unsupported-generated"
    if "uninitialized" in name:
        return "uninitialized"
    if "allocator" in name or "allocation forwarding" in name:
        return "allocator"
    if any(t in name for t in ("ostream", "istream", "istrstream", "use_facet", "string operator")):
        return "stream-string"
    if "tree" in name or any(t in name for t in ("std::map", "std::set", "std::multimap", "associative", "stdext")):
        return "tree"
    if "vector" in name:
        return "vector"
    if "list" in name or "deque" in name:
        return "list-deque"
    if "destroy" in name:
        return "destroy"
    if "exception" in name or "logic_error" in name or "out_of_range" in name:
        return "exception"
    if any(t in name for t in ("copy", "fill", "swap", "pair", "construct")):
        return "copy-fill"
    if any(t in name for t in ("sort", "heap", "partition", "median", "med3", "merge", "rotate", "reverse",
                               "distance", "advance", "bound", "find_if", "difference", "temporary", "iterator",
                               "transform", "less", "predicate")):
        return "algorithm"
    return "unsupported-library"


def ranges_for(instructions, decoded, pe):
    """Sum actual decoded instruction lengths, retaining noncontiguous Ghidra bodies."""
    spans, body = [], bytearray()
    for a in instructions:
        if a not in decoded:
            raise ValueError("instruction boundary absent from disassembly at 0x%08X" % a)
        raw, _, _ = decoded[a]
        off = pe.off(a)
        if off is None or not pe.in_sec(a, ".text") or pe.data[off:off + len(raw)] != raw:
            raise ValueError("decoded bytes disagree with image at 0x%08X" % a)
        if spans and spans[-1][0] + spans[-1][1] == a:
            spans[-1] = spans[-1][0], spans[-1][1] + len(raw)
        elif spans and spans[-1][0] + spans[-1][1] > a:
            raise ValueError("overlapping instructions")
        else:
            spans.append((a, len(raw)))
        body.extend(raw)
    return spans, hashlib.sha256(body).hexdigest()


def imported(target, decoded, imports):
    if target in imports:
        return imports[target]
    item = decoded.get(target)
    if item and item[1] == "jmp":
        m = MEM.search(item[2])
        if m:
            return imports.get(int(m[1], 16), "")
    return ""


def allocation_roots(decoded, imports):
    """Exact module-tagged bf_malloc wrapper and framed bf_free tail wrappers."""
    result = set()
    addresses = sorted(decoded)
    for n, a in enumerate(addresses):
        seq = [(decoded[s][1], decoded[s][2]) for s in addresses[n:n + 11]]
        if seq[:2] != [("push", "ebp"), ("mov", "ebp, esp")]:
            continue
        if seq[2] == ("pop", "ebp") and seq[3][0] == "jmp":
            mm = MEM.fullmatch(seq[3][1].removeprefix("dword ptr "))
            if mm and imports.get(int(mm[1], 16), "").startswith("memory.dll!?bf_free@"):
                result.add(a)
        if (seq[2][0] == "mov" and re.fullmatch(r"eax, dword ptr \[0x[0-9a-f]+\]", seq[2][1]) and
                seq[3:6] == [("mov", "ecx, dword ptr [ebp + 0x8]"), ("push", "eax"), ("push", "ecx")] and
                seq[6][0] == "call" and seq[7:10] == [("add", "esp, 0x8"), ("pop", "ebp"), ("ret", "")]):
            mm = MEM.fullmatch(seq[6][1].removeprefix("dword ptr "))
            if mm and imports.get(int(mm[1], 16), "").startswith("memory.dll!?bf_malloc@"):
                result.add(a)
    return result


def runtime_import(name):
    """A finite DLL/API allowlist; arbitrary CRT or Memory imports do not qualify."""
    dll, _, name = name.partition("!")
    if dll == "msvcp71.dll":
        return name.startswith("?") and any(t in name for t in ("@std@@", "@std@", "basic_string", "exception"))
    if dll == "msvcr71.dll":
        return (name in {"memmove", "memcpy", "memset", "malloc", "free", "_CxxThrowException", "__CxxFrameHandler",
                         "_except_handler3", "_ftol2", "_ftol", "_purecall", "_stricmp", "strcmp", "strlen", "floor"} or
                name.startswith(("??2@", "??3@", "??_U@", "??_V@", "??0exception@", "??1exception@", "??0bad_alloc@", "??0bad_cast@")))
    return dll == "memory.dll" and name.startswith(("?bf_malloc@", "?bf_free@", "?bf_realloc@"))


def expanded_sites(entry, sites, decoded, entries, imports):
    """Follow actual fallthroughs omitted by noreturn guesses in the function export."""
    upper = next((a for a in entries if a > entry), 0x11000000)
    pending, found = list(sites), set()
    while pending:
        a = pending.pop()
        if a in found:
            continue
        if a not in decoded:
            raise ValueError("instruction boundary absent from disassembly at 0x%08X" % a)
        raw, m, o = decoded[a]
        found.add(a)
        target = int(o, 16) if re.fullmatch(r"0x[0-9a-f]+", o) else None
        imp = imported(target, decoded, imports) if target is not None else ""
        mm = MEM.fullmatch(o.removeprefix("dword ptr "))
        if mm:
            imp = imports.get(int(mm[1], 16), "")
        if m.startswith("j") and target is not None and entry <= target < upper:
            pending.append(target)
        if m in ("ret", "jmp") or m == "call" and imp.endswith("!_CxxThrowException"):
            continue
        nxt = a + len(raw)
        if nxt not in sites and not entry <= nxt < upper:
            raise ValueError("fallthrough leaves function boundary at 0x%08X" % a)
        if decoded.get(nxt, (None, None))[1] == "int3":
            raise ValueError("fallthrough reaches padding at 0x%08X" % a)
        pending.append(nxt)
    return sorted(found)


def exception_metadata(pe, address, vtable=False):
    """Require standard-library RTTI, not merely a pointer into read-only data."""
    if vtable:
        col = pe.u32(address - 4)
        td = pe.u32(col + 12) if col and pe.in_sec(col, ".rdata") else None
    else:
        array = pe.u32(address + 12) if pe.in_sec(address, ".rdata") else None
        ct = pe.u32(array + 4) if array and pe.in_sec(array, ".rdata") else None
        td = pe.u32(ct + 4) if ct and pe.in_sec(ct, ".rdata") else None
    name = pe.cstr(td + 8) if td and pe.in_sec(td, ".data") else ""
    return bool(name and name.startswith(".?AV") and "@std@@" in name)


def diagnostic_roots(exported, decoded, entries, pe, imports):
    """Standard length/range throw kernels with attested exception RTTI."""
    result, tables = set(), set()
    for a, sites in exported.items():
        if not any(m == "push" and re.fullmatch(r"0x[0-9a-f]+", o) and pe.cstr(int(o, 16)) in STL_LITERALS
                   for s in sites if s in decoded for _, m, o in [decoded[s]]):
            continue
        try:
            full = expanded_sites(a, sites, decoded, entries, imports)
        except ValueError:
            continue
        seq = [decoded[s] for s in full]
        threw, typed, valid, local_tables = False, False, len(seq) <= 100, set()
        for _, m, o in seq:
            if m.startswith("j"):
                valid = False
            if m == "call":
                mm = MEM.fullmatch(o.removeprefix("dword ptr "))
                imp = imports.get(int(mm[1], 16), "") if mm else imported(int(o, 16), decoded, imports) if re.fullmatch(r"0x[0-9a-f]+", o) else ""
                valid &= bool(imp and runtime_import(imp))
                threw |= imp.endswith("!_CxxThrowException")
            for t in HEX.findall(o):
                v = int(t, 16)
                if v in imports or not any(pe.in_sec(v, sec) for sec in (".text", ".data", ".rdata")):
                    continue
                if m == "call":
                    continue
                metadata = m == "push" and exception_metadata(pe, v)
                typed |= metadata
                # Exception vtables lack a COL in this VC7.1 image. Require two
                # code slots and a receiver-relative/stack destination; the
                # thrown CatchableType must independently name std's exception.
                table = (m == "mov" and re.fullmatch(r"dword ptr \[e\w+ - 0x[0-9a-f]+\], 0x[0-9a-f]+", o) and
                         pe.in_sec(v, ".rdata") and pe.in_sec(pe.u32(v) or 0, ".text") and
                         pe.in_sec(pe.u32(v + 4) or 0, ".text"))
                if table:
                    local_tables.add(v)
                if MEM.search(o) or not (pe.cstr(v) in STL_LITERALS or metadata or table):
                    valid = False
        if valid and threw and typed:
            result.add(a)
            tables.update(local_tables)
    return result, tables


def support_proposals(metadata, exported, decoded, pe, imports):
    """Propose bounded STL kernels; each still passes the full closed-call audit.

    These support already classified callees without assigning new public rows.
    They are selected by instruction patterns, never by address neighbourhoods.
    """
    result = []
    for a, sites in exported.items():
        seq = [decoded[s] for s in sites if s in decoded]
        if len(seq) != len(sites) or not seq:
            continue
        messages = {pe.cstr(int(o, 16)) for _, m, o in seq
                    if m == "push" and re.fullmatch(r"0x[0-9a-f]+", o)} & STL_LITERALS
        label = ""
        if messages:
            label = "std::_Tree helper" if any(s.startswith("map/set") for s in messages) else "std::vector helper"
        elif len(seq) <= 80 and not any(m == "call" for _, m, _ in seq):
            # Pointer-only tree navigation/rotation: links 0/4/8, byte nil
            # tests, local control flow; no value-field reads or arithmetic.
            nil = any(m == "cmp" and "byte ptr [" in o and o.endswith(", 0x0") for _, m, o in seq)
            valid = nil
            for _, m, o in seq:
                if m not in {"push", "pop", "mov", "cmp", "test", "lea", "ret", "nop"} and not m.startswith("j"):
                    valid = False
                for operand in re.findall(r"(?:byte|word|dword) ptr \[([^]]+)\]", o):
                    if "ebp" in operand or "esp" in operand:
                        continue
                    offset = re.search(r"\+ (0x[0-9a-f]+)", operand)
                    if offset and int(offset[1], 16) not in (4, 8) and not (m == "cmp" and "byte ptr" in o):
                        valid = False
            if valid:
                label = "std::_Tree helper"
        if not label:
            text = "\n".join(o for _, _, o in seq)
            calls = [imported(int(o, 16), decoded, imports) if re.fullmatch(r"0x[0-9a-f]+", o) else
                     imports.get(int(MEM.search(o)[1], 16), "") if MEM.search(o) else ""
                     for _, m, o in seq if m == "call"]
            if (len(seq) <= 60 and calls and all(c.endswith(("!_stricmp", "!strcmp")) for c in calls) and
                    "+ 0x18]" in text and "+ 0x4]" in text):
                label = "std string-equality predicate adapter"
        if label and a in metadata:
            result.append(dict(address="0x%08X" % a, size=metadata[a]["size"], kind="library", class_and_member=label))
    return result


def structure(family, ins):
    """Family grammar over the complete body, after global/call/control-flow checks."""
    mn = [m for _, m, _ in ins]
    text = "\n".join(o for _, _, o in ins)
    calls = sum(m == "call" for m in mn)
    branches = sum(m.startswith("j") and m != "jmp" for m in mn)
    stores = sum(m == "mov" and o.split(",", 1)[0].endswith("]") for _, m, o in ins)
    memory = "[" in text
    backwards = any(m.startswith("j") and re.fullmatch(r"0x[0-9a-f]+", o) and int(o, 16) < a
                    for a, m, o in ins)
    forwarder = calls == 1 and not backwards and branches <= 2 and len(ins) <= 40
    if not ins or not any(m in ("ret", "jmp") for m in mn):
        return "no return or tail transfer"
    if family in ("unsupported-generated", "unsupported-library"):
        return "no supported family grammar"
    if family == "uninitialized":
        ok = forwarder or memory and branches > 0 and (backwards or calls > 0)
    elif family == "allocator":
        ok = (calls > 0 and len(ins) <= 180) or (memory and (stores > 0 or "rep" in mn) and len(ins) <= 80)
    elif family in ("copy-fill", "member-copy"):
        ok = memory and (stores > 0 or "rep" in mn or calls > 0) and (family != "member-copy" or not backwards)
    elif family == "destroy":
        ok = forwarder or memory and branches > 0 and (calls > 0 or backwards)
    elif family == "tree":
        ok = memory and ((branches > 0 and ("byte ptr" in text or calls > 0)) or
                         (stores >= 3 and len(ins) <= 100)) or forwarder
    elif family == "vector":
        ok = memory and (any(t in text for t in ("+ 0x4]", "+ 0x8]", "+ 4]", "+ 8]")) or
                         "imul" in mn or "sar" in mn) or forwarder
    elif family == "list-deque":
        ok = memory and (branches > 0 or calls > 0)
    elif family == "algorithm":
        ok = memory and (branches > 0 or calls > 0) or forwarder
    elif family in ("stream-string", "stream-continuation"):
        ok = calls > 0 and memory and len(ins) <= 200
    elif family == "exception":
        ok = memory and calls > 0 and not backwards and len(ins) <= 60
    elif family == "scalar-delete":
        ok = (branches == 1 and calls >= 1 and stores <= 8 and len(ins) <= 110 and
              any(m == "test" and o.endswith(", 0x1") for _, m, o in ins) and
              any(m == "ret" and o == "0x4" for _, m, o in ins))
    elif family == "member-destroy":
        ok = not backwards and calls > 0 and stores <= 8 and branches <= 6
    elif family == "cleanup-funclet":
        ok = "ebp" in text and calls <= 4 and len(ins) <= 36
    elif family == "seh-epilogue":
        ok = not calls and "fs:" in text and "pop" in mn and "ret" in mn and len(ins) <= 16
    elif family in ("vector-delete", "vector-destroy"):
        ok = calls > 0 and backwards and branches > 0
    else:
        ok = False
    return "" if ok else "body does not satisfy " + family + " grammar"


def dominators(ins):
    """Instruction dominators; disconnected EH fragments have no inherited registers."""
    indexes = {a: n for n, (a, _, _) in enumerate(ins)}
    predecessors = [set() for _ in ins]
    successors = [set() for _ in ins]
    for n, (_, m, o) in enumerate(ins):
        target = int(o, 16) if re.fullmatch(r"0x[0-9a-f]+", o) else None
        if m.startswith("j") and target in indexes:
            successors[n].add(indexes[target])
        if m not in ("ret", "jmp") and n + 1 < len(ins):
            successors[n].add(n + 1)
        for s in successors[n]:
            predecessors[s].add(n)
    reachable, pending = set(), [0] if ins else []
    while pending:
        n = pending.pop()
        if n not in reachable:
            reachable.add(n)
            pending.extend(successors[n] - reachable)
    all_bits = (1 << len(ins)) - 1
    dom = [all_bits if n in reachable and n else 1 << n for n in range(len(ins))]
    changed = True
    while changed:
        changed = False
        for n in sorted(reachable - {0}):
            bits = all_bits
            for p in predecessors[n]:
                bits &= dom[p]
            bits |= 1 << n
            if dom[n] != bits:
                dom[n], changed = bits, True
    return {a: {ins[n][0] for n in range(len(ins)) if dom[k] & (1 << n)} for a, k in indexes.items()}


def safety(ins, family, pe, decoded, imports, candidates, element_calls, handlers, tables=()):
    """No engine static storage, strings, unknown calls, or unbounded indirect control flow."""
    sites = {a for a, _, _ in ins}
    dom = dominators(ins)
    registers, dependencies, failures = {}, set(), []
    for a, m, o in ins:
        if m not in OPS and not (m.startswith("j") or m.startswith("set") or m.startswith("cmov")):
            failures.append("unsupported opcode at 0x%08X" % a)
        target = int(o, 16) if re.fullmatch(r"0x[0-9a-f]+", o) else None
        # Imports cached in nonvolatile registers, as emitted by VC7.1. A write
        # kills the cached identity; a call kills all volatile identities.
        imp = imported(target, decoded, imports) if target is not None else ""
        absolute = MEM.fullmatch(o.removeprefix("dword ptr "))
        if absolute:
            imp = imports.get(int(absolute[1], 16), "")
        if REG.fullmatch(o):
            identity = registers.get(o)
            imp = identity[1] if identity and identity[0] in dom[a] else ""
        if m in ("call", "jmp") and not (m == "jmp" and target in sites):
            if imp:
                if not runtime_import(imp):
                    failures.append("non-allowlisted import at 0x%08X" % a)
            elif target in element_calls or target in handlers:
                pass
            elif target in candidates:
                dependencies.add(target)
            else:
                failures.append("unknown call/tail target at 0x%08X" % a)
            if m == "call":
                for reg in ("eax", "ecx", "edx"):
                    registers.pop(reg, None)
        elif m.startswith("j") and target not in sites:
            if target in candidates:
                dependencies.add(target)
            else:
                failures.append("branch leaves exported body at 0x%08X" % a)
        for token in HEX.findall(o):
            value = int(token, 16)
            if not any(pe.in_sec(value, sec) for sec in (".text", ".rdata", ".data")):
                continue
            if m in ("call", "jmp") or m.startswith("j"):
                continue
            if value in imports:
                continue
            if m == "push" and value in handlers:
                continue
            if m == "push" and pe.cstr(value) in STL_LITERALS:
                continue
            if m == "mov" and value in tables and (family in ("exception", "scalar-delete") or
                    re.fullmatch(r"dword ptr \[e\w+ - 0x[0-9a-f]+\], 0x[0-9a-f]+", o)):
                continue
            if m == "push" and exception_metadata(pe, value):
                continue
            failures.append("static image reference at 0x%08X" % a)
        dest = o.split(",", 1)[0]
        aliases = {alias: "e" + full for full, parts in (("ax", ("al", "ah", "ax")),
                   ("bx", ("bl", "bh", "bx")), ("cx", ("cl", "ch", "cx")), ("dx", ("dl", "dh", "dx")),
                   ("si", ("si",)), ("di", ("di",))) for alias in parts}
        dest = aliases.get(dest, dest)
        if REG.fullmatch(dest) and m not in ("cmp", "test", "push", "call", "jmp"):
            registers.pop(dest, None)
            source = o.split(", ", 1)[1] if ", " in o else ""
            slot = MEM.fullmatch(source.removeprefix("dword ptr "))
            if m == "mov" and slot and int(slot[1], 16) in imports:
                registers[dest] = a, imports[int(slot[1], 16)]
    return sorted(set(failures)), dependencies


def sample_rows(passed, count=40):
    """Fixed seed, round-robin family and address-quartile strata."""
    rng = random.Random(SAMPLE_SEED)
    ordered = sorted(passed, key=lambda r: int(r["address"], 16))
    strata = collections.defaultdict(list)
    for i, r in enumerate(ordered):
        strata[r["kind"], r["family"], min(3, i * 4 // len(ordered))].append(r)
    keys = sorted(strata)
    rng.shuffle(keys)
    for rs in strata.values():
        rng.shuffle(rs)
    result = []
    # Cover every available kind/family before spending remaining selections on
    # additional quartiles. A sparse generated pattern must not be crowded out.
    for group in sorted({key[:2] for key in keys}):
        candidates = [key for key in keys if key[:2] == group and strata[key]]
        result.append(strata[rng.choice(candidates)].pop())
    if len(result) > count:
        raise ValueError("sample is too small to cover every helper family")
    while len(result) < min(count, len(ordered)):
        for key in keys:
            if strata[key]:
                result.append(strata[key].pop())
                if len(result) == min(count, len(ordered)):
                    break
    return sorted(result, key=lambda r: int(r["address"], 16))


def audit(decisions, metadata, exported, decoded, pe, elements=()):
    identities = [int(r["address"], 16) for r in decisions]
    if len(identities) != len(set(identities)) or any(r["kind"] not in ("library", "generated", "written") for r in decisions):
        raise ValueError("duplicate proposal address or unsupported kind")
    candidates = {int(r["address"], 16): r for r in decisions if r["kind"] in ("library", "generated")}
    proposed = set(candidates)
    imports = pe.imports()
    for r in support_proposals(metadata, exported, decoded, pe, imports):
        candidates.setdefault(int(r["address"], 16), r)
    entries = sorted(metadata)
    diagnostics, tables = diagnostic_roots(exported, decoded, entries, pe, imports)
    elements = set(elements) | allocation_roots(decoded, imports) | diagnostics
    handlers = set()
    for a, (_, m, o) in decoded.items():
        if m != "mov" or not re.fullmatch(r"eax, 0x[0-9a-f]+", o):
            continue
        info = int(o.split(", ")[1], 16)
        # The following instruction must actually jump to __CxxFrameHandler.
        nxt = decoded.get(a + len(decoded[a][0]))
        if nxt and nxt[1] == "jmp" and re.fullmatch(r"0x[0-9a-f]+", nxt[2]):
            if imported(int(nxt[2], 16), decoded, imports).endswith("!__CxxFrameHandler") and pe.u32(info) in (0x19930520, 0x19930521, 0x19930522):
                handlers.add(a)
    accepted, rejected, dependencies = {}, {}, {}
    for a, r in sorted(candidates.items()):
        try:
            if a not in metadata or int(metadata[a]["size"]) != int(r["size"]):
                raise ValueError("not an exported entry of the recorded size")
            sites = exported.get(a, [])
            if not sites or sites[0] != a:
                raise ValueError("no complete instruction export at entry")
            spans, digest = ranges_for(sites, decoded, pe)
            if sum(n for _, n in spans) != int(r["size"]):
                raise ValueError("decoded instruction size sum differs from recorded size")
            sites = expanded_sites(a, sites, decoded, entries, imports)
            ins = [(s, decoded[s][1], decoded[s][2]) for s in sites]
            fam = family(r["class_and_member"], r["kind"])
            failures, deps = safety(ins, fam, pe, decoded, imports, candidates, set(elements), handlers, tables)
            shape_error = structure(fam, ins)
            if shape_error:
                failures.append(shape_error)
            if failures:
                raise ValueError("; ".join(failures))
            accepted[a] = dict(address=r["address"], size=r["size"], kind=r["kind"], family=fam,
                               body_sha256=digest, ranges=";".join("%08X:%X" % s for s in spans))
            dependencies[a] = deps - {a}
        except ValueError as error:
            rejected[a] = str(error)
    # A mutually recursive helper group may pass together; any rejected callee
    # poisons its callers. No classification is propagated to arbitrary callees.
    while True:
        invalid = {a: dependencies[a] - accepted.keys() for a in accepted if dependencies[a] - accepted.keys()}
        if not invalid:
            break
        for a, deps in sorted(invalid.items()):
            rejected[a] = "unverified helper callees: " + ",".join("0x%08X" % d for d in sorted(deps))
            del accepted[a]
    return [r for a, r in accepted.items() if a in proposed], {a: r for a, r in rejected.items() if a in proposed}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ("decisions", "functions", "instructions", "image", "listing", "table", "audit", "sample"):
        ap.add_argument("--" + name, type=Path, required=True)
    ap.add_argument("--ledger", type=Path, help="source ties identifying permitted element constructors/destructors")
    args = ap.parse_args()
    pe = PE(args.image)
    if hashlib.sha256(pe.data).hexdigest() != IMAGE_SHA256:
        ap.error("image SHA256 is not the renderer classification image")
    attestation = rows(args.instructions.parent / "image.tsv")
    if (len(attestation) != 1 or attestation[0]["image"] != "RendDX9.dll" or
            attestation[0]["language"] != "x86:LE:32:default" or attestation[0]["sha256"] != IMAGE_SHA256):
        ap.error("instruction export image/language/SHA256 mismatch")
    # Always regenerate the disassembly from this image. No stale listing is trusted.
    args.listing.parent.mkdir(parents=True, exist_ok=True)
    raw = subprocess.check_output(["objdump", "-d", "--x86-asm-syntax=intel", str(args.image)], text=True)
    args.listing.write_text(raw)
    decoded = disassembly(raw)
    meta = {int(r["entry"], 16): r for r in rows(args.functions)}
    exported = collections.defaultdict(list)
    for r in rows(args.instructions):
        exported[int(r["entry"], 16)].append(int(r["address"], 16))
    entries = sorted(meta)
    restarted = []
    for n, entry in enumerate(entries):
        if any(s not in decoded for s in exported.get(entry, ())):
            upper = entries[n + 1] if n + 1 < len(entries) else entry + int(meta[entry]["size"])
            extra = subprocess.check_output(["objdump", "-d", "--x86-asm-syntax=intel",
                "--start-address=" + hex(entry), "--stop-address=" + hex(upper), str(args.image)], text=True)
            decoded.update(disassembly(extra))
            restarted.append("0x%08X" % entry)
    elements = set()
    if args.ledger:
        with args.ledger.open(newline="") as stream:
            for r in csv.DictReader(stream):
                parts = r["symbol"].split("::")
                if (r["image"] == "RendDX9.dll" and r["status"] == "done" and len(parts) >= 2 and
                        parts[-1].lstrip("~") == parts[-2]):
                    elements.add(int(r["address"], 16))
    passed, rejected = audit(rows(args.decisions), meta, exported, decoded, pe, elements)
    with args.table.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, FIELDS, lineterminator="\n")
        writer.writeheader()
        writer.writerows(passed)
    args.audit.write_text(json.dumps(dict(image_sha256=IMAGE_SHA256, seed=SAMPLE_SEED, restarted=restarted,
        inputs={name: hashlib.sha256(getattr(args, name).read_bytes()).hexdigest()
                for name in ("decisions", "functions", "instructions", "image", "ledger") if getattr(args, name)},
        passed=len(passed), rejected={"0x%08X" % a: why for a, why in sorted(rejected.items())}),
        indent=2, sort_keys=True) + "\n")
    decision_index = {int(r["address"], 16): r for r in rows(args.decisions)}
    with args.table.with_name(args.table.stem + "-rejections.csv").open("w", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(("address", "size", "kind", "reason"))
        for a, why in sorted(rejected.items()):
            writer.writerow(("0x%08X" % a, decision_index[a]["size"], decision_index[a]["kind"], why))
    selected = sample_rows(passed)
    lines = []
    for r in selected:
        a = int(r["address"], 16)
        lines.append("\n%s %s %s size %s" % (r["address"], r["kind"], r["family"], r["size"]))
        lines.extend("%08X: %s %s" % (s, decoded[s][1], decoded[s][2]) for s in
                     expanded_sites(a, exported[a], decoded, sorted(meta), pe.imports()))
    args.sample.write_text("\n".join(lines) + "\n")
    print("accepted", collections.Counter((r["kind"], r["family"]) for r in passed))
    print("rejected", len(rejected), "sample", len(selected))


if __name__ == "__main__":
    main()
