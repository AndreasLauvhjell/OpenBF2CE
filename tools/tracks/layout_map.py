#!/usr/bin/env python3
"""Measure linker-order name evidence, independently of the production name map.

[CHOSEN, not recovered] offline analysis policy. Standard library only; images
and established tables are read-only. No size or name similarity is used.
Feature exports use ExportFunctions.java and ExportNameMap.java's TSV contracts.
--binary overrides BF2_LINUX_SERVER_DIR/bin/ia-32/bf2. --client-image and
--dedicated-image override the images in BF2_RETAIL_GAME_DIR. --functions is
required: it identifies the original client function list independently of the
feature export and has no checkout-specific default.
"""

import argparse
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
import csv
from dataclasses import dataclass, replace
import hashlib
import io
import json
from pathlib import Path
import random
import re
import struct
import sys
from input_paths import require_input
import console_bindings as console


ROOT = Path(__file__).resolve().parents[2]
CLIENT, DED, LINUX = "BF2.exe", "Bf2_w32ded.exe", "bf2"
SUBDIRS = {CLIENT: "BF2exe", DED: "Bf2_w32ded", LINUX: "bf2"}
NAME_FIELDS = "image,address,symbol,elf_address,evidence,via".split(",")
SEED, TRIALS = 150, 5
FINAL = {"done", "chosen", "generated", "library", "stop"}
# Attested ConsoleObjectBase order; GCC has two destructor entries, MSVC one.
SLOTS = ("~ConsoleClass getObject getObjectName getFunctionName getType getAccess "
         "getCategory getReturnType getArgType getMinNoArgs getMaxNoArgs isActive "
         "hasRange getRange getRangeAsString getDeltaAsString hasReturnValue isDynamic "
         "isSetGet hasBundledType getTypeDescription execute isObjectActive "
         "executeObjectMethod getReturnValueAsString setArgFromString objectHasRange "
         "getObjectRange getObjectDeltaAsString getObjectRangeAsString checkObjectRange "
         "objectHasBundledType getObjectTypeDescription").split()


def hx(a):
    return f"0x{a:08X}"


def read_table(path, required, delimiter=","):
    with Path(path).open(encoding="utf-8", newline="") as f:
        reader = csv.DictReader(f, delimiter=delimiter)
        fields = reader.fieldnames or []
        if len(fields) != len(set(fields)) or not set(required) <= set(fields):
            raise ValueError(f"{path}: missing or duplicate columns")
        rows = list(reader)
    if any(None in r or None in r.values() for r in rows):
        raise ValueError(f"{path}: malformed row")
    return rows


def csv_text(fields, rows):
    out = io.StringIO(newline="")
    writer = csv.DictWriter(out, fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return out.getvalue()


class Elf:
    """ELF32 symbols retain binding and local FILE identity without a demangler."""

    def __init__(self, path):
        self.data = d = Path(path).read_bytes()
        if d[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", d, 18)[0] != 3:
            raise ValueError("expected Linux ia-32 ELF")
        start = struct.unpack_from("<I", d, 32)[0]
        stride, count = struct.unpack_from("<HH", d, 46)
        self.sections = [struct.unpack_from("<10I", d, start + stride * i) for i in range(count)]
        self.symbols, self.files = defaultdict(list), []
        for section in self.sections:
            if section[1] != 2:
                continue
            names = self.sections[section[6]]
            strings = d[names[4]:names[4] + names[5]]
            current = None
            for pos in range(section[4], section[4] + section[5], section[9]):
                name, address, size, info, _, shndx = struct.unpack_from("<IIIBBH", d, pos)
                end = strings.find(b"\0", name)
                label = strings[name:end].decode("utf-8", "replace")
                if info & 15 == 4:
                    current = len(self.files)
                    self.files.append(label)
                if info & 15 == 2 and shndx:
                    self.symbols[address].append((label, info >> 4, current if info >> 4 == 0 else None))

    def word(self, address):
        for s in self.sections:
            if s[1] != 8 and s[3] <= address and address + 4 <= s[3] + s[5]:
                return struct.unpack_from("<I", self.data, s[4] + address - s[3])[0]
        return None


@dataclass(frozen=True)
class Function:
    address: int
    tu: str = ""
    category: str = "ordinary"


@dataclass(frozen=True, order=True)
class Prediction:
    address: int
    elf: int
    length: int
    left: int
    right: int
    tu: str
    # In the dedicated route address is the dedicated entry until transfer.
    windows: int = 0


@dataclass
class Model:
    functions: dict
    linux: dict
    anchors: dict
    conflicts: set
    calls: dict
    strings: dict
    barriers: set
    transfer: dict
    truth: dict


def monotonicity(pairs):
    """Strict order only: folded/equal ELF entries are not monotone."""
    values = [e for _, e in sorted(pairs)]
    if len(values) < 2:
        return "insufficient"
    if all(a < b for a, b in zip(values, values[1:])):
        return "forward"
    if all(a > b for a, b in zip(values, values[1:])):
        return "reverse"
    return "mixed"


def exclusion(function, linux, anchors):
    """The same three categories on both sides; unknown PE weak status stays unknown."""
    if function.category != "ordinary":
        return function.category
    e = anchors.get(function.address)
    return linux[e].category if e in linux else "ordinary"


def tu_metrics(anchors, linux):
    groups = defaultdict(list)
    for p, e in sorted(anchors.items()):
        f = linux.get(e)
        if f and f.category == "ordinary" and f.tu:
            groups[f.tu].append((p, e))
    return {tu: monotonicity(pairs) for tu, pairs in groups.items() if len(pairs) >= 4}, groups


def string_veto(p, e, strings):
    """False means abstain; missing extraction is never an empty reference set."""
    return p in strings[0] and e in strings[1] and strings[0][p] == strings[1][e]


def call_veto(p, e, calls, anchors):
    if p not in calls[0] or e not in calls[1]:
        return False
    visible = set(anchors.values())
    pc = {anchors[a] for a in calls[0][p] if a in anchors}
    ec = set(calls[1][e]) & visible
    return pc == ec


def resolve(predictions, established):
    groups = defaultdict(list)
    for p in predictions:
        groups[p.address].append(p)
    return {a: min(ps) for a, ps in groups.items()
            if len({p.elf for p in ps}) == 1
            and (a not in established or established[a] == ps[0].elf)}


def infer_once(model, anchors, strings=False, calls=False, diagnostics=None):
    """Bracket only globally adjacent anchors of a TU passing all-anchor order."""
    stats = Counter()
    excluded = {a for a, f in model.functions.items()
                if exclusion(f, model.linux, anchors) != "ordinary"}
    pe = sorted(set(model.functions) - excluded)
    elf = sorted(a for a, f in model.linux.items() if f.category == "ordinary")
    usable = {p: e for p, e in anchors.items() if p not in excluded
              and e in model.linux and model.linux[e].category == "ordinary"}
    eligible, _ = tu_metrics(usable, model.linux)
    # Every remaining established identity is a boundary, including unknown TU.
    panchors = sorted(usable)
    eanchors = sorted(set(usable.values()))
    proposals = []
    for left, right in zip(panchors, panchors[1:]):
        le, re_ = usable[left], usable[right]
        tu = model.linux[le].tu
        if not tu or tu != model.linux[re_].tu:
            stats["different-tu"] += 1
            continue
        stats["same-tu-neighbours"] += 1
        direction = eligible.get(tu, "insufficient")
        if direction not in ("forward", "reverse"):
            stats["order-" + direction] += 1
            continue
        lo, hi = sorted((le, re_))
        if bisect_left(eanchors, hi) - bisect_right(eanchors, lo):
            stats["elf-anchor-between"] += 1
            continue
        pp = pe[bisect_right(pe, left):bisect_left(pe, right)]
        ee = elf[bisect_right(elf, lo):bisect_left(elf, hi)]
        diagnostic = dict(tu=tu, left=hx(left), right=hx(right), elf_left=hx(le), elf_right=hx(re_),
                          windows_count=len(pp), linux_count=len(ee), delta=len(pp) - len(ee),
                          windows_entries=";".join(hx(p) for p in pp),
                          linux_entries=";".join(hx(e) for e in ee))
        reason = ("barrier" if any(left < b < right for b in model.barriers | model.conflicts)
                  else "count" if len(pp) != len(ee)
                  else "foreign-tu" if any(model.linux[e].tu != tu for e in ee) else "equal")
        if diagnostics is not None:
            diagnostics.append(dict(rule=reason, **diagnostic))
        if reason == "barrier":
            stats["unestablished-entry-or-conflict"] += 1
            continue
        if len(pp) != len(ee):
            stats["count-mismatch"] += 1
            stats["windows-more" if len(pp) > len(ee) else "linux-more"] += 1
            stats["count-delta:" + str(len(pp) - len(ee))] += 1
            if any(model.linux[e].tu != tu for e in ee):
                stats["mismatch-with-foreign-or-unknown-tu"] += 1
            continue
        if any(model.linux[e].tu != tu for e in ee):
            stats["foreign-or-unknown-tu"] += 1
            continue
        if direction == "reverse":
            ee.reverse()
        pairs = list(zip(pp, ee))
        if any(p in anchors and anchors[p] != e for p, e in pairs):
            stats["contradiction"] += 1
            continue
        stats["equal-count-intervals"] += 1
        stats["length:" + bucket(len(pp))] += 1
        for p, e in pairs:
            if strings and not string_veto(p, e, model.strings):
                stats["string-veto"] += 1
                continue
            if calls and not call_veto(p, e, model.calls, anchors):
                stats["call-veto"] += 1
                continue
            proposals.append(Prediction(p, e, len(pp), left, right, tu))
    return resolve(proposals, anchors), stats


def fixed_point(model, seeds, strings=False, calls=False):
    """Rebuild descendants when expanded call visibility revokes a proposal."""
    blocked = set()
    rounds = 0
    while True:
        anchors, accumulated = dict(seeds), {}
        active = replace(model, conflicts=model.conflicts | blocked)
        while True:
            proposals, _ = infer_once(active, anchors, strings, calls)
            accumulated.update({a: p for a, p in proposals.items() if a not in seeds})
            updated = {**seeds, **{a: p.elf for a, p in accumulated.items()}}
            rounds += 1
            invalid = {a for a, p in accumulated.items()
                       if calls and not call_veto(a, p.elf, model.calls, updated)}
            orders, _ = tu_metrics(updated, model.linux)
            invalid |= {a for a, p in accumulated.items() if orders.get(p.tu) == "mixed"}
            if invalid:
                blocked.update(invalid)
                break  # restart from original seeds; discard all descendants
            if updated == anchors:
                return accumulated, rounds
            anchors = updated


def bucket(length):
    return "0" if length == 0 else "1" if length == 1 else "2-4" if length <= 4 else "5-16" if length <= 16 else ">16"


def transfer(predictions, model):
    out = []
    for a, p in predictions.items():
        for client in sorted(model.transfer.get(a, ())):
            out.append(Prediction(client, p.elf, p.length, p.left, p.right, p.tu, a))
    return resolve(out, {})


def holdouts(models):
    # Identity grouping also masks dedicated counterparts, folded aliases and
    # independent overlapping evidence; no held-out answer can leak across images.
    identities = sorted({e for m in models.values() for e in m.anchors.values()})
    rng = random.Random(SEED)
    return [set(rng.sample(identities, len(identities) // 5)) for _ in range(TRIALS)]


def measure(model, withheld, route, strings, calls, iterate=False, errors=None):
    rows = []
    for trial, hidden in enumerate(withheld, 1):
        seeds = {a: e for a, e in model.anchors.items() if e not in hidden}
        # Unknown function/category/TU metadata at withheld keys must not survive.
        if iterate:
            predicted, rounds = fixed_point(model, seeds, strings, calls)
        else:
            predicted, _ = infer_once(model, seeds, strings, calls)
            rounds = 1
        if route == "dedicated":
            predicted = transfer(predicted, model)
        truth = model.truth
        if errors is not None:
            for p in predicted.values():
                if p.address not in truth or truth[p.address] not in hidden or p.elf == truth[p.address]:
                    continue
                windows = p.windows or p.address
                visible = set(seeds.values())
                errors.append(dict(route=route, trial=trial, address=hx(p.address), predicted=hx(p.elf),
                                   truth=hx(truth[p.address]), interval=p.length,
                                   pe_string_refs=len(model.strings[0].get(windows, ())),
                                   elf_string_refs=len(model.strings[1].get(p.elf, ())),
                                   pe_known_calls=len({seeds[a] for a in model.calls[0].get(windows, ()) if a in seeds}),
                                   elf_known_calls=len(set(model.calls[1].get(p.elf, ())) & visible)))
        for label in ("all", "1", "2-4", "5-16", ">16"):
            selected = [p for p in predicted.values() if label == "all" or bucket(p.length) == label]
            checked = [p for p in selected if p.address in truth and truth[p.address] in hidden]
            rows.append(dict(trial=trial, bucket=label, produced=len(selected), checked=len(checked),
                             agreeing=sum(p.elf == truth[p.address] for p in checked), rounds=rounds))
    return rows


def gate(rows):
    counts = [r for r in rows if r["bucket"] == "all"]
    checked, agreeing = sum(r["checked"] for r in counts), sum(r["agreeing"] for r in counts)
    return checked >= 200 and agreeing * 100 >= checked * 99


def unique_pairs(pairs):
    groups = defaultdict(set)
    for p, e in pairs:
        groups[p].add(e)
    return ({p: next(iter(es)) for p, es in groups.items() if len(es) == 1},
            {p for p, es in groups.items() if len(es) > 1})


def transfer_index(rows):
    out = defaultdict(set)
    for r in rows:
        if r["server"] and r["kind"] in ("same", "layout", "minor") and int(r["size"]) >= 16:
            out[int(r["server"], 16)].add(int(r["address"], 16))
    return dict(out)


def console_anchors(pe_rows, elf_rows, elf, linux):
    """Exact unique registrations and checked slots/sole direct bound targets."""
    by_name = defaultdict(list)
    for r in elf_rows:
        by_name[r["console_name"]].append(r)
    counts = Counter((r["image"], r["console_name"]) for r in pe_rows)
    symbols = defaultdict(set)
    for a, r in linux.items():
        for alias in {r["symbol"], *r["symbol"].split(" | ")}:
            symbols[alias].add(a)
    out = defaultdict(list)
    for r in pe_rows:
        matches = by_name[r["console_name"]]
        if counts[r["image"], r["console_name"]] != 1 or len(matches) != 1:
            continue
        lr = matches[0]
        vtable = int(lr["vtable"], 16)
        entries = [elf.word(vtable + 4 * n) for n in range(len(SLOTS) + 1)]
        labels = [linux.get(a, {}).get("symbol", "").replace("(anonymous namespace)", "{anonymous}")
                  .split("(", 1)[0].rsplit("::", 1)[-1]
                  for a in entries]
        if not (all(s.startswith("~ConsoleClass") for s in labels[:2]) and labels[2:] == SLOTS[1:]):
            raise ValueError(f"unsupported ELF console layout {hx(vtable)}")
        slots = [int(a, 16) for a in r["slots"].split(";")]
        if len(slots) != len(SLOTS):
            raise ValueError("unsupported PE console slot count")
        out[r["image"]].extend(zip(slots[1:], entries[2:]))
        targets = {int(a, 16) for k in ("direct_calls", "tail_calls") for a in r[k].split(";") if a}
        # A computed receiver could call a different member. Only literal
        # absolute memory operands count as noncomputed metadata in this export.
        computed = any(not re.fullmatch(r"\w+(?: ptr)? \[0x[0-9a-fA-F]+\]", op)
                       for op in r["indirect_calls"].split(";") if op)
        if (len(targets) == 1 and lr["target"] and lr["binary_calls"] == lr["target"]
                and len(symbols[lr["target"]]) == 1 and not computed):
            out[r["image"]].append((next(iter(targets)), next(iter(symbols[lr["target"]]))))
    return out


def load_features(directory, image):
    path = directory / SUBDIRS[image]
    meta = read_table(path / "image.tsv", ("image", "language", "base"), "\t")
    if len(meta) != 1 or meta[0]["image"] != image or meta[0]["language"] != "x86:LE:32:default":
        raise ValueError(f"{path}: expected x86 32-bit {image}")
    funcs = read_table(path / "functions.tsv", ("entry", "thunk", "name"), "\t")
    functions = {}
    for r in funcs:
        category = "thunk" if r["thunk"] == "1" else "ordinary"
        # Only explicit compiler symbols, never FUN names or body lengths.
        if r["name"].startswith(("__ehhandler$", "__unwindfunclet$", "__catch$", "??_G", "??_E")):
            category = "helper"
        functions[int(r["entry"], 16)] = Function(int(r["entry"], 16), category=category)
    calls = {}
    for filename in ("calls.tsv", "console-calls.tsv"):
        extra = path / filename
        if not extra.exists() and filename != "calls.tsv":
            continue
        for r in read_table(extra, ("entry", "callees"), "\t"):
            calls.setdefault(int(r["entry"], 16), {int(a, 16) for a in r["callees"].split(",") if a})
    strings = {a: set() for a in calls}
    for r in read_table(path / "strings.tsv", ("entry", "hash"), "\t"):
        if not re.fullmatch("[0-9a-f]{64}", r["hash"]):
            raise ValueError("invalid string digest")
        strings.setdefault(int(r["entry"], 16), set()).add(r["hash"])
    return functions, calls, strings


def load(root, export, binary, client_image, dedicated_image, function_list):
    elf = Elf(binary)
    ledger = read_table(root / "docs/tracks/bf2/ledger.csv", ("address", "symbol", "tu", "status"))
    linux_rows = {int(r["address"], 16): r for r in ledger}
    linux = {}
    for a, r in linux_rows.items():
        symbols = elf.symbols.get(a, [])
        category = "ordinary"
        if symbols and all(binding == 2 for _, binding, _ in symbols):
            category = "weak"
        if any(n.startswith(("_ZTh", "_ZTv", "__i686.get_pc_thunk")) for n, _, _ in symbols):
            category = "thunk"
        elif any(n.startswith(("_GLOBAL__I", "_GLOBAL__D", "__static_initialization_and_destruction_0"))
                 for n, _, _ in symbols):
            category = "helper"
        linux[a] = Function(a, r["tu"] if "|" not in r["tu"] else "", category)
    client = read_table(root / "docs/tracks/client/ledger.csv", ("address", "size", "symbol", "server", "kind"))
    names = read_table(root / "docs/tracks/client/names.csv", NAME_FIELDS)
    # The public console table contains locators, not decoded virtual slots.
    # Reconstruct those slots from the primary exports, as the name map does.
    pe_console = console.generate_rows(root, export, client_image.parent)
    elf_console = read_table(root / "docs/tracks/bf2/console-bindings.csv", ("console_name", "vtable", "target", "binary_calls"))
    seeds = console_anchors(pe_console, elf_console, elf, linux_rows)
    seeds[CLIENT] += [(int(r["address"], 16), int(r["elf_address"], 16)) for r in names if r["evidence"] != "layout"]
    symbol_addresses = defaultdict(set)
    for a, r in linux_rows.items():
        for symbol in {r["symbol"], *r["symbol"].split(" | ")}:
            symbol_addresses[symbol].add(a)
    seeds[CLIENT] += [(int(r["address"], 16), e) for r in client if r["symbol"]
                      for e in sorted(symbol_addresses[r["symbol"]])]
    client_known, client_conflicts = unique_pairs(seeds[CLIENT])
    transfers = transfer_index(client)
    for d, ps in sorted(transfers.items()):
        for p in sorted(ps):
            if p in client_known:
                seeds[DED].append((d, client_known[p]))
    features = {image: load_features(export, image) for image in SUBDIRS}
    original = read_table(function_list, ("entry", "thunk"), "\t")
    if not {int(r["entry"], 16) for r in original} <= set(features[CLIENT][0]):
        raise ValueError("client function export omits supplied original entries")
    models = {}
    for image, path in ((CLIENT, client_image), (DED, dedicated_image)):
        data = path.read_bytes()
        offset = struct.unpack_from("<I", data, 0x3c)[0]
        if data[:2] != b"MZ" or data[offset:offset + 4] != b"PE\0\0" or struct.unpack_from("<H", data, offset + 4)[0] != 0x14c:
            raise ValueError(f"{path}: expected x86 PE")
        funcs, calls, strings = features[image]
        anchors, conflicts = unique_pairs(seeds[image])
        missing = {int(r["address"], 16) for r in client} if image == CLIENT else set(transfers)
        models[image] = Model(funcs, linux, anchors, conflicts,
                              (calls, features[LINUX][1]), (strings, features[LINUX][2]),
                              missing - set(funcs), dict(transfers), client_known)
    models[CLIENT].conflicts |= client_conflicts
    facts = elf_facts(elf, linux_rows, linux)
    return models, client, linux_rows, facts


def elf_facts(elf, rows, linux):
    locals_by_file = defaultdict(list)
    for a, symbols in elf.symbols.items():
        for _, _, owner in symbols:
            if owner is not None:
                locals_by_file[owner].append(a)
    # Duplicate FILE basenames are deliberately separate ordinals here.
    spans = sorted((min(aa), max(aa), owner) for owner, aa in locals_by_file.items()
                   if elf.files[owner] not in {"crtstuff.c", "initfini.c", "init.c"})
    file_order = [owner for _, _, owner in spans]
    weak = {a for a, ss in elf.symbols.items() if all(b == 2 for _, b, _ in ss)} & set(rows)
    return dict(functions=len(rows), weak=len(weak), weak_blank_tu=sum(not rows[a]["tu"] for a in weak),
                weak_labelled_tu=sum(bool(rows[a]["tu"]) for a in weak),
                local_file_spans=len(spans), local_file_order_monotone=file_order == sorted(file_order),
                overlapping_local_spans=sum(b[0] <= a[1] for a, b in zip(spans, spans[1:])),
                categories=dict(sorted(Counter(f.category for f in linux.values()).items())))


def layout_facts(model):
    usable = {a: e for a, e in model.anchors.items()
              if exclusion(model.functions.get(a, Function(a)), model.linux, model.anchors) == "ordinary"}
    orders, groups = tu_metrics(usable, model.linux)
    sequence = [(a, model.linux[e].tu) for a, e in sorted(usable.items()) if e in model.linux]
    esequence = [(e, model.linux[e].tu) for e in sorted(set(usable.values())) if e in model.linux]
    rows = []
    for tu, order in sorted(orders.items()):
        aa = groups[tu]
        lo, hi = min(p for p, _ in aa), max(p for p, _ in aa)
        elo, ehi = min(e for _, e in aa), max(e for _, e in aa)
        foreign_pe = sum(other != tu for p, other in sequence if lo < p < hi)
        foreign_elf = sum(other != tu for e, other in esequence if elo < e < ehi)
        # Stronger than observed-anchor contiguity: every eligible ELF body in
        # the span must have the same single TU, not just its named anchors.
        all_foreign = sum(f.category == "ordinary" and f.tu != tu
                          for e, f in model.linux.items() if elo < e < ehi)
        rows.append(dict(tu=tu, anchors=len(aa), order=order, windows_foreign_anchors=foreign_pe,
                         linux_foreign_anchors=foreign_elf, linux_foreign_functions=all_foreign))
    return rows


def weak_placement(model, image):
    """Placement of identified weak bodies against ordinary TU spans, not guesses."""
    spans = defaultdict(list)
    pairs = model.anchors.items() if image != LINUX else ((a, a) for a in model.linux)
    pairs = list(pairs)
    for p, e in pairs:
        f = model.linux.get(e)
        if f and f.category == "ordinary" and f.tu:
            spans[f.tu].append(p)
    counts = Counter()
    for p, e in pairs:
        f = model.linux.get(e)
        if not f or f.category != "weak":
            continue
        counts["weak"] += 1
        if f.tu not in spans:
            counts["no-ordinary-span"] += 1
        elif min(spans[f.tu]) <= p <= max(spans[f.tu]):
            counts["inside-ordinary-span"] += 1
        else:
            counts["outside-ordinary-span"] += 1
    return dict(image=image, **counts)


def totals(rows, label="all"):
    selected = [r for r in rows if r["bucket"] == label]
    return tuple(sum(r[k] for r in selected) for k in ("produced", "checked", "agreeing"))


def percent(checked, agreeing):
    return f"{100 * agreeing / checked:.3f}%" if checked else "unmeasured"


def md_table(headers, rows):
    return ["| " + " | ".join(headers) + " |", "| " + " | ".join("---" for _ in headers) + " |",
            *["| " + " | ".join(str(c) for c in row) + " |" for row in rows], ""]


def generate(args):
    models, client, linux, facts = load(args.root, args.export, args.binary, args.client_image,
                                      args.dedicated_image, args.functions)
    withheld = holdouts(models)
    variants, measurements, candidates, details, intervals, errors = {}, [], [], [], [], []
    for route, image in (("client", CLIENT), ("dedicated", DED)):
        model = models[image]
        for strings, calls in ((False, False), (True, False), (False, True), (True, True)):
            variant = route + ("+strings" if strings else "") + ("+calls" if calls else "")
            wrong = []
            measured = measure(model, withheld, route, strings, calls, errors=wrong)
            admitted = gate(measured)
            # Iteration is performed only by an admitted variant. Each held-out
            # run starts with its original masked seeds, never full-data additions.
            if admitted:
                wrong = []
                final = measure(model, withheld, route, strings, calls, True, errors=wrong)
            else:
                final = measured
            admitted = admitted and gate(final)
            errors += [dict(variant=variant, **r) for r in wrong]
            diagnostic = []
            one, counts = infer_once(model, model.anchors, strings, calls, diagnostic)
            if not strings and not calls:
                intervals += [dict(image=image, **r) for r in diagnostic]
            predicted, rounds = fixed_point(model, model.anchors, strings, calls) if admitted else (one, 0)
            if route == "dedicated":
                predicted = transfer(predicted, model)
            variants[variant] = dict(initial=measured, final=final, admitted=admitted,
                                     rounds=rounds, counts=dict(sorted(counts.items())), pairs=predicted)
            for phase, rows in (("initial", measured), ("fixed-point" if admitted else "unchanged", final)):
                measurements += [dict(variant=variant, phase=phase, **r) for r in rows]
            for p in predicted.values():
                if p.address in models[CLIENT].anchors or p.address in models[CLIENT].conflicts:
                    continue
                candidates.append(dict(variant=variant, image=CLIENT, address=hx(p.address), elf_address=hx(p.elf),
                                       interval=p.length, left=hx(p.left), right=hx(p.right), windows=hx(p.windows or p.address),
                                       admitted=int(admitted)))
        details += [dict(image=image, **r) for r in layout_facts(model)]
    merged = defaultdict(list)
    for variant, result in variants.items():
        if result["admitted"]:
            for a, p in result["pairs"].items():
                if a not in models[CLIENT].anchors and a not in models[CLIENT].conflicts:
                    merged[a].append((variant, p))
    admitted = []
    client_rows = {int(r["address"], 16): r for r in client}
    for a, ps in sorted(merged.items()):
        if a not in client_rows or len({p.elf for _, p in ps}) != 1:
            continue
        e = ps[0][1].elf
        admitted.append(dict(zip(NAME_FIELDS, (CLIENT, hx(a), linux[e]["symbol"], hx(e), "layout",
                                               ";".join(sorted(v for v, _ in ps))))))
    kinds = Counter(client_rows[int(r["address"], 16)]["kind"] for r in admitted)
    source = Counter(client_rows[int(r["address"], 16)]["kind"] for r in admitted
                     if linux[int(r["elf_address"], 16)]["status"] in FINAL)
    placement = [weak_placement(models[CLIENT], LINUX)] + [weak_placement(m, im) for im, m in models.items()]
    summary = summary_text(args, models, facts, details, variants, kinds, source, withheld, placement, intervals, errors)
    metrics = {"seed": SEED, "trials": TRIALS, "facts": facts, "weak_placement": placement,
               "withheld": [[hx(e) for e in sorted(s)] for s in withheld],
               "variants": {v: {k: value for k, value in r.items() if k != "pairs"} for v, r in variants.items()}}
    return {args.output / "pairs.csv": csv_text(
                "variant,image,address,elf_address,interval,left,right,windows,admitted".split(","),
                sorted(candidates, key=lambda r: (r["variant"], r["address"], r["elf_address"]))),
            args.output / "admitted.csv": csv_text(NAME_FIELDS, admitted),
            args.output / "measurements.csv": csv_text(
                "variant,phase,trial,bucket,produced,checked,agreeing,rounds".split(","), measurements),
            args.output / "tu-metrics.csv": csv_text(
                "image,tu,anchors,order,windows_foreign_anchors,linux_foreign_anchors,linux_foreign_functions".split(","), details),
            args.output / "intervals.csv": csv_text(
                "image,rule,tu,left,right,elf_left,elf_right,windows_count,linux_count,delta,windows_entries,linux_entries".split(","), intervals),
            args.output / "holdout-errors.csv": csv_text(
                "variant,route,trial,address,predicted,truth,interval,pe_string_refs,elf_string_refs,pe_known_calls,elf_known_calls".split(","), errors),
            args.output / "metrics.json": json.dumps(metrics, sort_keys=True, indent=2) + "\n",
            args.summary: summary}


def summary_text(args, models, facts, details, variants, kinds, source, withheld, placement, intervals, errors):
    lines = ["# Linker layout evidence", "", "Generated by `python3 tools/tracks/layout_map.py`.", "",
             "Address order is a hypothesis tested against established identities, not a source-name or "
             "body-equivalence claim. No name/size similarity, literal image strings or inferred weak "
             "Windows classifications enter the method.", "", "## Observed layout", "",
             f"The Linux ia-32 ELF has {facts['functions']:,} ledger functions and {facts['weak']:,} "
             f"all-weak addresses. Of those, {facts['weak_blank_tu']:,} have blank TU labels and "
             f"{facts['weak_labelled_tu']:,} have later ledger TU labels; those labels do not turn weak "
             "bodies into FILE-owned text. Raw STB_WEAK binding takes precedence. Local FILE ordinals "
             f"give {facts['local_file_spans']:,} non-CRT spans; their address order agrees with FILE "
             f"order: {facts['local_file_order_monotone']}; adjacent span overlaps: "
             f"{facts['overlapping_local_spans']:,}.", "",
             "The GCC 3.3 and MSVC 7.1 linked images do not exhibit a universal shared function order. "
             "Linked address order cannot separate compiler emission from linker reordering. "
             "The original source listing and compiler switches are unavailable here, so absolute "
             "forward/reverse order relative to original source cannot be established from addresses. "
             "The measurable property is order relative to the named Linux functions. Strict forward "
             "and exact reverse order are tested separately. Weak/inline/template bodies are excluded "
             "using ELF binding and established PE counterparts. MSVC COMDAT origin cannot be recovered "
             "for anonymous PE functions from this stripped export. Unknown PE bodies remain candidates, "
             "rather than being guessed away to make counts equal.", ""]
    lines += md_table(["Image", "Identified non-thunk weak bodies", "Inside ordinary TU span",
                       "Outside ordinary TU span", "No ordinary TU span"],
                      [(r["image"], r["weak"], r.get("inside-ordinary-span", 0),
                        r.get("outside-ordinary-span", 0), r.get("no-ordinary-span", 0)) for r in placement])
    lines += ["Linux spans use every ordinary function with a single ledger TU; Windows spans use "
              "ordinary anchors only. Weak placement uses each weak body's independently established TU, "
              "where one exists. These are address-span tests, not section/COMDAT ownership assertions. "
              "Weak bodies occur both inside and outside ordinary TU spans in all images: removing one "
              "global weak tail is not a valid symmetric exclusion. Counts exclude weak adjustment "
              "thunks, already removed by the thunk rule. The PE columns cover identified counterparts "
              "only; they cannot quantify anonymous inline/template/COMDAT bodies.", ""]
    rows = []
    for image in (CLIENT, DED):
        rs = [r for r in details if r["image"] == image]
        orders = Counter(r["order"] for r in rs)
        rows.append((image, len(models[image].anchors), len(rs), orders["forward"], orders["reverse"], orders["mixed"],
                     sum(r["windows_foreign_anchors"] == 0 for r in rs),
                     sum(r["linux_foreign_anchors"] == 0 for r in rs)))
    lines += md_table(["Windows image", "All anchors", "TUs ≥4 ordinary anchors", "Forward", "Reverse", "Mixed",
                       "Contiguous Windows anchors", "Contiguous Linux anchors"], rows)
    lines += ["Contiguity means no differently owned or unknown-TU ordinary anchor inside the TU's "
              "first/last anchor span; it cannot certify ownership of unnamed Windows functions. "
              "Every qualifying TU is listed below. A zero foreign-anchor count is a necessary observed "
              "condition, not proof that MSVC kept the entire translation unit together.", ""]
    lines += md_table(["Image", "TU", "Anchors", "Order", "Foreign Windows anchors", "Foreign Linux anchors"],
                      [(r["image"], r["tu"], r["anchors"], r["order"], r["windows_foreign_anchors"],
                        r["linux_foreign_anchors"]) for r in details])
    lines += ["## Interval rule", "",
              "Anchors combine names.csv, exact client-ledger symbol joins and checked console slots/sole "
              "direct targets. Exact symbols identify existing evidence only; no similarity matching is "
              "performed. Conflicting identities abstain. Dedicated anchors also receive client ties "
              "through same/layout/minor pairings with client bodies of at least 16 bytes, the sole size "
              "threshold. Transfers back use the same allowlist. Duplicate dedicated identities conflict "
              "rather than selecting a representative.", "",
              "A TU needs at least four ordinary anchors, all strictly monotone. Both endpoints must be "
              "globally adjacent ordinary anchors in both images. Compare every ordinary function in the "
              "open address intervals, without filtering away foreign TUs. Require equal counts and single "
              "TU ownership of every Linux candidate, then pair in the measured direction. Ledger entries "
              "absent from the function export (including interior entries) and conflicts are interval barriers. Thunks, explicit "
              "compiler helpers and weak bodies use the same exclusion categories on both sides; PE "
              "exclusions require a Ghidra thunk/helper identity or an unmasked established Linux identity. "
              "An unverified Windows weak/COMDAT body is retained. Destructor multiplicity is not normalized.", "",
              "Optional vetoes only drop pairs. Strings require equal complete exported SHA-256 reference "
              "sets, including empty sets. Calls compare the sets of direct callees visible through the "
              "current established identities, in both directions. Missing feature records abstain. "
              "Neither veto establishes an identity, and neither uses size.", "", "## Hold-out measurements", "",
              f"Python Random seed {SEED}, five samples, each withholding {len(withheld[0]):,} distinct "
              "ELF anchor identities (a fifth). Every PE anchor and exclusion derived from a withheld "
              "identity is masked in both images, including independent overlaps and dedicated transfers. "
              "TU eligibility/order, call visibility and interval counts are recomputed using only the "
              "remaining anchors. Produced counts below sum five trials; checked counts include repeated "
              "predictions across trials, not unique functions. Checked truth is the client anchor pool "
              "even for the dedicated route. Exact ELF-address equality determines agreement. The gate "
              "requires at least 200 pooled checked predictions and ≥99% pooled agreement. "
              "No empty test admits a variant.", ""]
    lines += md_table(["Variant", "Produced", "Checked", "Agreeing", "Agreement", "Admitted", "Fixed-point rounds"],
                      [(v, *totals(r["final"]), percent(*totals(r["final"])[1:]),
                        "yes" if r["admitted"] else "no", r["rounds"]) for v, r in variants.items()])
    lines += ["Intervals are binned by their number of candidate functions before either veto. "
              "The produced column counts function predictions, not intervals.", ""]
    lines += md_table(["Variant", "Interval length", "Produced", "Checked", "Agreeing", "Agreement"],
                      [(v, b, *totals(r["final"], b), percent(*totals(r["final"], b)[1:]))
                       for v, r in variants.items() for b in ("1", "2-4", "5-16", ">16")])
    lines += ["Admitted variants alone may add their pairs as anchors. They iterate to a fixed point "
              "and repeat the five original masked runs from the original seeds, preventing full-data "
              "predictions from leaking into hold-outs. Rejected variants never seed propagation. "
              "A reported zero round count means the admission gate prevented iteration. Raw per-trial "
              "and initial/final measurements are in out/layout-map/measurements.csv.", "", "## Full-data intervals", ""]
    lines += md_table(["Candidate interval length", "Client intervals", "Dedicated intervals"],
                      [(b, *(variants[v]["counts"].get("length:" + b, 0) for v in ("client", "dedicated")))
                       for b in ("0", "1", "2-4", "5-16", ">16")])
    keys = ("same-tu-neighbours", "order-mixed", "order-insufficient", "elf-anchor-between", "count-mismatch",
            "windows-more", "linux-more", "mismatch-with-foreign-or-unknown-tu", "foreign-or-unknown-tu",
            "unestablished-entry-or-conflict", "equal-count-intervals", "string-veto", "call-veto")
    lines += md_table(["Reason", *variants], [(k, *(r["counts"].get(k, 0) for r in variants.values())) for k in keys])
    lines += ["Count failures record the direction of the imbalance and whether Linux's candidate "
              "span contains foreign/unknown TUs. Unclassified Windows COMDATs, client-only code, "
              "compiler helper placement, inlining and ABI destructor multiplicity can all change "
              "counts; a count delta alone cannot attribute the cause. The tool does not invent "
              "per-cause totals without independent evidence. Most spans are rejected earlier by "
              "nonmonotone order, so count failures describe only the surviving bracket population. "
              "Private intervals.csv records endpoints, candidate addresses and the first failing rule.", ""]
    failures = Counter((r["image"], r["tu"]) for r in intervals if r["rule"] == "count")
    lines += md_table(["Image", "TU", "Count mismatches"], [(im, tu, n) for (im, tu), n in sorted(failures.items())])
    wrong_entries = len({r["address"] for r in errors})
    lines += [f"Distinct client entries with checked disagreements: {wrong_entries:,}. "
              "An equal-count interval can conceal an internal permutation even when its surviving "
              "anchors are monotone. Empty string sets and absence of distinguishing established direct "
              "callees cannot veto such a permutation. The error inventory records reference counts "
              "without image literals; below, 'feature-empty' means both string sets and both sets of "
              "visible established callees are empty.", ""]
    lines += md_table(["Variant", "Wrong checked predictions", "Interval lengths", "Feature-empty errors"],
                      [(v, len(es), ", ".join(str(n) for n in sorted({e["interval"] for e in es})) or "none",
                        sum(not any(e[k] for k in ("pe_string_refs", "elf_string_refs", "pe_known_calls", "elf_known_calls"))
                            for e in es)) for v in variants for es in [[r for r in errors if r["variant"] == v]]])
    lines += ["Equal counts and monotone endpoints therefore require independent held-out validation "
              "before naming the unnamed functions. Private holdout-errors.csv retains the exact "
              "predicted/expected addresses and trials.", "", "## Naming yield", ""]
    lines += md_table(["Client kind", "New admitted names", "Final Linux status"],
                      [(k, kinds[k], source[k]) for k in ("same", "layout", "minor", "diff", "stub", "ded-extra", "lib", "unmatched")])
    lines += [f"Total new client functions: {sum(kinds.values()):,}; with final server status: "
              f"{sum(source.values()):,}. Final means done/chosen/generated/library/stop, matching the client "
              "body join; todo and skip are excluded. A stop is an incomplete body with a frontier. Existing names are excluded from yield. "
              "The optional merge file out/layout-map/admitted.csv has exactly names.csv's columns "
              "and evidence `layout`. names.csv and bodies.csv are not changed.", "", "## Reproduction", "",
              "```sh", "python3 tools/tracks/layout_map.py --functions path/to/original-client-functions.tsv",
              "python3 tools/tracks/layout_map.py --functions path/to/original-client-functions.tsv --check",
              "python3 -m unittest discover -s tools/tracks -p 'test_*.py'", "python3 tools/tracks/progress.py --check", "```", "",
              "The default private feature directory is out/layout-map/exports/{BF2exe,Bf2_w32ded,bf2}. "
              "Each image requires image.tsv, functions.tsv, calls.tsv and strings.tsv; optional "
              "console-calls.tsv supplements missing entries. Exports were snapshotted from existing "
              "Ghidra 12.1.4 projects using the repository's ExportFunctions.java/ExportNameMap.java "
              "contracts. The supplied original client list is checked for inclusion. Only the two "
              "explicit PE paths and Linux ELF are read; no game runs or source implementation changes "
              "are part of this analysis. CLI options allow overriding each path. Outputs under out/ "
              "are private and deterministic. Set `BF2_LINUX_SERVER_DIR` to the server folder "
              "containing `bin/ia-32/bf2` and `BF2_RETAIL_GAME_DIR` to the original Windows 1.50 "
              "image folder, or supply `--binary`, `--client-image` and `--dedicated-image`. "
              "Supply `--functions` with the original client function list; no sibling checkout "
              "is assumed.", "", "Input content hashes:", ""]
    paths = [("Linux ELF", args.binary), ("Client PE", args.client_image), ("Dedicated PE", args.dedicated_image),
             ("Original client functions", args.functions)]
    paths += [(str(p.relative_to(args.root)), p) for p in
              [args.root / f"docs/tracks/{s}" for s in ("client/ledger.csv", "client/names.csv", "client/console-bindings.csv",
                                                       "bf2/ledger.csv", "bf2/console-bindings.csv")]]
    paths += [(f"exports/{sub}/{name}", args.export / sub / name) for sub in SUBDIRS.values()
              for name in ("image.tsv", "functions.tsv", "calls.tsv", "strings.tsv", "console-calls.tsv")
              if (args.export / sub / name).exists()]
    lines += md_table(["Input", "SHA-256"], [(label, hashlib.sha256(p.read_bytes()).hexdigest()) for label, p in paths])
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--export", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--summary", type=Path)
    parser.add_argument("--binary", type=Path, help="Linux ia-32 image; defaults to $BF2_LINUX_SERVER_DIR/bin/ia-32/bf2")
    parser.add_argument("--client-image", type=Path, help="client PE; defaults to $BF2_RETAIL_GAME_DIR/BF2.exe")
    parser.add_argument("--dedicated-image", type=Path, help="dedicated PE; defaults to $BF2_RETAIL_GAME_DIR/Bf2_w32ded.exe")
    parser.add_argument("--functions", type=Path, help="required original client function list")
    parser.add_argument("--check", action="store_true", help="compare every output without writing")
    args = parser.parse_args(argv)
    require_input(parser, args, "--binary", "BF2_LINUX_SERVER_DIR", "bin", "ia-32", "bf2")
    require_input(parser, args, "--client-image", "BF2_RETAIL_GAME_DIR", CLIENT)
    require_input(parser, args, "--dedicated-image", "BF2_RETAIL_GAME_DIR", DED)
    if args.functions is None:
        parser.error("--functions is required (original client function list)")
    args.export = args.export or args.root / "out/layout-map/exports"
    args.output = args.output or args.root / "out/layout-map"
    args.summary = args.summary or args.root / "docs/tracks/client/layout-summary.md"
    try:
        valid = True
        for path, text in generate(args).items():
            if args.check:
                if not path.exists() or path.read_bytes() != text.encode("utf-8"):
                    print(f"stale: {path}", file=sys.stderr)
                    valid = False
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
        return 0 if valid else 1
    except (OSError, ValueError, struct.error) as error:
        print(f"layout_map.py: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
