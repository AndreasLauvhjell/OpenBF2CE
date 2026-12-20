#!/usr/bin/env python3
"""Conservative must-write analysis for the original i386 member-read inventory.

[CHOSEN, not recovered] audit tooling. Unknown calls and unresolved aliases may
read any byte. A proof covers only the mapped receiver and inspected entry;
unproved engine lifecycle ordering is never supplied by method names.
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

from constructor_defaults import ELF_SHA256, ROOT
from constructor_reads import is_constructor, load_listing, primary_ancestors, template_receivers, reader_this_word
from constructor_stores import Image, extract, graph, memory


@dataclasses.dataclass(frozen=True)
class Effect:
    needs: int
    writes: int
    reached: bool = True


def supported(instruction):
    """Refuse instructions whose implicit integer clobbers are not modelled."""
    name = instruction.mnemonic
    has_memory = any(memory(op) for op in instruction.operands)
    if name.startswith("mov") and name not in (
            "movl", "movw", "movb", "movzbl", "movzwl", "movsbl", "movswl", "movss", "movsd",
            "movq", "movd", "movaps", "movups", "movapd", "movupd", "movdqa", "movdqu",
            "movsb", "movsw", "movsl"):
        return False
    if has_memory and ((name.endswith(("ps", "pd", "sd")) and not name.startswith("mov"))
                       or name.startswith("pxor")
                       or (name.startswith("f") and name.endswith("l") and not name.startswith(("fld", "fst")))):
        return False  # the general extractor does not establish these memory widths
    if name.startswith(("fxsave", "fxrstor", "fldenv", "frstor", "fnsave", "fsave", "fstenv", "fnstenv", "fbld")):
        return False
    if name.startswith("imul") and len(instruction.operands) < 2:
        return False
    if name.startswith("pop") and instruction.operands == ("%esp",):
        return False
    return bool(re.match(r"^(?:mov|lea|pushl$|popl$|leave|ret|call|j|loop|f|nop|lock$|"
                         r"rep(?:z|nz|e|ne)?$|stos|xor|pxor|or|and|add|sub|adc|sbb|cmp|test|"
                         r"inc|dec|neg|not|shl|shr|sal|sar|rol|ror|rcl|rcr|bsf|bsr|bt|"
                         r"set|cmov|xchg|xadd|imul|cld$|std$|clc$|stc$|emms$)", name))


def read_operands(instruction):
    """Overestimate memory reads, including instructions the extractor omits."""
    name = instruction.mnemonic
    if name.startswith(("lea", "fst", "fist", "fbst", "fnst", "nop", "set", "stos", "pop")):
        return ()
    if name.startswith("mov"):
        return instruction.operands[:1]
    return instruction.operands


def byte_mask(event, offset, width, writing=False):
    if event.get("indexed") or event.get("offset") is None or not event.get("width"):
        return 0 if writing else (1 << width) - 1
    return sum(1 << n for n in range(width)
               if event["offset"] <= offset + n < event["offset"] + event["width"])


def flow(instructions, events, offset, width, call_effect, stop=None, refuse_early=False):
    """Summarize reads-before-writes and writes on every returning/target path.

    Calls are summarized at their exact CFG position, before subsequent stores.
    Joins intersect written bytes. The first loop iteration starts unwritten.
    A missing jump target, unknown alias or unanalysed call requires every byte.
    """
    full = (1 << width) - 1
    if not instructions or any(not supported(i) for i in instructions):
        return Effect(full, 0, False)
    indexes = {i.address: n for n, i in enumerate(instructions)}
    if stop is not None and stop not in indexes:
        return Effect(full, 0, False)
    at = collections.defaultdict(list)
    for event in events:
        at[event["address"]].append(event)
    edges, requirements, stores, calls = [], [], [], {}
    for n, instruction in enumerate(instructions):
        name, address = instruction.mnemonic, instruction.address
        effects = at[address]
        required, written = 0, 0
        for event in effects:
            if event["kind"] == "load":
                required |= byte_mask(event, offset, width)
            elif event["kind"] == "store":
                written |= byte_mask(event, offset, width, writing=True)
        # Proven reads of other receiver members do not alias this member.
        # An unrecognised non-stack memory operand might do so. Never credit a
        # store through an unknown register as an initialization of this object.
        known = {e.get("operand") for e in effects if e["kind"] in ("load", "nonmember load")}
        for operand in read_operands(instruction):
            reference = memory(operand)
            if reference and reference[1] not in ("%esp", "%ebp") and operand not in known:
                required |= full
        string_read = re.search(r"\bmovs[blw]\b", name + " " + instruction.text)
        if string_read:
            # The extractor's implicit source event identifies only the first
            # lane. It does not bound the remaining range of a block copy.
            required |= full
        following = [n + 1] if n + 1 < len(instructions) else []
        if name.startswith("ret"):
            following = []
        elif name.startswith("call"):
            calls[n] = next((e for e in effects if e["kind"] == "call"), None)
        elif name.startswith("j") or name.startswith("loop"):
            target = indexes.get(instruction.target)
            if target is None:
                # Tail calls and computed dispatch remain explicit boundaries.
                required |= full
                following = [] if name in ("jmp", "jmpl") else following
            else:
                following = [target] + ([] if name in ("jmp", "jmpl") else following)
        elif name in ("ud2", "hlt", "int", "int3"):
            required |= full
            following = []
        if address == stop:
            # The target's own read matters, its following store cannot dominate it.
            written, following = 0, []
        edges.append(following)
        requirements.append(required)
        stores.append(written)
    incoming, todo = {0: 0}, collections.deque([0])
    needs = 0
    while todo:
        n = todo.popleft()
        required, written = requirements[n], stores[n]
        if n in calls and incoming[n] != full:
            effect = call_effect(calls[n], offset, width)
            required |= effect.needs
            written |= effect.writes
        needs |= required & ~incoming[n]
        if needs and refuse_early:
            # A possible read already prevents a proof from unwritten entry.
            # Forgetting later writes is conservative for every caller and
            # avoids exploring unrelated deep call trees after that boundary.
            return Effect(full, 0)
        outgoing = incoming[n] | written
        for child in edges[n]:
            merged = outgoing if child not in incoming else outgoing & incoming[child]
            if child not in incoming or merged != incoming[child]:
                incoming[child] = merged
                todo.append(child)
    if stop is not None:
        target = indexes[stop]
        return Effect(needs, incoming.get(target, 0), target in incoming)
    exits = [incoming[n] | stores[n] for n in incoming
             if instructions[n].mnemonic.startswith("ret")]
    guaranteed = full
    for bits in exits:
        guaranteed &= bits
    return Effect(needs, guaranteed if exits else 0, bool(exits))


class Analyzer:
    def __init__(self, image, depth=6, refuse_early=True):
        self.image, self.depth, self.refuse_early = image, depth, refuse_early
        # Repeated zero/literal stores otherwise scan every data symbol to
        # decorate an audit event. No image or instruction is changed.
        if not getattr(image, "lifecycle_names_cached", False):
            image.name = functools.lru_cache(maxsize=None)(image.name)
            image.lifecycle_names_cached = True
        self.effects, self.bodies = {}, {}
        self.independent, self.returns = {}, {}

    def leaf(self, address):
        """Prove a call-free function reads only stack/static memory.

        This does not credit any writes to the caller's member. A literal
        return into an image data section can also establish a static alias.
        """
        if address in self.independent:
            return self.independent[address]
        self.independent[address] = False
        try:
            body = self.image.instructions(address)
        except ValueError:
            return False
        if not body or any(not supported(i) or i.mnemonic.startswith(("call", "loop", "rep")) or
                           (i.mnemonic.startswith("j") and i.target not in {x.address for x in body})
                           for i in body):
            return False
        events = extract(body, self.image, include_reads=True, audit_provenance=True)
        by_address = collections.defaultdict(set)
        independent_writes = {(e["address"], e["operand"]) for e in events
                              if e["kind"] == "nonmember store" and
                              (e["destination"] == "absolute" or e["destination_offset"] < 0)}
        for event in events:
            if event["kind"] == "load":
                return False
            if event["kind"] in ("store", "unattributed store", "nonmember store") and (
                    event["address"], event.get("operand")) not in independent_writes:
                return False  # it could overwrite a caller's saved receiver
            if event["kind"] == "nonmember load":
                by_address[event["address"]].add(event["operand"])
        for instruction in body:
            if instruction.mnemonic.startswith(("int", "ud2", "hlt")):
                return False
            if any(memory(op) and op not in by_address[instruction.address]
                   for op in read_operands(instruction)):
                return False
        self.independent[address] = True
        returned = [e.get("value") for e in events if e["kind"] == "return constant"]
        if returned and None not in returned and len(set(returned)) == 1:
            value = returned[0]
            if any(s["flags"] & 2 and not s["flags"] & 4 and
                   s["address"] <= value < s["address"] + s["size"]
                   for s in getattr(self.image, "sections", [])):
                self.returns[address] = value
        return True

    def body(self, address):
        if address not in self.bodies:
            instructions = self.image.instructions(address)
            for instruction in instructions:
                if instruction.mnemonic.startswith("call") and instruction.target is not None:
                    self.leaf(instruction.target)
            self.bodies[address] = instructions, extract(
                instructions, self.image, include_reads=True,
                audit_provenance=True, call_returns=self.returns,
                this_word=reader_this_word(self.image, address, instructions))
        return self.bodies[address]

    def effect(self, address, offset, width, depth=None, active=(), stop=None):
        depth = self.depth if depth is None else depth
        full = (1 << width) - 1
        key = address, offset, width, depth, stop
        if address in active:
            return Effect(full, 0, False)
        if key in self.effects:
            return self.effects[key]
        try:
            instructions, events = self.body(address)
        except ValueError:
            return Effect(full, 0, False)

        def callee(call, member_offset, member_width):
            if (not depth or not call or call.get("offset") is None
                    or call.get("target") is None):
                return Effect(full, 0, False)
            return self.effect(call["target"], member_offset - call["offset"], member_width,
                               depth - 1, active + (address,))

        def call_or_leaf(call, member_offset, member_width):
            if (call and call.get("offset") is None and call.get("target") is not None
                    and self.leaf(call["target"])):
                return Effect(0, 0)
            return callee(call, member_offset, member_width)

        # Calls without an attributed receiver still need a leaf proof. Supply
        # their direct target; all other unknown calls require every byte.
        call_addresses = {e["address"] for e in events if e["kind"] == "call"}
        events = events + [dict(kind="call", address=i.address, target=i.target, offset=None)
                           for i in instructions if i.mnemonic.startswith("call") and i.address not in call_addresses]
        result = flow(instructions, events, offset, width, call_or_leaf, stop, refuse_early=self.refuse_early)
        # Recursion boundaries require every byte and contribute no writes.
        # Caching that overestimate can only retain additional candidates.
        self.effects[key] = result
        return result


def scope(symbol):
    return symbol["demangled"].split("(", 1)[0].rsplit("::", 1)[0]


def assess(image, rows):
    """Use every constructor overload of the reader's concrete source class.

    No init, reset, activation or message call is assumed to precede a read.
    Constructor calls and their stores must pass the same analysis as methods.
    A base-interface constructor alone cannot establish its derived storage.
    """
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("lifecycle analysis requires the recorded BF2 1.50 x86 ELF")
    constructors = collections.defaultdict(list)
    for symbol in image.symbols:
        if symbol["function"] and is_constructor(symbol):
            constructors[scope(symbol)].append(symbol["address"])
    constructors = {cls: sorted(set(addresses)) for cls, addresses in constructors.items()}
    reader_names = {row["reader"] for row in rows}
    _, bases = template_receivers(image, [], with_bases=True)
    reader_classes = {name.split("(", 1)[0].rsplit("::", 1)[0] for name in reader_names if name}
    selected = {s["address"] for s in image.symbols if s["function"] and
                (s["demangled"] in reader_names or (is_constructor(s) and scope(s) in reader_classes))}
    load_listing(image, selected)
    analyzer = Analyzer(image)
    proofs, remaining = [], []
    for n, row in enumerate(rows, 1):
        if n % 100 == 0:
            print("%d rows assessed; %d proofs" % (n, len(proofs)), flush=True)
        proof = ""
        if row["read"] and row["offset"] and row["local_dominating_write"] in ("true", "false"):
            offset, width, read = int(row["offset"], 16), int(row["width"]), int(row["read"], 16)
            if width > 32:
                remaining.append(row)
                continue
            symbols = [s for s in image.symbols if s["function"] and s["demangled"] == row["reader"]]
            if len({s["address"] for s in symbols}) == 1:
                symbol = symbols[0]
                # A template consumer has a different receiver. Do not apply the
                # consuming instance's stores to the pointed-to template.
                owner = scope(symbol)
                if owner == row["class"] or row["class"] in primary_ancestors(owner, bases):
                    effect = analyzer.effect(symbol["address"], offset, width, stop=read)
                    full = (1 << width) - 1
                    _, method_events = analyzer.body(symbol["address"])
                    mapped = any(e["kind"] == "load" and e["address"] == read and
                                 e.get("offset") == offset and e.get("width") == width and
                                 not e.get("indexed") for e in method_events)
                    if not mapped:
                        remaining.append(row)
                        continue
                    if effect.reached and not effect.needs and effect.writes == full:
                        proof = "entry stores dominate read and all earlier possible reads"
                    elif constructors.get(owner):
                        effects = [analyzer.effect(ctor, offset, width) for ctor in constructors[owner]]
                        if all(e.reached and not e.needs and e.writes == full for e in effects):
                            proof = "all reader-class constructor overloads write before any possible read: " + "; ".join(
                                "0x%08x" % a for a in constructors[owner])
        if proof:
            proofs.append(dict(row, proof=proof))
        else:
            remaining.append(row)
    return remaining, proofs, analyzer


def entrypoints(image, rows, analyzer):
    """Emit observed lifecycle entry points and direct receiver-call ordering.

    Entries without a proven incoming call retain 'order not established'. A
    call's instruction address establishes its position only in its own CFG.
    """
    classes = {row["class"] for row in rows}
    result, seen = [], set()
    for symbol in sorted(image.symbols, key=lambda s: (scope(s), s["address"])):
        if not symbol["function"] or scope(symbol) not in classes:
            continue
        leaf = symbol["demangled"].split("(", 1)[0].rsplit("::", 1)[-1]
        stage = "constructor" if is_constructor(symbol) else leaf
        if stage not in ("constructor", "createObject", "createComponent", "init", "initComponents",
                         "initComponent", "postInit", "handleMessage", "handleUpdate", "initOnLaunch", "enter"):
            continue
        if (scope(symbol), symbol["address"]) in seen:
            continue
        seen.add((scope(symbol), symbol["address"]))
        result.append(dict(class_name=scope(symbol), stage=stage, entry="0x%08x" % symbol["address"],
                           caller="", call="", target="", receiver_offset="", ordering="order not established"))
        # This inventory describes the entry point, independently of which
        # proof queries happened to populate the analyzer's strict body cache.
        # Whole-image listings can include alignment after a symbol's extent;
        # use the ELF's own extent with either instruction-cache representation.
        instructions = image.instructions(symbol["address"])
        if symbol.get("size"):
            instructions = [i for i in instructions
                            if symbol["address"] <= i.address < symbol["address"] + symbol["size"]]
        events = extract(instructions, image, immutable_receiver=True)
        _, always, _ = graph(instructions)
        calls = {e["address"]: e for e in events if e["kind"] in ("call", "tail call")}
        addresses = {i.address for i in instructions}
        for n, instruction in enumerate(instructions):
            if not (instruction.mnemonic.startswith("call") or
                    (instruction.mnemonic in ("jmp", "jmpl") and instruction.target not in addresses)):
                continue
            event = calls.get(instruction.address, {})
            target = instruction.target
            result.append(dict(class_name=scope(symbol), stage=stage, entry="0x%08x" % symbol["address"],
                               caller=symbol["demangled"], call="0x%08x" % instruction.address,
                               target="" if target is None else "0x%08x" % target,
                               receiver_offset="" if event.get("offset") is None else hex(event["offset"]),
                               ordering=("unconditional" if n in always else "conditional") +
                               (" receiver call: " if event.get("offset") is not None else " unknown receiver: ") +
                               ((image.name(target) or instruction.text) if target is not None else instruction.text)))
    # C1/C2 aliases may share an entry address and the same mangled body.
    return list({tuple(row.values()): row for row in result}.values())


def csv_text(rows, fields):
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def family_summary(rows, remaining, proofs):
    before = collections.Counter(row["class"] for row in rows)
    after = collections.Counter(row["class"] for row in remaining)
    dominated = collections.Counter(row["class"] for row in proofs)
    return [dict(class_name=cls, candidates=count, dominated_by_tool=dominated[cls],
                 remaining=after[cls],
                 remaining_reads=sum(row["class"] == cls and bool(row["read"]) for row in remaining),
                 missing_offsets=sum(row["class"] == cls and not row["offset"] for row in remaining))
            for cls, count in sorted(before.items(), key=lambda item: (-after[item[0]], item[0]))]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    directory = ROOT / "docs/tracks/bf2"
    with (directory / "constructor-read-candidates.csv").open() as stream:
        reader = csv.DictReader(stream)
        fields, rows = reader.fieldnames, list(reader)
    image = Image(args.binary)
    remaining, proofs, analyzer = assess(image, rows)
    outputs = {
        "constructor-lifecycle-candidates.csv": csv_text(remaining, fields),
        "constructor-lifecycle-proofs.csv": csv_text(proofs, fields + ["proof"]),
        "constructor-lifecycle-entrypoints.csv": csv_text(entrypoints(image, rows, analyzer),
            ("class_name", "stage", "entry", "caller", "call", "target", "receiver_offset", "ordering")),
        "constructor-lifecycle-summary.csv": csv_text(family_summary(rows, remaining, proofs),
            ("class_name", "candidates", "dominated_by_tool", "remaining", "remaining_reads", "missing_offsets")),
    }
    for name, text in outputs.items():
        path = directory / name
        if args.check:
            if not path.exists() or path.read_text() != text:
                raise SystemExit(name + " is stale")
        else:
            path.write_text(text)
    print("candidates: %d before, %d dominated, %d remaining" % (len(rows), len(proofs), len(remaining)))
    for cls, count in collections.Counter(row["class"] for row in remaining).most_common(20):
        print("%4d %s" % (count, cls))


if __name__ == "__main__":
    main()
