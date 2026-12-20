#!/usr/bin/env python3
"""Inventory direct member reads not covered by an attributed constructor write.

[CHOSEN, not recovered] audit tooling. This is a candidate inventory, not a
lifetime proof: a caller, base constructor, indirect helper or initialization
method can write before a method runs. Only original i386 offsets already named
in the constructor comparison tables are mapped. Missing offsets stay visible.
"""

import argparse
import collections
import csv
import functools
import hashlib
import io
from pathlib import Path
import re
import subprocess
import sys

from constructor_defaults import ELF_SHA256, ROOT, STORE_KINDS, classes, priority, header_members, source
from constructor_stores import Image, extract, parse_listing
from constructor_ranges import bounded_events


FIELDS = ("class", "constructor", "member", "offset", "width", "reader", "read",
          "local_dominating_write", "constructor_calls", "writers", "status", "source")

# Pinned ELF interface entries 08307150/08307210/08116560 have no direct calls.
# Their incoming references are exclusively primary-vtable words:
# 73 for the first two, 70 for getNetworkable, including
# IObject's own abstract table. The 72 concrete classes have 144 constructor
# variants, all reaching Object's +2c/+40/+4c stores at 08307DE4/DC1/DD6.
# These are table-relative offsets (the Itanium header occupies eight bytes).
INTERFACE_READERS = {0x8307150: 0x15c, 0x8307210: 0xd4, 0x8116560: 0xe0}

# CollisionMeshTemplate's allocation calls C1(CollisionMeshTemplate*) at
# ELF 0839976F, BF2.exe 006FC22D (also 0061D008), dedicated PE 006B02DD.
# The typed constructors write +0C/+10/+14/+18/+1C/+20 at ELF 0839DEA4..BD
# and 0839DEF4..0D, client 006E9E09..1D, dedicated 006C06D9..ED.
# Neither ELF default constructor (0839DC60/0839DD70) has an incoming code
# transfer or address reference outside its one .symtab entry. The dedicated
# default 006C0630 likewise has no incoming transfer/address word; the client
# emits only the typed constructor and deleting destructor for this vtable.
# Neither PE has an export directory; the ELF defaults are not dynamic symbols.
# These unused overloads do not construct receivers of the inventoried methods.
# Pin both the image and the complete constructor set; any change retains every
# overload rather than extending this allocation proof to an unknown path.
ALLOCATION_CONSTRUCTORS = {
    "dice::hfe::world::CollisionMesh":
        ({0x839dc60, 0x839dd70, 0x839de80, 0x839ded0}, {0x839de80, 0x839ded0}),
}

# Each listing loads this from ebp+0xc, the result buffer from ebp+8, and
# returns with ret $4. These are observed ELF calling sequences, not a rule
# inferred from a method name or a return type absent from its mangling.
SRET_RECEIVERS = {
    0x81bee70: ("_ZN4dice3hfe5world12SupplyObject12getArmorInfoEv", 0x81bee79, "%edx", 0x81beec3),
    0x839e5d0: ("_ZNK4dice3hfe5world13CollisionMesh14getPathAndNameEv", 0x839e5d9, "%eax", 0x839e603),
    0x816f740: ("_ZN4dice3hfe5world12ControlPoint7getNameEv", 0x816f749, "%eax", 0x816f76c),
}


def reader_this_word(image, address, instructions):
    """Select only an instruction-attested hidden-result receiver convention."""
    if address not in SRET_RECEIVERS:
        return 4
    name, load, register, end = SRET_RECEIVERS[address]
    if (hashlib.sha256(image.data).hexdigest() != ELF_SHA256
            or image.name(address, mangled=True) != name):
        raise ValueError("unverified hidden-result receiver")
    by_address = {i.address: i for i in instructions}
    first, last = by_address.get(load), by_address.get(end)
    if not (first and first.mnemonic == "movl" and first.operands == ("0xc(%ebp)", register)
            and last and last.mnemonic == "retl" and last.operands in (("$0x4",), ("$4",))):
        raise ValueError("hidden-result receiver instructions changed")
    return 8


def table_rows(path):
    with path.open() as stream:
        yield from csv.DictReader(stream)


def is_constructor(symbol):
    return bool(re.search(r"C[123]E", symbol["name"]))


def primary_ancestors(cls, bases):
    result = []
    while cls in bases and bases[cls] not in result:
        cls = bases[cls]
        result.append(cls)
    return result


def template_receivers(image, tables, with_bases=False):
    """Trace declared template pointers, inheriting primary-base member offsets.

    This mapping is a candidate-discovery aid; its offsets still need the same
    binary checks as the constructor tables. No native sizeof value is used.
    """
    paths = set((ROOT / "Code/BF2/Game/Objects").rglob("*.h"))
    for table in tables:
        for row in table_rows(table):
            if row["source"]:
                path = ROOT / row["source"].rsplit(":", 1)[0]
                if path.suffix == ".h":
                    paths.add(path)
    members, parent_names, virtual_primary = {}, {}, set()
    for path in sorted(paths):
        raw = path.read_text(encoding="utf-8-sig", errors="replace")
        declared = header_members(raw, qualified=True, all_records=True)
        code, _ = source.blank_code(raw)
        for cls, fields in declared.items():
            members[cls] = fields
            short = cls.rsplit("::", 1)[-1]
            match = re.search(r"\b(?:class|struct)\s+" + re.escape(short) + r"\s*:\s*([^;{}]+)\{", code)
            if match:
                if re.search(r"\bvirtual\b", source.split_top(match[1], ",")[0]):
                    virtual_primary.add(cls)
                parent_names[cls] = [re.sub(r"\b(?:public|protected|private|virtual)\b", "", p).strip()
                                     for p in source.split_top(match[1], ",")]

    def resolve(name, cls):
        name = re.sub(r"\bconst\b", "", name).strip().rstrip("*").strip()
        if name in members:
            return name
        relative = cls.rsplit("::", 1)[0] + "::" + name
        if relative in members:
            return relative
        candidates = [c for c in members if c.endswith("::" + name)]
        return candidates[0] if len(candidates) == 1 else None

    parents = {cls: [p for p in (resolve(n, cls) for n in names) if p] for cls, names in parent_names.items()}
    primary = {cls: resolve(names[0], cls) for cls, names in parent_names.items()
               if names and cls not in virtual_primary and resolve(names[0], cls)}

    def derives(child, parent, active=()):
        return child == parent or (child not in active and any(derives(p, parent, active + (child,)) for p in parents.get(child, [])))

    def roots(cls, active=()):
        if cls in active:
            return {}
        base = primary.get(cls)
        result = roots(base, active + (cls,)) if base else {}
        for field in members.get(cls, []):
            if field["offset"] is None or not field["type"].endswith("*") or field["array"]:
                continue
            target = resolve(field["type"], cls)
            if target and target.endswith(("Template", "TemplateBase")):
                result[field["offset"]] = target
        return result

    specific = {}
    for symbol in image.symbols:
        if symbol["function"] and re.search(r"C[12]E", symbol["name"]):
            match = re.fullmatch(r"(.+)::\w+\(([\w:]+Template(?:Base)?) const\*\)", symbol["demangled"])
            if match:
                specific[match[1]] = match[2]
    result = {}
    for cls in members:
        result[cls] = {off: specific[cls] if cls in specific and derives(specific[cls], target) else target
                       for off, target in roots(cls).items()}
    return (result, primary) if with_bases else result


def load_listing(image, addresses):
    """Read a fresh complete listing from the same verified image, once."""
    process = subprocess.Popen(["objdump", *image.objdump_options, "-d", image.path],
                               stdout=subprocess.PIPE, text=True)
    address, lines = None, []
    for line in process.stdout:
        head = re.match(r"^([0-9a-f]+) <.+>:$", line.strip())
        if head:
            if address is not None:
                image.cache[address] = parse_listing("".join(lines))
            address, lines = int(head[1], 16), []
            if address not in addresses:
                address = None
        elif address is not None:
            lines.append(line)
    if address is not None:
        image.cache[address] = parse_listing("".join(lines))
    if process.wait():
        raise ValueError("objdump failed")


def local_write_dominates(instructions, events, read, cache=None):
    """Require writes covering every read byte on every path to the instruction."""
    if read.get("indexed") or read.get("offset") is None or not read.get("width"):
        return False
    if any(i.mnemonic.startswith("j") and i.target is None for i in instructions):
        return False  # an unresolved jump table can introduce another path
    key = read["offset"], read["width"]
    if cache is not None and key in cache:
        return cache[key].get(read["address"], False)
    indexes = {i.address: n for n, i in enumerate(instructions)}
    edges = []
    for n, instruction in enumerate(instructions):
        successors = [n + 1] if n + 1 < len(instructions) else []
        if instruction.mnemonic.startswith("ret") or instruction.mnemonic in ("ud2", "hlt"):
            successors = []
        elif instruction.mnemonic.startswith("j"):
            successors = ([indexes[instruction.target]] if instruction.target in indexes else []) + (
                [] if instruction.mnemonic in ("jmp", "jmpl") else successors)
        edges.append(successors)
    writes = collections.defaultdict(int)
    for event in events:
        if (event["kind"] == "store" and event.get("offset") is not None
                and event.get("width") and not event.get("indexed")):
            for byte in range(read["width"]):
                if event["offset"] <= read["offset"] + byte < event["offset"] + event["width"]:
                    writes[indexes[event["address"]]] |= 1 << byte
    incoming, todo = {0: 0}, collections.deque([0])
    while todo:
        n = todo.popleft()
        outgoing = incoming[n] | writes[n]
        for child in edges[n]:
            merged = outgoing if child not in incoming else outgoing & incoming[child]
            if child not in incoming or incoming[child] != merged:
                incoming[child] = merged
                todo.append(child)
    result = {instructions[n].address: bits == (1 << read["width"]) - 1 for n, bits in incoming.items()}
    if cache is not None:
        cache[key] = result
    return result.get(read["address"], False)


def candidate_rows(cls, symbol, fields, ctor_events, methods, contexts=None):
    """Keep candidates even when an unexpanded constructor call may initialize them."""
    calls = sorted({e["callee"] for e in ctor_events if e["kind"] in ("call", "tail call")})
    local_proofs = collections.defaultdict(dict)
    result = []
    for field in fields:
        off = field["offset"]
        if off is None:
            result.append(dict(zip(FIELDS, (cls, "0x%08x" % symbol["address"], field["member"], "", "", "", "", "", "", "",
                                           "member offset not established; consumers cannot be mapped", field["source"]))))
            continue
        writer_names = sorted({"%s@0x%08x" % (s["demangled"], e["address"])
                               for s, _, events in methods for e in events
                               if e["kind"] == "store" and e.get("offset") == off})
        found = False
        for method, instructions, events in methods:
            # The declaring interface may have an empty constructor. Reads in
            # a derived method use that class's complete constructor chain,
            # including adjusted secondary bases and later derived stores.
            chains = contexts(method) if contexts else [(symbol, ctor_events)]
            method_writes = [[e for e in effects if e["kind"] in STORE_KINDS]
                             for _, effects in chains]
            method_calls = sorted({e["callee"] for _, effects in chains for e in effects
                                   if e["kind"] in ("call", "tail call")})
            constructor_addresses = "; ".join("0x%08x" % s["address"] for s, _ in chains)
            for read in events:
                read_offset = read.get("offset")
                if read["kind"] != "load" or read_offset is None:
                    continue
                width = read["width"]
                opaque = field.get("opaque_end")
                if not (off <= read_offset < opaque if opaque else read_offset == off):
                    continue
                # Only a fully covering, nonindexed store rules this candidate
                # out. Partial stores and uncertain fills are not a proof.
                def covers(event):
                    if event.get("conditional"):
                        return False
                    if event.get("range_start") is not None:
                        start, end, stride = event["range_start"], event["range_end"], event["range_stride"]
                        return (start <= read_offset and read_offset + width <= end and
                                (stride <= event["width"] or (read_offset - start) % stride + width <= event["width"]))
                    return (event.get("offset") is not None and event.get("width")
                            and not event.get("indexed") and not event.get("loop")
                            and event["offset"] <= read_offset and read_offset + width <= event["offset"] + event["width"])
                initialized = bool(method_writes) and all(any(covers(e) for e in chain)
                                                         for chain in method_writes)
                if initialized and not opaque:
                    continue
                found = True
                dominated = local_write_dominates(instructions, events, read, local_proofs[method["address"]])
                result.append(dict(zip(FIELDS, (cls, constructor_addresses, field["member"], "0x%x" % read_offset, width,
                                               method["demangled"], "0x%08x" % read["address"], str(dominated).lower(),
                                               "; ".join(method_calls), "; ".join(writer_names),
                                               "constructor write covers read; opaque consumer requires inspection" if initialized else
                                               "local write precedes read; lifecycle callers still require inspection" if dominated else
                                               "constructor write not established; first-read lifecycle requires inspection", field["source"]))))
        if field.get("opaque_end") and not found:
            result.append(dict(zip(FIELDS, (cls, "0x%08x" % symbol["address"], field["member"], "0x%x" % off,
                                           field["opaque_end"] - off, "", "", "", "; ".join(calls), "; ".join(writer_names),
                                           "no mapped opaque consumer; aliases and block copies require inspection", field["source"]))))
    return result


def reader_contexts(image, cls, fallback, bases, cache, factories=None):
    """Select all constructor variants of the method's proven receiver class.

    Fields inherited through a nonvirtual primary base have the same offsets.
    Other consumer roots (notably template pointers) keep their own constructor.
    Direct calls inside each chain supply secondary-base adjustments; declaration
    order alone never supplies an offset or an initialization proof.
    """
    constructors = collections.defaultdict(dict)
    for symbol in image.symbols:
        if symbol["function"] and is_constructor(symbol):
            owner = symbol["demangled"].split("(", 1)[0].rsplit("::", 1)[0]
            constructors[owner][symbol["address"]] = symbol
    for owner, (complete, allocated) in ALLOCATION_CONSTRUCTORS.items():
        if (set(constructors.get(owner, {})) == complete and hasattr(image, "data")
                and hashlib.sha256(image.data).hexdigest() == ELF_SHA256):
            constructors[owner] = {a: s for a, s in constructors[owner].items() if a in allocated}

    def contexts(method):
        owner = method["demangled"].split("(", 1)[0].rsplit("::", 1)[0]
        if owner == cls == "dice::hfe::world::IObject" and method["address"] in INTERFACE_READERS:
            slot = INTERFACE_READERS[method["address"]]
            receivers = []
            for table in getattr(image, "vtables", []):
                if table["size"] < slot + 4 or image.constant(table["address"] + slot, 4) != method["address"]:
                    continue
                concrete = table["demangled"].removeprefix("vtable for ")
                if concrete == cls:
                    continue  # the abstract interface is never an allocation receiver
                if image.constant(table["address"], 4) != 0 or not constructors.get(concrete):
                    return fallback
                receivers.extend(constructors[concrete].values())
            if receivers:
                return [(symbol, constructor_effects(image, symbol["address"], cache=cache))
                        for symbol in sorted(receivers, key=lambda s: s["address"])]
            return fallback
        if owner != cls and cls not in primary_ancestors(owner, bases):
            return fallback
        variants = constructors.get(owner, {})
        if not variants and owner in (factories or {}):
            return factories[owner]
        if not variants and owner == cls:
            return fallback  # a symbol-proven inlined factory constructor
        # An absent concrete constructor cannot prove an inherited write.
        return [(symbol, constructor_effects(image, address, cache=cache))
                for address, symbol in sorted(variants.items())]

    return contexts


def constructor_effects(image, address, depth=4, cache=None, active=(), factory=False):
    """Follow direct object receivers; keep unresolved/recursive calls as boundaries.

    Writes remain conditional when either the call or callee store is conditional.
    This proves only that the constructor writes, never the value at first use.
    """
    cache = {} if cache is None else cache
    if not hasattr(image, "constructor_targets"):
        image.constructor_targets = {s["address"] for s in getattr(image, "symbols", [])
                                     if s["function"] and is_constructor(s)}
    key = address, depth, factory
    if key in cache:
        return cache[key]
    if address in active:
        return []
    try:
        # Use the same receiver-discovery policy as the consumer scan. A local
        # output buffer must not hide a subsequent reload of the formal this
        # argument or its saved copy. This inventory never establishes a value.
        events = bounded_events(image, address, extract(image.instructions(address), image,
                                                       immutable_receiver=True, factory=factory))
    except ValueError:
        return []
    result = []
    for call in events:
        result.append(call)
        # SGI's basic_string<char> is one original i386 representation pointer.
        # Its named C-string constructor establishes that representation on return;
        # the PLT has no body in this ELF. This establishes initialization only,
        # never a literal pointer or an empty-string value. Assign/unknown calls,
        # indirect calls and unproved receivers cannot supply this summary.
        if (call["kind"] == "call" and call.get("offset") is not None
                and call.get("target") is not None
                and re.fullmatch(r"0x[0-9a-f]+ <_ZNSsC[12]EPKcRKSaIcE@plt>", call["callee"])):
            result.append(dict(call, kind="member store", width=4, value=None,
                               value_kind="named SGI string constructor", indexed=False))
        if depth:
            if (call["kind"] not in ("call", "tail call") or call.get("target") is None
                    or call.get("offset") is None):
                continue
            # A constructor chain can contain more than four base subobjects.
            # Bound ordinary helper expansion, not the symbol-attested base /
            # member constructors themselves; cycles still stop at active.
            child_depth = depth if call["target"] in image.constructor_targets else depth - 1
            for child in constructor_effects(image, call["target"], child_depth, cache, active + (address,)):
                if child["kind"] not in STORE_KINDS + ("call", "tail call"):
                    continue
                expanded = dict(child, kind="member store" if child["kind"] in STORE_KINDS else child["kind"],
                                   offset=call["offset"] + child["offset"] if child.get("offset") is not None else None,
                                   conditional=call["conditional"] or child["conditional"],
                                   loop=call["loop"] or child["loop"])
                if child.get("range_start") is not None:
                    expanded.update(range_start=child["range_start"] + call["offset"], range_end=child["range_end"] + call["offset"])
                result.append(expanded)
    cache[key] = result
    return result


def generate(image, tables):
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("member read inventory requires the recorded BF2 1.50 x86 ELF")
    image.name = functools.lru_cache(maxsize=None)(image.name)
    groups = collections.defaultdict(dict)
    for table in tables:
        for row in table_rows(table):
            if row["member"] and row["constructor"] and row["source"]:
                key = row["class"], int(row["constructor"], 16)
                # Keep array components and inherited mapped members distinct.
                groups[key][row["member"]] = dict(member=row["member"],
                                                   offset=int(row["offset"], 16) if row["offset"] else None,
                                                   source=row["source"])
    # Preserve full opaque extents, including interior loads that cannot be
    # found by matching only the declaration's first byte. Constructor-written
    # opaque ranges also need their consumers inspected.
    opaque_table = ROOT / "docs/tracks/bf2/constructor-opaque-ranges.csv"
    for row in table_rows(opaque_table):
        if row["constructor"] and row["range_start"] and row["range_end"]:
            key = row["class_name"], int(row["constructor"], 16)
            groups[key][row["member"]] = dict(member=row["member"], offset=int(row["range_start"], 16),
                                               opaque_end=int(row["range_end"], 16), source=row["source"])
    scopes = {cls for cls, _ in groups}
    receivers, bases = template_receivers(image, tables, with_bases=True)
    # A leaf with no own fields still consumes its primary base's fields, e.g.
    # Engine::handleUpdate reads EngineBase +1f4 and ExplosivesFireComp reads
    # FireComp +34. Primary nonvirtual bases retain object-relative offset zero.
    scopes |= {cls for cls in bases if set(primary_ancestors(cls, bases)) & scopes}
    selected = [s for s in image.symbols if s["function"] and
                s["demangled"].split("(", 1)[0].rsplit("::", 1)[0] in scopes]
    load_listing(image, {s["address"] for s in selected} | {address for _, address in groups})
    methods = collections.defaultdict(list)
    seen = set()
    for symbol in selected:
        if not symbol["function"] or symbol["address"] in seen:
            continue
        scope = symbol["demangled"].split("(", 1)[0].rsplit("::", 1)[0]
        constructor_reader = is_constructor(symbol)
        seen.add(symbol["address"])
        body = image.instructions(symbol["address"])
        argument = re.fullmatch(r".+::\w+\(([\w:]+Template(?:Base)?) const\*\)", symbol["demangled"]) if constructor_reader else None
        events = extract(body, include_reads=True, receiver_members=receivers.get(scope, {}), immutable_receiver=True,
                         receiver_arguments={8: argument[1]} if argument else None,
                         this_word=reader_this_word(image, symbol["address"], body))
        own = (symbol, body, [e for e in events if "receiver_class" not in e])
        # A constructor's final store set cannot prove that its own earlier
        # reads were initialized. Here constructors contribute only consumers
        # of other, already-constructed template objects, never own-field reads.
        if not constructor_reader:
            methods[scope].append(own)
            for base in primary_ancestors(scope, bases):
                methods[base].append(own)
        external = collections.defaultdict(list)
        for event in events:
            if "receiver_class" in event:
                external[event["receiver_class"], event["receiver_root"]].append(
                    dict(event, kind="store" if event["kind"] == "receiver store" else event["kind"]))
        for (receiver, _), effects in external.items():
            methods[receiver].append((symbol, body, effects))
    rows = []
    effect_cache = {}
    factory_symbols = {cls: s for cls, s in classes(image).items() if s.get("factory")}
    factory_chains = {cls: [(s, constructor_effects(image, s["address"], cache=effect_cache, factory=True))]
                      for cls, s in factory_symbols.items()}
    factories = {s["address"] for s in factory_symbols.values()}
    for n, ((cls, address), fields) in enumerate(sorted(groups.items(), key=lambda item: (priority(item[0][0]), item[0][1])), 1):
        symbol = dict(address=address)
        events = constructor_effects(image, address, cache=effect_cache, factory=address in factories)
        contexts = reader_contexts(image, cls, [(symbol, events)], bases, effect_cache, factory_chains)
        rows.extend(candidate_rows(cls, symbol, fields.values(), events, methods[cls], contexts))
        if n % 10 == 0:
            print("%d constructor bodies scanned; %d read/offset candidates" % (n, len(rows)), file=sys.stderr, flush=True)
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, FIELDS, lineterminator="\n")
    writer.writeheader()
    # Each mapped overload can ask the same all-constructor receiver question.
    # Retain that evidence once; different offsets, members, sources or constructor
    # sets remain separate. This does not discharge any lifetime obligation.
    writer.writerows({tuple(row[field] for field in FIELDS): row for row in rows}.values())
    return stream.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "docs/tracks/bf2/constructor-read-candidates.csv")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    tables = [ROOT / "docs/tracks/bf2" / name for name in ("template-defaults.csv", "instance-defaults.csv")]
    text = generate(Image(args.binary), tables)
    if args.check:
        if not args.output.exists() or args.output.read_text() != text:
            raise SystemExit("constructor read inventory is stale")
        print("constructor read inventory is current")
    else:
        args.output.write_text(text)


if __name__ == "__main__":
    main()
