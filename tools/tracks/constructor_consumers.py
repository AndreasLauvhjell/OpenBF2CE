#!/usr/bin/env python3
"""Audit readers, address escapes and copies of original i386 object ranges.

[CHOSEN, not recovered] analysis tooling. Positive observations and incomplete
coverage are separate records. Absence from the existing receiver inventory is
never a no-reader proof. The command does not discharge lifecycle candidates.
"""

import argparse
import collections
import csv
import dataclasses
import functools
import hashlib
import io
from pathlib import Path
import re
import struct

from constructor_defaults import ELF_SHA256, ROOT
from constructor_lifecycle import supported, read_operands
from constructor_reads import (load_listing, primary_ancestors, reader_this_word,
                               template_receivers, local_write_dominates)
from constructor_stores import (ALIASES, REGISTERS, VECTOR_REGISTERS, Image, Value,
                                extract, graph, memory, width)


@dataclasses.dataclass(frozen=True)
class Region:
    owner: str
    offset: int
    size: int

    def overlaps(self, start, size):
        return start < self.offset + self.size and self.offset < start + size


@dataclasses.dataclass(frozen=True, order=True)
class Finding:
    kind: str
    function: int
    site: int
    detail: str


@dataclasses.dataclass
class Result:
    findings: list = dataclasses.field(default_factory=list)

    def add(self, kind, function, site, detail):
        self.findings.append(Finding(kind, function, site, detail.rstrip()))

    def merge(self, other):
        self.findings.extend(other.findings)

    def verdict(self):
        # A local uninitialized entry is a candidate, not proof that an engine
        # allocation can reach it unwritten. Callers/constructors remain duties.
        if any(f.kind == "obligation" for f in self.findings):
            return "obligation"
        if any(f.kind == "reader before write" for f in self.findings):
            return "reader before any write"
        if any(f.kind == "reader after write" for f in self.findings):
            return "readers only after a write"
        return "no reader"


def address(operand, state):
    ref = memory(operand)
    if ref:
        off, reg, index, _ = ref
        base = state.get(reg)
        if base and not index:
            return Value("absolute" if base.kind == "constant" else base.kind, base.number + off)
    if re.fullmatch(r"0x[0-9a-f]+", operand):
        return Value("absolute", int(operand, 16))
    return None


def value(operand, state):
    if operand.startswith("$"):
        return Value("constant", int(operand[1:], 0))
    if operand in state:
        return state[operand]
    ptr = address(operand, state)
    return state.get(("stack", ptr.number)) if ptr and ptr.kind == "stack" else None


def root(value_, region):
    return bool(value_ and (value_.kind in ("object", "object range") or
                           value_.kind.startswith("receiver:" + region.owner + "@")))


def relative(event, region, own):
    return (("receiver_class" not in event and own) or event.get("receiver_class") == region.owner)


def copy_name(image, instruction):
    name = image.name(instruction.target) if image and instruction.target is not None else ""
    if not name:
        label = re.search(r"<([^<>]+)>", instruction.text)
        name = label[1] if label else ""
    return name if re.fullmatch(r"(?:memcpy|memmove)(?:@plt)?", name) else None


def successors(body, site):
    edges, _, _ = graph(body)
    indexes = {i.address: n for n, i in enumerate(body)}
    todo = list(edges[indexes[site]])
    seen = set()
    while todo:
        n = todo.pop()
        if n not in seen:
            seen.add(n)
            todo.extend(edges[n])
    return {body[n].address for n in seen}


class ConsumerAnalyzer:
    """Analyze explicitly attributed entries, following member pointers once.

    This uses strict extractor states. Lost aliases, unsupported instructions,
    unknown callees and copies without exact bounds produce obligations. A
    function result covers that entry and its one-level callees only; the caller
    must add whole-object coverage obligations before using it as a class proof.
    """

    def __init__(self, image=None, abi="elf"):
        self.image, self.abi = image, abi
        self.cache = collections.OrderedDict()

    def snapshots(self, body, entry_state=None, receiver_members=None, receiver_arguments=None, this_word=4):
        key = (tuple(body), tuple(sorted((entry_state or {}).items(), key=repr)),
               tuple(sorted((receiver_members or {}).items())), tuple(sorted((receiver_arguments or {}).items())), this_word)
        if key in self.cache:
            self.cache.move_to_end(key)
            return self.cache[key]
        states = {}
        initial = {} if self.abi == "elf" else {("stack", 4): None, "%ecx": Value("object", 0)}
        initial.update(entry_state or {})
        events = extract(body, include_reads=True, audit_provenance=True,
                         entry_state=initial, this_word=this_word,
                         receiver_members=receiver_members, receiver_arguments=receiver_arguments,
                         state_observer=lambda instruction, state: states.__setitem__(instruction.address, state))
        self.cache[key] = states, events
        if len(self.cache) > 64:
            self.cache.popitem(last=False)
        return states, events

    def destination(self, body, states, site, pointer, size, result, function):
        """Inspect copied destination bytes in this body; do not assume ownership."""
        if pointer is None or pointer.kind not in ("object", "stack") or size is None:
            result.add("obligation", function, site, "copy destination identity/range is not established")
            return
        reachable = successors(body, site)
        for instruction in body:
            if instruction.address not in reachable or instruction.address not in states:
                continue
            state = states[instruction.address]
            if instruction.mnemonic.startswith("call"):
                result.add("obligation", function, instruction.address,
                           "callee may consume copied destination bytes from 0x%x" % site)
            for operand in read_operands(instruction):
                ptr = address(operand, state)
                if ptr and ptr.kind == pointer.kind:
                    w = width(instruction.mnemonic)
                    if w is None or (ptr.number < pointer.number + size and pointer.number < ptr.number + w):
                        result.add("obligation", function, instruction.address,
                                   "destination of copy 0x%x is read; trace transferred bytes beyond one copy" % site)
            if instruction.mnemonic.startswith(("rep", "movs")):
                src = state.get("%esi")
                if src and src.kind == pointer.kind:
                    result.add("obligation", function, instruction.address,
                               "possible second copy of destination from 0x%x; deeper chain" % site)
            if instruction.mnemonic.startswith("ret") and state.get("%eax") == pointer:
                result.add("obligation", function, instruction.address,
                           "copy destination escapes as a returned pointer")
            for operand in instruction.operands:
                ptr = value(operand, state)
                if ptr and ptr.kind == pointer.kind and pointer.number <= ptr.number < pointer.number + size:
                    if instruction.mnemonic.startswith("mov") and len(instruction.operands) == 2:
                        dst_op = instruction.operands[1]
                        if dst_op not in (*REGISTERS, *ALIASES, *VECTOR_REGISTERS):
                            dst = address(dst_op, state)
                            if not dst or dst.kind != "stack":
                                result.add("obligation", function, instruction.address,
                                           "pointer into copied destination escapes to memory")
                    elif instruction.mnemonic.startswith("ret"):
                        result.add("obligation", function, instruction.address,
                                   "interior pointer into copied destination returned")

    def function(self, body, region, *, own=True, entry_state=None,
                 receiver_members=None, receiver_arguments=None, this_word=4, depth=1, prepared=None):
        result = Result()
        if not body:
            result.add("obligation", 0, 0, "no instructions")
            return result
        function = body[0].address
        states, events = prepared if prepared is not None else self.snapshots(
            body, entry_state, receiver_members, receiver_arguments, this_word)
        events = [e for e in events if relative(e, region, own)]
        by_site = collections.defaultdict(list)
        for event in events:
            by_site[event["address"]].append(event)
        sites = {i.address for i in body}
        next_instruction = {left.address: right for left, right in zip(body, body[1:])}
        last = body[-1]
        if last.address in states and not (last.mnemonic.startswith("ret") or last.mnemonic in ("jmp", "jmpl", "ud2", "hlt")):
            result.add("obligation", function, last.address, "instruction extent ends with unresolved fallthrough")
        proof_cache = {}
        for instruction in body:
            if instruction.address not in states:
                continue
            site, mn, ops = instruction.address, instruction.mnemonic, instruction.operands
            state = states[site]
            if not supported(instruction):
                result.add("obligation", function, site, "unsupported instruction: " + mn)
            if mn.startswith(("cmps", "scas", "cmpxchg8b", "cmpxchg16b")) or (
                    mn.startswith("rep") and not re.search(r"\b(?:movs|stos)[blw]\b", instruction.text)):
                result.add("obligation", function, site, "implicit memory access/width not modeled: " + instruction.text)
            if mn.startswith("bt") and any(memory(op) for op in ops):
                result.add("obligation", function, site, "bit-string index may extend past nominal memory word: " + instruction.text)
            if mn in ("addl", "subl") and len(ops) == 2 and any(root(value(op, state), region) for op in ops):
                delta = value(ops[0], state)
                if not delta or delta.kind != "constant":
                    result.add("obligation", function, site, "unbounded pointer arithmetic may escape the queried range: " + instruction.text)
            if (mn.startswith(("j", "loop")) and instruction.target not in sites):
                result.add("obligation", function, site, "unresolved dispatch or tail consumer: " + instruction.text)
            string = re.search(r"\bmovs([blw])\b", mn + " " + instruction.text)
            is_copy = bool(string and (mn.startswith("rep") or mn.startswith("movs")))
            if is_copy:
                src, dst = state.get("%esi"), state.get("%edi")
                result.add("obligation", function, site, "string cursor updates/implicit aliases after copy are not modeled")
                if src is None:
                    result.add("obligation", function, site, "string copy source receiver unresolved")
                if root(src, region) and (own or src.kind.startswith("receiver:")):
                    count = state.get("%ecx") if mn.startswith("rep") else Value("constant", 1)
                    size = count.number * {"b": 1, "w": 2, "l": 4}[string[1]] if count and count.kind == "constant" else None
                    if size is None or src.kind == "object range" or any(i.mnemonic == "std" for i in body):
                        result.add("obligation", function, site, "unbounded/direction-unknown string copy on range receiver")
                    elif region.overlaps(src.number, size):
                        result.add("copy", function, site, "string copy source +0x%x size 0x%x destination %s" % (src.number, size, dst))
                        # Inspect only the transferred bytes corresponding to R.
                        lo, hi = max(src.number, region.offset), min(src.number + size, region.offset + region.size)
                        adjusted = Value(dst.kind, dst.number + lo - src.number) if dst else None
                        self.destination(body, states, site, adjusted, hi - lo, result, function)
            for event in by_site[site]:
                if event["kind"] != "load" or is_copy:
                    continue
                off, w = event.get("offset"), event.get("width")
                if off is None or w is None or event.get("indexed"):
                    result.add("obligation", function, site, "indexed/unbounded receiver read: " + event.get("operand", ""))
                elif region.overlaps(off, w):
                    same_root = [dict(e, kind="store") if e["kind"] == "receiver store" else e
                                 for e in events if e.get("receiver_root") == event.get("receiver_root")]
                    root_cache = proof_cache.setdefault(event.get("receiver_root"), {})
                    dominated = local_write_dominates(body, same_root, event, root_cache)
                    stores = ["0x%x" % e["address"] for e in same_root if e["kind"] == "store" and
                              e.get("offset") is not None and e.get("width") and not e.get("indexed") and
                              e["offset"] < off + w and off < e["offset"] + e["width"]]
                    result.add("reader after write" if dominated else "reader before write", function, site,
                               "read +0x%x width %d; local covering-write candidates %s" % (off, w, ";".join(stores) or "none"))
                    following = next_instruction.get(site)
                    if (mn.startswith("mov") and len(ops) == 2 and ops[1] in (*REGISTERS, *VECTOR_REGISTERS) and
                            following and following.mnemonic.startswith("mov") and len(following.operands) == 2 and
                            following.operands[0] == ops[1] and width(following.mnemonic) == w and
                            following.operands[1] not in (*REGISTERS, *ALIASES, *VECTOR_REGISTERS)):
                        dst = address(following.operands[1], states.get(following.address, {}))
                        result.add("copy", function, site, "memberwise lane source +0x%x width %d destination %s at 0x%x" %
                                   (off, w, dst, following.address))
                        lo, hi = max(off, region.offset), min(off + w, region.offset + region.size)
                        adjusted = Value(dst.kind, dst.number + lo - off) if dst else None
                        self.destination(body, states, following.address, adjusted, hi - lo, result, function)
            # Unknown read addresses cannot establish the absence of a consumer.
            for operand in read_operands(instruction):
                if not memory(operand):
                    continue
                ptr = address(operand, state)
                if ptr is None:
                    result.add("obligation", function, site, "read receiver/width unresolved: " + operand)
            if mn == "leal" and ops:
                ptr = address(ops[0], state)
                if root(ptr, region) and region.overlaps(ptr.number, 1) and (own or ptr.kind.startswith("receiver:")):
                    result.add("address", function, site, "member address +0x%x into %s; uses scanned in entry/callees" % (ptr.number, ops[-1]))
                ref = memory(ops[0])
                if ref and ref[2] and root(state.get(ref[1]), region):
                    result.add("obligation", function, site, "indexed member address/array extent unresolved: " + ops[0])
            # Stored/returned member addresses escape local register attribution.
            if mn.startswith("mov") and len(ops) == 2 and ops[1] not in (*REGISTERS, *ALIASES, *VECTOR_REGISTERS):
                ptr, dst = value(ops[0], state), address(ops[1], state)
                if root(ptr, region) and (own or ptr.kind.startswith("receiver:")) and (dst is None or dst.kind != "stack"):
                    result.add("obligation", function, site, "object/member pointer stored outside local stack: " + ops[1])
            if not mn.startswith(("mov", "lea", "push", "pop", "call", "ret", "j", "cmp", "test", "add", "sub", "inc", "dec")):
                if any(root(value(op, state), region) for op in ops):
                    result.add("obligation", function, site, "pointer transformation/escape semantics unresolved: " + instruction.text)
            if mn.startswith("ret") and root(state.get("%eax"), region):
                result.add("obligation", function, site, "object/member pointer returned; caller attribution required")
            if not mn.startswith("call"):
                continue
            sp = state.get("%esp")
            args = {key[1] - sp.number: val for key, val in state.items()
                    if isinstance(key, tuple) and key[0] == "stack" and val is not None and
                    sp and sp.kind == "stack" and key[1] >= sp.number}
            name = copy_name(self.image, instruction)
            if name:
                src, dst, count = args.get(4), args.get(0), args.get(8)
                if root(src, region) and (own or src.kind.startswith("receiver:")):
                    if not count or count.kind != "constant" or count.number < 0 or src.kind == "object range":
                        result.add("obligation", function, site, name + " size is unbounded")
                    elif region.overlaps(src.number, count.number):
                        result.add("copy", function, site, "%s source +0x%x size 0x%x destination %s" % (name, src.number, count.number, dst))
                        lo, hi = max(src.number, region.offset), min(src.number + count.number, region.offset + region.size)
                        adjusted = Value(dst.kind, dst.number + lo - src.number) if dst else None
                        self.destination(body, states, site, adjusted, hi - lo, result, function)
                elif src is None:
                    result.add("obligation", function, site, name + " source receiver unresolved")
            else:
                pointers = {off: ptr for off, ptr in args.items() if root(ptr, region) and
                            (own or ptr.kind.startswith("receiver:"))}
                if self.abi == "msvc" and root(state.get("%ecx"), region) and own:
                    pointers[-4] = state["%ecx"]
                callee_name = (self.image.name(instruction.target) if self.image and instruction.target is not None else "") or instruction.text
                for off, ptr in sorted(pointers.items()):
                    result.add("address argument", function, site, "%s receives object+0x%x at argument byte %d" % (callee_name, ptr.number, off))
                if pointers and depth and self.image and instruction.target is not None:
                    try:
                        child = self.image.instructions(instruction.target)
                    except ValueError:
                        child = []
                    if child:
                        if any(i.mnemonic.startswith("ret") and i.operands for i in child):
                            result.add("obligation", function, site,
                                       "callee-popped argument words are not modeled in caller provenance: " + callee_name)
                        seed = {("stack", 4): None, "%ecx": None}
                        for off, ptr in pointers.items():
                            # Keep receiver roots: equal offsets on distinct
                            # objects cannot establish a covering write.
                            seed["%ecx" if off == -4 else ("stack", off + 4)] = ptr
                        result.merge(self.function(child, region, entry_state=seed, depth=0))
                    else:
                        result.add("obligation", function, site, "callee instructions unavailable: " + callee_name)
                else:
                    result.add("obligation", function, site, ("pointer follow depth exhausted: " if pointers else
                               "unattributed call may reach object through an alias: ") + callee_name)
            if self.abi == "msvc":
                result.add("obligation", function, site, "MSVC callee stack cleanup/hidden-result convention not established")
        return result


def scope(name):
    return name.split("(", 1)[0].rsplit("::", 1)[0]


def typed_arguments(symbol, owners, bases):
    """Discover pointer/reference arguments while preceding i386 widths are known.

    This is receiver discovery only. Unknown aggregates stop the walk; hidden
    results and static-member conventions still require instruction evidence.
    """
    text = symbol["demangled"]
    if "(" not in text:
        return {}
    arguments = text.split("(", 1)[1].rsplit(")", 1)[0]
    # Commas inside templates/function types need full type/ABI evidence.
    if "<" in arguments or "(" in arguments:
        return {}
    offset, result = 8, {}
    for argument in arguments.split(","):
        argument = argument.strip()
        if not argument or argument == "void":
            continue
        if argument.endswith(("*", "&")):
            cls = re.sub(r"\bconst\b|\bvolatile\b|[*&]", "", argument).strip()
            if cls in owners or set(primary_ancestors(cls, bases)) & owners:
                result[offset] = cls
            offset += 4
        elif argument in ("bool", "char", "short", "int", "unsigned int", "unsigned char", "unsigned short", "long", "unsigned long", "float"):
            offset += 4
        elif argument in ("double", "long long", "unsigned long long"):
            offset += 8
        else:
            break
    return result


def open_queries(path):
    with path.open() as stream:
        return [row for row in csv.DictReader(stream) if row["decision"] == "c"]


def query_key(row):
    fields = ("class", "constructor", "member", "offset", "width", "reader", "read")
    return hashlib.sha256("\0".join(row[f] for f in fields).encode()).hexdigest()[:16]


def csv_text(rows, fields):
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def shared_evidence(findings):
    """Store identical observations once, retaining every query that uses them."""
    by_fact = collections.defaultdict(set)
    fields = ("image", "kind", "function", "site", "detail")
    for row in findings:
        by_fact[tuple(row[f] for f in fields)].add(row["query"])
    return [dict(zip(fields, fact), queries=";".join(sorted(queries)))
            for fact, queries in sorted(by_fact.items())]


def windows_coverage(queries, client_path, dedicated_path, root_dir=ROOT):
    """Record available identities separately from absent Windows range proofs.

    The accepted client name map establishes function identities. The legacy
    server column supplies dedicated *candidates*, not verified identities or
    extents. Neither source establishes a member's Windows byte range. Refuse
    that seam explicitly instead of applying Linux offsets to Windows objects.
    """
    with (root_dir / "docs/tracks/client/names.csv").open() as stream:
        names = list(csv.DictReader(stream))
    with (root_dir / "docs/tracks/client/ledger.csv").open() as stream:
        twins = {r["address"].lower(): r["server"] for r in csv.DictReader(stream) if r["server"]}
    owners = {r["class"] for r in queries}
    accepted, candidates = collections.defaultdict(set), collections.defaultdict(set)
    for row in names:
        cls = scope(row["symbol"])
        if row["image"] != "BF2.exe" or cls not in owners:
            continue
        accepted[cls].add(int(row["address"], 16))
        if row["address"].lower() in twins:
            candidates[cls].add(int(twins[row["address"].lower()], 16))
    summaries, evidence, coverage = [], [], []
    for label, path, entries in (("BF2.exe", client_path, accepted),
                                  ("bf2_w32ded.exe", dedicated_path, candidates)):
        data = path.read_bytes()
        if data[:2] != b"MZ":
            raise ValueError("expected original Windows x86 PE32")
        pe = struct.unpack_from("<I", data, 0x3c)[0]
        if (data[pe:pe + 4] != b"PE\0\0" or struct.unpack_from("<H", data, pe + 4)[0] != 0x14c or
                struct.unpack_from("<H", data, pe + 24)[0] != 0x10b):
            raise ValueError("expected original Windows x86 PE32")
        digest = hashlib.sha256(data).hexdigest()
        for cls in sorted(owners):
            coverage.append(dict(image=label, image_sha256=digest, class_name=cls,
                                 mapped_entries=";".join("0x%08x" % a for a in sorted(entries[cls])),
                                 identity=("accepted client name map" if label == "BF2.exe" else
                                           "legacy server-pair candidates; dedicated identities unverified"),
                                 missing="member byte ranges; image-bound complete function extents; receiver closure"))
        for row in queries:
            key = query_key(row)
            detail = ("Windows member byte range is not established for %s::%s (ELF %s width %s); "
                      "%d %s entries listed in constructor-consumer-images.csv; "
                      "function identity alone supplies neither a layout nor a reader/copy proof" %
                      (row["class"], row["member"], row["offset"] or "unmapped", row["width"] or "unmapped",
                       len(entries[row["class"]]), "accepted" if label == "BF2.exe" else "candidate"))
            summaries.append(dict(query=key, image=label, class_name=row["class"], member=row["member"],
                                  offset="", width="", verdict="obligation", readers_before_write=0,
                                  readers_after_write=0, addresses=0, copies=0, obligations=1))
            evidence.append(dict(query=key, image=label, kind="obligation", function="", site="", detail=detail))
    return summaries, evidence, coverage


def generate(image, queries):
    """Apply the entry audit without promoting incomplete receiver inventories."""
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("consumer audit requires the recorded BF2 1.50 x86 ELF")
    image.name = functools.lru_cache(maxsize=None)(image.name)
    tables = [ROOT / "docs/tracks/bf2" / name for name in ("template-defaults.csv", "instance-defaults.csv")]
    receivers, bases = template_receivers(image, tables, with_bases=True)
    owners = {row["class"] for row in queries}
    scopes = (owners | {cls for cls in bases if set(primary_ancestors(cls, bases)) & owners} |
              {base for owner in owners for base in primary_ancestors(owner, bases)})
    # Pointed-to template consumers may have an entirely different method owner.
    argument_roots = {(s["address"], s["demangled"]): typed_arguments(s, owners, bases)
                      for s in image.symbols if s["function"]}
    selected, contexts = [], set()
    for symbol in image.symbols:
        if not symbol["function"]:
            continue
        cls = scope(symbol["demangled"])
        args = argument_roots[symbol["address"], symbol["demangled"]]
        context = symbol["address"], cls, tuple(sorted(args.items()))
        if (cls in scopes or set(receivers.get(cls, {}).values()) & owners or args) and context not in contexts:
            selected.append(symbol)
            contexts.add(context)
    load_listing(image, {s["address"] for s in selected})
    analyzer = ConsumerAnalyzer(image)
    mapped = collections.defaultdict(list)
    for symbol in selected:
        cls = scope(symbol["demangled"])
        arguments = set(argument_roots[symbol["address"], symbol["demangled"]].values())
        arguments |= {base for arg in list(arguments) for base in primary_ancestors(arg, bases)}
        ancestors = {owner for owner in owners if cls in primary_ancestors(owner, bases)}
        for owner in {cls, *primary_ancestors(cls, bases), *receivers.get(cls, {}).values(), *arguments, *ancestors} & owners:
            mapped[owner].append(symbol)
    regions = collections.defaultdict(set)
    for row in queries:
        if row["offset"] and row["width"]:
            regions[row["class"]].add(Region(row["class"], int(row["offset"], 16), int(row["width"])))
    cache = {region: Result() for group in regions.values() for region in group}
    for owner, group in sorted(regions.items()):
        print("%s: %d ranges in %d attributed entries" % (owner, len(group), len(mapped[owner])), flush=True)
        for symbol in sorted(mapped[owner], key=lambda s: s["address"]):
            cls = scope(symbol["demangled"])
            body = image.instructions(symbol["address"])
            own = cls == owner or owner in primary_ancestors(cls, bases) or cls in primary_ancestors(owner, bases)
            members = {off: owner if owner in primary_ancestors(target, bases) else target
                       for off, target in receivers.get(cls, {}).items()}
            arguments = {off: owner if owner in primary_ancestors(target, bases) else target
                         for off, target in argument_roots[symbol["address"], symbol["demangled"]].items()}
            this_word = reader_this_word(image, symbol["address"], body)
            prepared = analyzer.snapshots(body, receiver_members=members, receiver_arguments=arguments, this_word=this_word)
            for region in sorted(group, key=lambda r: (r.offset, r.size)):
                cache[region].merge(analyzer.function(body, region, own=own, prepared=prepared))
        for region in group:
            cache[region].add("obligation", 0, 0,
                             "whole-image receiver closure missing: erased/returned pointers, secondary/virtual bases, "
                             "array element identities and methods outside %d attributed entries; "
                             "allocation-to-entry ordering not proved" % len(mapped[owner]))
    summaries, findings = [], []
    for row in queries:
        key = query_key(row)
        result = Result()
        if not row["offset"] or not row["width"]:
            result.add("obligation", 0, 0, "original ELF member range is not mapped; " + row["elf_evidence"])
        else:
            region = Region(row["class"], int(row["offset"], 16), int(row["width"]))
            result.merge(cache[region])
        counts = collections.Counter(f.kind for f in set(result.findings))
        summaries.append(dict(query=key, image="bf2", class_name=row["class"], member=row["member"],
                              offset=row["offset"], width=row["width"], verdict=result.verdict(),
                              readers_before_write=counts["reader before write"], readers_after_write=counts["reader after write"],
                              addresses=counts["address"] + counts["address argument"], copies=counts["copy"], obligations=counts["obligation"]))
        for finding in sorted(set(result.findings)):
            findings.append(dict(query=key, image="bf2", kind=finding.kind,
                                 function="0x%08x" % finding.function if finding.function else "",
                                 site="0x%08x" % finding.site if finding.site else "", detail=finding.detail))
    return summaries, findings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, required=True)
    parser.add_argument("--client-image", type=Path, required=True)
    parser.add_argument("--dedicated-image", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    directory = ROOT / "docs/tracks/bf2"
    queries = open_queries(directory / "constructor-lifecycle-inspections.csv")
    summaries, findings = generate(Image(args.binary), queries)
    windows, windows_findings, images = windows_coverage(queries, args.client_image, args.dedicated_image)
    summaries.extend(windows)
    findings.extend(windows_findings)
    outputs = {
        "constructor-consumers.csv": csv_text(summaries, ("query", "image", "class_name", "member", "offset", "width", "verdict",
                                  "readers_before_write", "readers_after_write", "addresses", "copies", "obligations")),
        "constructor-consumer-evidence.csv": csv_text(shared_evidence(findings), ("queries", "image", "kind", "function", "site", "detail")),
        "constructor-consumer-images.csv": csv_text(images, ("image", "image_sha256", "class_name", "mapped_entries", "identity", "missing")),
    }
    for name, text in outputs.items():
        path = directory / name
        if args.check:
            if not path.exists() or path.read_text() != text:
                raise SystemExit(name + " is stale")
        else:
            path.write_text(text)
    print("%d questions in three images; %s" % (len(queries), dict(collections.Counter(row["verdict"] for row in summaries))))


if __name__ == "__main__":
    main()
