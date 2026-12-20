#!/usr/bin/env python3
"""Establish BF2.exe -> symbolized Linux server function pairs.

Python standard library and c++filt only. Original images are read-only. Ghidra
ExportFunctions.java / ExportNameMap.java exports live under --export, never in
the public tables. See names-summary.md for the evidence and validation rules.
--binary overrides BF2_LINUX_SERVER_DIR/bin/ia-32/bf2. --client-image and
--dedicated-image override BF2_RETAIL_GAME_DIR/BF2.exe and Bf2_w32ded.exe.
These images require explicit options or the environment directories.
"""

import argparse
import collections
import csv
from dataclasses import dataclass
import io
from pathlib import Path
import random
import re
import struct
import subprocess
import sys
import json
import hashlib
from dataclasses import replace

# Helpers import this module to construct Pair values. A command-line run must
# share the same dataclass identity rather than importing a second copy.
if __name__ == "__main__":
    sys.modules["name_map"] = sys.modules[__name__]

import client_ledger as client
import client_bodies
import console_bindings as console
import class_tables
import class_registry
import class_members
from input_paths import require_input

FIELDS = "image,address,symbol,elf_address,evidence,via".split(",")
CLASSES = ("ledger", "citation", "console", "rtti", "string", "vtable",
           *class_members.RULES, "bridge", "calls", "pair")
DERIVED = CLASSES[2:]
CLIENT, DED = "BF2.exe", "Bf2_w32ded.exe"
SUBDIRS = {CLIENT: "BF2exe", DED: "Bf2_w32ded", "bf2": "bf2"}
SEED = 150


def hx(value):
    return f"0x{value:08X}"


def table(path, required, delimiter=","):
    return client.read_table(path, required, delimiter)[0]


@dataclass(frozen=True, order=True)
class Pair:
    image: str
    address: int
    elf: int
    evidence: str
    via: str

    @property
    def key(self):
        return self.image, self.address


def resolve(pairs):
    """No precedence can rescue a function with two distinct ELF candidates."""
    book = collections.defaultdict(set)
    for p in pairs:
        book[p.key].add(p)
    conflicts = {k: ps for k, ps in book.items() if len({p.elf for p in ps}) > 1}
    chosen = {k: min(ps, key=lambda p: (CLASSES.index(p.evidence), p.via, p.elf))
              for k, ps in book.items() if k not in conflicts}
    return chosen, conflicts


def console_pairs(root, elf, names, rows=None):
    """Exact console spellings establish classes; checked interface slots establish members.

    Folding is an observed many-to-one relation, not competing identities. Keep
    every class/member relation in console-pairs.csv. A function with several
    distinct ELF identities supplies no single-address name prediction, and
    therefore neither a conflict nor a holdout check. Source ownership may still
    tie its body if every owner is established.
    """
    rows = console.read_rows(root) if rows is None else rows
    if not rows:
        return set(), []
    linux = table(root / "docs/tracks/bf2/console-bindings.csv",
                  ("console_name", "vtable", "target", "binary_calls"))
    by_name = collections.defaultdict(list)
    for r in linux:
        by_name[r["console_name"]].append(r)
    counts = collections.Counter((r["image"], r["console_name"]) for r in rows)
    symbols = collections.defaultdict(set)
    for a, symbol in names.items():
        for alias in symbol.split(" | "):
            symbols[alias].add(a)
    relations = set()
    for r in rows:
        matches = by_name.get(r["console_name"], [])
        if len(matches) != 1 or counts[r["image"], r["console_name"]] != 1:
            continue
        lr = matches[0]
        va = int(lr["vtable"], 16)
        slots = [elf.word(va + 4 * n) for n in range(len(console.SLOTS) + 1)]
        # Check every slot's declaration identity; anonymous class names need
        # not be globally unique because the original vtable address is used.
        labels = [method_name(names.get(a, "")).rsplit("::", 1)[-1] for a in slots]
        if not (all(label.startswith("~ConsoleClass") for label in labels[:2]) and
                labels[2:] == list(console.SLOTS[1:])):
            raise ValueError(f"unsupported console layout at {hx(va)}")
        pe = [int(a, 16) for a in r["slots"].split(";")]
        if len(pe) != len(console.SLOTS):
            raise ValueError("invalid PE console slot count")
        for n, (p, e) in enumerate(zip(pe[1:], slots[2:]), 1):
            relations.add((r["image"], p, e, r["console_name"], console.SLOTS[n]))
        # The Linux table's proved direct target must also be its only named
        # direct call. Virtual targets and unresolved calls never qualify.
        direct = {a for k in ("direct_calls", "tail_calls") for a in r[k].split(";") if a}
        computed = [op for op in r["indirect_calls"].split(";") if op and console.memory(op, {}) is None]
        if (len(direct) == 1 and lr["target"] and lr["binary_calls"] == lr["target"] and
                not computed and len(symbols.get(lr["target"], ())) == 1):
            e = next(iter(symbols[lr["target"]]))
            relations.add((r["image"], int(next(iter(direct)), 16), e, r["console_name"], "bound-target"))
    groups = collections.defaultdict(list)
    for r in sorted(relations):
        groups[r[0], r[1]].append(r)
    out = set()
    for (image, address), group in groups.items():
        targets = tuple(sorted({r[2] for r in group}))
        if len(targets) != 1:
            continue
        out.add(Pair(image, address, targets[0], "console",
                     f"out/name-map/console-pairs.csv;relations={len(group)}"))
    return out, sorted(relations)


def console_csv(relations):
    out = io.StringIO(newline="")
    w = csv.writer(out, lineterminator="\n")
    w.writerow(("image", "address", "elf_address", "console_name", "member"))
    w.writerows((im, hx(p), hx(e), name, member) for im, p, e, name, member in relations)
    return out.getvalue()


def console_target_checks(relations, seeds, strings):
    """Check bound targets without console or downstream propagation anchors.

    Count registrations as well as physical targets: repeated bindings must not
    silently enlarge the independent denominator. Conflicting truth abstains.
    """
    truth, conflicts = resolve([*seeds, *string_pairs(strings)])
    identities = collections.defaultdict(set)
    for im, p, e, _, _ in relations:
        identities[im, p].add(e)
    result = []
    for image in (CLIENT, DED):
        rs = [r for r in relations if r[0] == image and r[4] == "bound-target"]
        for evidence in ("ledger", "citation", "string", "combined"):
            selected = [r for r in rs if len(identities[image, r[1]]) == 1 and (image, r[1]) in truth and
                        (evidence == "combined" or truth[image, r[1]].evidence == evidence)]
            pairs = {(p, e) for _, p, e, _, _ in selected}
            result.append((image, evidence, len(rs), len({r[1] for r in rs}), len(selected),
                           len(pairs), sum(e == truth[image, p].elf for p, e in pairs)))
    return result


def ledger_pairs(rows, elf_rows):
    symbols = collections.defaultdict(set)
    for r in elf_rows:
        # The ledger joins same-address ELF aliases with this exact delimiter.
        for symbol in {r["symbol"], *r["symbol"].split(" | ")}:
            symbols[symbol].add(int(r["address"], 16))
    return [Pair(CLIENT, int(r["address"], 16), a, "ledger", "client-ledger")
            # A sampled group verdict explicitly does not verify the individual
            # name. Keep the imported ledger intact, but do not promote these
            # labels to either anchors or independent validation truth.
            for r in rows if r["symbol"] and r.get("status") != "skipped"
            for a in sorted(symbols.get(r["symbol"], ())) ]


# Explicit image labels only. A bare PE is ambiguous between client and server.
TAGS = re.compile(r"\b(?:client(?:\s+PE)?|BF2\.exe|bf2_w32ded(?:\.exe)?|w32ded|"
                  r"(?:dedicated|server)\s+PE|ELF|Linux(?:\s+(?:ia-32|x86))?|PE)\b", re.I)
ADDRESS_LIST = re.compile(r"\s*(?:C[12]\s+)?(0x[0-9a-fA-F]{6,8}|[0-9a-fA-F]{6,8})\b"
                          r"((?:\s*(?:/|,|and)\s*(?:C[12]\s+)?(?:0x)?[0-9a-fA-F]{6,8}\b)*)")
BAD_PREFIX = re.compile(r"\b(?:calls?|callee|callers?|vtable|slots?|offset|reads?|writes?|"
                        r"from|reaches|see|cross.references?)\b", re.I)
OWN_PREFIX = re.compile(r"^(?:\s*\[[^\]]+\]\s*)*(?:[\w:~<>]+(?:\([^)]*\))?\s*[-:]\s*)?$")


def comment_pairs(comment, pools):
    """Pair explicit, parallel own-address lists; never take a Cartesian product.

    Unequal lists, ranges, bare PE labels, instruction offsets and prose about
    callees are not definition identities. Lists may cover setter/getter pairs.
    """
    groups = collections.defaultdict(list)
    for raw in comment.splitlines():
        line = re.sub(r"^\s*(?://+|/\*+|\*+)\s*", "", raw)
        tags = list(TAGS.finditer(line))
        if not tags or not OWN_PREFIX.fullmatch(line[:tags[0].start()].strip()):
            continue
        # A later image label after a callee description belongs to that callee,
        # even when both addresses happen to be valid function entries.
        if any(BAD_PREFIX.search(line[t.end():tags[i + 1].start()])
               for i, t in enumerate(tags[:-1])):
            continue
        for i, tag in enumerate(tags):
            label = tag[0].lower()
            if label == "pe":
                continue
            image = ("bf2" if label.startswith(("elf", "linux")) else
                     CLIENT if label.startswith(("client", "bf2.exe")) else DED)
            tail = line[tag.end():tags[i + 1].start() if i + 1 < len(tags) else len(line)]
            m = ADDRESS_LIST.match(tail)
            if not m or re.match(r"\s*(?:\.\.|[–—])", tail[m.end():]):
                continue
            values = [int(x, 16) for x in re.findall(r"(?:0x)?[0-9a-fA-F]{6,8}\b", m[0])]
            # Reject an entire list when an entry is not a known function entry.
            if values and all(a in pools.get(image, set()) for a in values):
                groups[image].extend(values)
    elf = list(dict.fromkeys(groups["bf2"]))
    out = []
    for image in (CLIENT, DED):
        pe = list(dict.fromkeys(groups[image]))
        if elf and len(pe) == len(elf):
            out.extend((image, p, e) for p, e in zip(pe, elf))
    return out


def citation_pairs(root, pools):
    """Pair addresses per attached comment; file-wide list lengths never gate it.

    The file prefilter only requires Windows and ELF image tags. Unrelated
    one-sided citations elsewhere in a file cannot cancel a valid parallel
    list. comment_pairs remains authoritative for each definition/declaration.
    """
    rend = client_bodies.rend
    with client_bodies.source_root(root):
        paths = [p for p in rend.mc.files_under(["Code"])
                 if not {"Tests", "Archive", "Build"} & set(Path(p).parts)]
        def has_images(path):
            tags = {m[0].lower() for m in TAGS.finditer(rend.mc.read(path))}
            return (any(t.startswith(("elf", "linux")) for t in tags) and
                    any(not t.startswith(("elf", "linux")) and t != "pe" for t in tags))
        paths = [p for p in paths if has_images(p)]
        defs, decls, _ = rend.mc.scan(paths)
        macros = rend.mc.collect_macros(paths + rend.mc.files_under(rend.mc.MACRO_DIRS))
        citations = rend.mc.macro_citations(paths, defs, macros, set(), [])
    out = set()
    # Definition/declaration attachment is taken from the existing C++ parser.
    # A declaration can establish a name even when the source body is absent.
    compared = client_bodies.compared_image_prefix_bodies(root)
    for d in [*defs, *decls, *citations]:
        comment, path, line = d["comment"], d["file"], d.get("line", 0)
        for image, pe, elf in comment_pairs(comment, pools):
            if d.get("image_supplement") and (
                    pe, path, "::".join(d["comps"])) not in compared:
                continue
            out.add(Pair(image, pe, elf, "citation", f"{path}:{line}"))
    return sorted(out)


class Elf:
    """The little-endian ELF32 section/symbol tables needed for vtables."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        d = self.data
        if d[:6] != b"\x7fELF\x01\x01" or struct.unpack_from("<H", d, 18)[0] != 3:
            raise ValueError("expected Linux ia-32 ELF")
        start = struct.unpack_from("<I", d, 32)[0]
        stride, count = struct.unpack_from("<HH", d, 46)
        self.sections = [struct.unpack_from("<10I", d, start + stride * i) for i in range(count)]
        self.symbols = []
        for s in self.sections:
            if s[1] != 2:
                continue
            names = self.sections[s[6]]
            strings = d[names[4]:names[4] + names[5]]
            for pos in range(s[4], s[4] + s[5], s[9]):
                name, address, size, info, other, section = struct.unpack_from("<IIIBBH", d, pos)
                end = strings.find(b"\0", name)
                self.symbols.append((strings[name:end].decode("utf-8", "replace"), address, size, info, section))

    def word(self, address):
        for s in self.sections:
            if s[1] != 8 and s[3] <= address and address + 4 <= s[3] + s[5]:
                return struct.unpack_from("<I", self.data, s[4] + address - s[3])[0]
        return None


def demangle(names):
    if not names:
        return []
    result = subprocess.run(["c++filt", "-n"], input="\n".join(names) + "\n", text=True,
                            stdout=subprocess.PIPE, check=True).stdout.splitlines()
    if len(result) != len(names):
        raise ValueError("c++filt returned the wrong number of names")
    return result


def elf_tables(elf, names):
    raw = [(n, a, s) for n, a, s, _, section in elf.symbols if section and n.startswith("_ZTV")]
    symbols = collections.defaultdict(set)
    for n, a, _, info, section in elf.symbols:
        if section and info & 15 == 2:
            symbols[a].add(n)
    tables = collections.defaultdict(list)
    for (_, a, size), name in zip(raw, demangle([r[0] for r in raw])):
        if not name.startswith("vtable for "):
            continue
        slots, start = [], a + 8
        for pos in range(a + 8, a + size, 4):
            target = elf.word(pos)
            if target and target not in symbols:
                # Itanium sub-tables each have offset-to-top and typeinfo.
                # Only an attested nonpositive offset followed by this class's
                # same typeinfo pointer is a new header; never concatenate bases.
                if (target & 0x80000000) and elf.word(pos + 4) == elf.word(a + 4):
                    if slots:
                        tables[name[len("vtable for "):]].append((start - 8, slots))
                    slots, start = [], pos + 8
                    continue
                if pos < start:
                    continue
                break
            if pos < start:
                continue
            raw_names = symbols.get(target, set())
            label = names.get(target, "")
            kind = ("destructor" if any(re.search(r"D[012]Ev$", n) for n in raw_names) else
                    "thunk" if any(n.startswith(("_ZTh", "_ZTv")) for n in raw_names) else
                    "pure" if not target or "__cxa_pure_virtual" in raw_names else "function")
            slots.append((target, label, kind))
        if slots:
            tables[name[len("vtable for "):]].append((start - 8, slots))
    return tables


def pe_tables(path, functions):
    from pe_evidence import PE
    pe = PE(path)
    # PE() reads this one explicit file, not the surrounding content directory.
    if struct.unpack_from("<H", pe.data, struct.unpack_from("<I", pe.data, 0x3C)[0] + 4)[0] != 0x14C:
        raise ValueError("expected x86 PE")
    cols = {}
    for section, va, _, raw, size in pe.sections:
        if section != ".rdata":
            continue
        for off in range(0, size - 20, 4):
            sig, offset, cd, td, hierarchy = struct.unpack_from("<5I", pe.data, raw + off)
            if sig or cd or offset:  # Secondary bases need independent layout proof.
                continue
            tdo, ho = pe.off(td), pe.off(hierarchy)
            if tdo is None or ho is None:
                continue
            type_name = pe.cstr(td + 8, 1024)
            if not type_name or not re.fullmatch(r"\.\?A[VU][A-Za-z_][A-Za-z_0-9@]*@@", type_name):
                continue  # Template RTTI decoration is deliberately unsupported.
            hs, attributes, count, array = struct.unpack_from("<4I", pe.data, ho)
            if hs or not 1 <= count < 256 or pe.off(array) is None:
                continue
            cls = "::".join(reversed(type_name[4:-2].split("@")))
            cols[va + off] = cls
    tables = collections.defaultdict(list)
    for section, va, _, raw, size in pe.sections:
        if section != ".rdata":
            continue
        for off in range(0, size - 4, 4):
            col = struct.unpack_from("<I", pe.data, raw + off)[0]
            if col not in cols:
                continue
            slots = []
            for pos in range(off + 4, size - 3, 4):
                target = struct.unpack_from("<I", pe.data, raw + pos)[0]
                if target not in functions:
                    break
                slots.append(target)
            if slots:
                tables[cols[col]].append((va + off + 4, slots))
    return tables


def method_name(symbol):
    # Reversal is limited to contiguous overload groups with the same exact
    # qualified method name. No alphabetical or fuzzy name matching is used.
    return symbol.replace("(anonymous namespace)", "{anonymous}").split("(", 1)[0]


def reconcile(pe, elf, known):
    """Normalize GCC's destructor pair and reverse consecutive overload groups.

    Unknown secondary adjustments and thunks reject the whole table. Destructors
    take one position after normalization but emit no pair: deleting-destructor
    calling conventions differ. Every other known slot must agree.
    """
    normalized = []
    for slot in elf:
        if slot[2] == "thunk":
            return []
        if slot[2] == "destructor" and normalized and normalized[-1][2] == "destructor":
            continue
        normalized.append(slot)
    ordered = []
    for slot in normalized:
        if ordered and slot[2] == "function" and ordered[-1][-1][2] == "function" and method_name(slot[1]) == method_name(ordered[-1][-1][1]):
            ordered[-1].append(slot)
        else:
            ordered.append([slot])
    normalized = [s for group in ordered for s in reversed(group)]
    if len(pe) != len(normalized):
        return []
    for p, (e, _, kind) in zip(pe, normalized):
        if p in known and kind == "function" and known[p] != e:
            return []
        if p in known and kind == "pure":
            return []
        if p in known and kind == "destructor" and known[p] not in {s[0] for s in elf if s[2] == "destructor"}:
            return []
    return [(p, e) for p, (e, _, kind) in zip(pe, normalized) if kind == "function" and e]


def rtti_pairs(windows, linux, known):
    out = set()
    for image, tables in windows.items():
        k = {a: p.elf for (im, a), p in known.items() if im == image}
        for cls in sorted(tables.keys() & linux.keys()):
            # Duplicate primary tables are not disambiguated by size or names.
            if len(tables[cls]) != 1 or len(linux[cls]) != 1:
                continue
            pva, pe = tables[cls][0]
            eva, elf = linux[cls][0]
            for p, e in reconcile(pe, elf, k):
                out.add(Pair(image, p, e, "rtti", f"{cls};{hx(pva)};{hx(eva)}"))
    return out


def string_pairs(strings, minimum=2):
    anchors = collections.defaultdict(set)
    linux = strings.get("bf2", {})
    for image in (CLIENT, DED):
        for digest, pe in strings.get(image, {}).items():
            elf = linux.get(digest, set())
            if len(pe) == len(elf) == 1:
                anchors[image, next(iter(pe)), next(iter(elf))].add(digest)
    return {Pair(image, p, e, "string", "sha256:" + "+".join(sorted(hashes)))
            for (image, p, e), hashes in anchors.items() if len(hashes) >= minimum}


def call_pairs(calls, known):
    out = set()
    for key, caller in sorted(known.items()):
        image, address = key
        pe, elf = calls.get(image, {}).get(address), calls.get("bf2", {}).get(caller.elf)
        if not pe or not elf or len(pe) != len(elf):
            continue
        if any((image, p) in known and known[image, p].elf != e for p, e in zip(pe, elf)):
            continue
        for p, e in zip(pe, elf):
            out.add(Pair(image, p, e, "calls", f"{hx(address)};{hx(caller.elf)}"))
    return out


def transfer_pairs(rows, known, minimum=16, excluded=()):
    return {Pair(CLIENT, int(r["address"], 16), known[DED, int(r["server"], 16)].elf,
                 "pair", f"{r['server']};{known[DED, int(r['server'], 16)].evidence};"
                 + known[DED, int(r["server"], 16)].via)
            for r in rows if r["kind"] in ("same", "layout", "minor") and r["server"]
            # Tiny leaf bodies are routinely folded across unrelated classes.
            # Abstain before any name is considered; this is a precision filter,
            # never size similarity as positive identity evidence.
            and int(r.get("size", 16)) >= minimum
            and int(r["address"], 16) not in excluded
            and (DED, int(r["server"], 16)) in known}


def pair_slot_exclusions(rows, relations):
    """Reject contradictory exact console-slot owners, never infer a new name.

    Require exact alternative peers in both images, so a binding simply absent
    from one image does not reject its counterpart. Folded functions retain all
    owners and abstain only when the owner sets are disjoint.
    """
    owners, peers = collections.defaultdict(set), collections.defaultdict(set)
    for im, p, e, name, member in relations:
        if member == "bound-target":
            continue
        owners[im, p].add((name, member))
        peers[im, name, member].add(p)
    rejected, details = set(), []
    for r in rows:
        if r["kind"] not in ("same", "layout", "minor") or not r["server"]:
            continue
        a, s = int(r["address"], 16), int(r["server"], 16)
        left, right = owners[CLIENT, a], owners[DED, s]
        if not left or not right or left & right:
            continue
        l = [(name, member, sorted(peers[DED, name, member])) for name, member in sorted(left)
             if peers[DED, name, member]]
        rr = [(name, member, sorted(peers[CLIENT, name, member])) for name, member in sorted(right)
              if peers[CLIENT, name, member]]
        if l and rr:
            rejected.add(a)
            details.append((hx(a), r["server"],
                            "; ".join(f"{name}::{member} (dedicated {','.join(map(hx, ps))})" for name, member, ps in l),
                            "; ".join(f"{name}::{member} (client {','.join(map(hx, ps))})" for name, member, ps in rr)))
    return rejected, details


def infer(seeds, rows, calls, strings, windows, linux, enabled=DERIVED, string_minimum=2, consoles=(), vtables=None, pair_minimum=16, pair_excluded=(), members=None, trace=None):
    """Rebuild after conflicts so descendants of a revoked pair cannot survive."""
    enabled = set(enabled)
    blocked, conflicts = set(), {}
    forbidden_vtables, vtable_rejections = set(), set()
    forbidden_members = set()
    member_cache = collections.OrderedDict()  # Fresh for every inference/hold-out.
    static = set(seeds)
    if members:
        members.disagreement_history, members.rejection_history = [], set()
        members.consensus_vetoes = {}
    if "console" in enabled:
        static |= set(consoles)
    if "string" in enabled:
        static |= string_pairs(strings, string_minimum)
    while True:
        if trace is not None:
            trace.clear()  # Only the surviving rebuild supplies fixed-point growth.
        proposals = set(static)
        while True:
            known, clash = resolve(p for p in proposals if p.key not in blocked)
            if clash:
                conflicts.update(clash)
                blocked.update(clash)
                break
            added = set()
            if "rtti" in enabled:
                added |= rtti_pairs(windows, linux, known)
            if "vtable" in enabled and vtables:
                fresh = vtables.pairs(known, forbidden_vtables)
                old = {p for p in proposals if p.evidence == "vtable"}
                withdrawn = old - fresh
                if withdrawn:
                    for p in withdrawn:
                        cls, va, eva = p.via.rsplit(";", 2)
                        forbidden_vtables.add((p.image, int(va, 16), int(eva, 16)))
                        vtable_rejections.add((p.image, int(va, 16), (cls, int(eva, 16)),
                                               "withdrawn", ((p.address, p.elf),)))
                    vtable_rejections.update(vtables.rejected)
                    break  # Rebuild every descendant from independent anchors.
                added |= fresh
            if members and enabled.intersection((*class_members.RULES, "bridge")):
                fresh = (members.cached_pairs(known, enabled, forbidden_vtables, member_cache)
                         if isinstance(members, class_members.Evidence) else
                         members.pairs(known, enabled, forbidden_vtables)) - forbidden_members
                if trace is not None:
                    members.disagreement_history.extend(members.disagreements)
                    members.rejection_history.update(members.rejected)
                forbidden_vtables.update((im, va, key[1]) for im, va, key, reason, _ in members.rejected
                                         if reason == "shared-slot")
                for d in members.disagreements:
                    if d["reason"] in ("disagreement", "folded"):
                        members.consensus_vetoes[d["image"], d["address"]] = d["reason"]
                # A folded or contradictory body has no unique ELF identity,
                # including when an older rule or seed supplied its name.
                # Rebuild descendants before that representative can persist.
                active = known.keys() | {p.key for p in added}
                ambiguous = {key for key, reason in getattr(members, "unnamed", {}).items()
                             if reason in ("folded", "disagreement")}
                ambiguous |= {key for key, reason in members.consensus_vetoes.items()
                              if reason in ("folded", "disagreement")}
                newly_ambiguous = (ambiguous & active) - blocked
                if newly_ambiguous:
                    blocked.update(newly_ambiguous)
                    break
                if trace is not None:
                    available = resolve(p for p in proposals | added | fresh if p.key not in blocked)[0]
                    trace.append(dict(iteration=len(trace),
                        tables={im: sum(image == im for image, *_ in members.tied) for im in (CLIENT, DED)},
                        names={im: sum(p.image == im for p in available.values()) for im in (CLIENT, DED)},
                        class_names={im: len({p.key for p in proposals | fresh if p.image == im and
                                             p.key in available and p.evidence in class_members.RULES}) for im in (CLIENT, DED)}))
                withdrawn_members = {p for p in proposals if p.evidence in ("lifetime", "members")} - fresh
                if withdrawn_members:
                    forbidden_members.update(withdrawn_members)
                    break  # Remove descendants of a lost class/caller proof.
                old = {p for p in proposals if p.evidence in ("slots", "shared", "inheritance")}
                withdrawn = old - fresh
                if withdrawn:
                    live = {(im, va, key[1]) for im, va, key, _ in members.tied}
                    for p in withdrawn:
                        cls, va, eva = p.via.rsplit(";", 2)
                        identity = p.image, int(va, 16), int(eva, 16)
                        if identity not in live:
                            forbidden_vtables.add(identity)
                        else:
                            # A live class may lose just one slot proof (or
                            # change its derivation). Retire that proof before
                            # rebuilding, or the same withdrawal can repeat.
                            forbidden_members.add(p)
                    break
                added |= fresh
            if "calls" in enabled:
                added |= call_pairs(calls, known)
            if "bridge" in enabled and members:
                class_pairs = resolve(p for p in proposals | added if p.evidence in
                                      ("vtable", *class_members.RULES))[0]
                excluded = set(pair_excluded)
                excluded.update(members.bridge_exclusions(rows)[0])
                for r in rows:
                    if not r["server"]:
                        continue
                    p, s = int(r["address"], 16), int(r["server"], 16)
                    if not members.eligible(CLIENT, p) or not members.eligible(DED, s):
                        excluded.add(p)
                added |= {replace(p, evidence="bridge") for p in
                          transfer_pairs(rows, class_pairs, pair_minimum, excluded)}
            if "pair" in enabled:
                added |= transfer_pairs(rows, known, pair_minimum, pair_excluded)
            added = {p for p in added if p.key not in blocked}
            if added <= proposals:
                if "vtable" in enabled and vtables:
                    vtables.rejected = sorted(vtable_rejections | set(vtables.rejected))
                return known, conflicts, proposals
            proposals |= added
        # Start afresh with the larger permanent conflict set. This also removes
        # derived candidates whose parent was established before a later clash.


def holdout_keys(truth, rows):
    # Remove every seed at the withheld image/address, including overlapping
    # sources. An independently cited dedicated function is still legitimate
    # evidence for testing pair transfer. No reverse client->dedicated seeding
    # exists, so withheld client labels cannot leak through that route.
    return set(truth)


class Measurements(list):
    def __init__(self):
        super().__init__()
        self.checks = collections.defaultdict(set)


def measure(seeds, rows, calls, strings, windows, linux, enabled, string_minimum=2, consoles=(), vtables=None, pair_minimum=16, disagreements=None, pair_excluded=(), audit_evidence="pair", members=None):
    measurements = Measurements()
    ledger = [p for p in seeds if p.evidence == "ledger"]
    citation = [p for p in seeds if p.evidence == "citation"]
    console_truth = resolve(consoles)[0] if "console" in enabled else {}
    combined, _ = resolve([*seeds, *console_truth.values()])
    rng = random.Random(SEED)
    keys = sorted(combined)
    sample = set(rng.sample(keys, len(keys) // 5))
    trials = [("ledger", resolve(ledger)[0]), ("citation", resolve(citation)[0])]
    if console_truth:
        trials.append(("console", console_truth))
    trials.append(("fifth (seed 150)", {k: combined[k] for k in keys if k in sample}))
    for label, truth in trials:
        if label in CLASSES[:2]:
            other = "citation" if label == "ledger" else "ledger"
            predicted, _ = resolve(p for p in seeds if p.evidence == other)
            checked = [(p, truth[k]) for k, p in predicted.items() if k in truth]
            measurements.append((label, other, len(predicted), len(checked),
                                 sum(p.elf == t.elf for p, t in checked)))
        excluded = holdout_keys(truth, rows)
        remaining = [p for p in seeds if p.key not in excluded]
        remaining_consoles = [p for p in consoles if p.key not in excluded]
        _, _, proposals = infer(remaining, rows, calls, strings, windows, linux, enabled, string_minimum, remaining_consoles, vtables, pair_minimum, pair_excluded, members)
        for evidence in DERIVED:
            if label == "console" and evidence == "console":
                continue  # This class cannot validate its own established pairs.
            if label.startswith("fifth") and evidence not in ("calls", "vtable", "bridge", "pair", *class_members.RULES):
                continue
            # Score the class's predictions before precedence, but abstain on
            # within-class conflicts. Kept anchors may reject a whole RTTI/call
            # table; withheld truth never participates in those checks.
            predicted, _ = (resolve(consoles) if evidence == "console" and evidence in enabled else
                            resolve(p for p in proposals if p.evidence == evidence))
            checked = [(p, truth[k]) for k, p in predicted.items() if k in truth]
            measurements.checks[evidence].update(p.key for p, _ in checked)
            if disagreements is not None and (audit_evidence is None or evidence == audit_evidence):
                disagreements.extend((label, p, t) for p, t in checked if p.elf != t.elf)
            measurements.append((label, evidence, len(predicted), len(checked),
                                 sum(p.elf == t.elf for p, t in checked)))
            if evidence in (*class_members.RULES, "bridge") and evidence in enabled:
                for im in (CLIENT, DED):
                    subset = [(p, t) for p, t in checked if p.image == im]
                    measurements.append((label + " / " + im, evidence,
                                         sum(p.image == im for p in predicted.values()), len(subset),
                                         sum(p.elf == t.elf for p, t in subset)))
    return measurements


def precision_gate(measurements, enabled):
    admitted = set()
    for evidence in enabled:
        stats = [(n, ok) for _, e, _, n, ok in measurements if e == evidence and n]
        minimum = {"members": 100, "lifetime": 30}.get(evidence, 1)
        enough = (len(getattr(measurements, "checks", {}).get(evidence, ())) >= minimum or
                  (not hasattr(measurements, "checks") and any(n >= minimum for n, _ in stats)))
        if stats and enough and all(ok * 100 >= n * 99 for n, ok in stats):
            admitted.add(evidence)
    return admitted


def load_exports(directory):
    calls, strings, counts = {}, {}, {}
    for image, subdir in SUBDIRS.items():
        path = directory / subdir
        meta = table(path / "image.tsv", ("image", "language", "base"), "\t")
        if len(meta) != 1 or meta[0]["image"].lower() != image.lower() or not meta[0]["language"].startswith("x86:LE:32:"):
            raise ValueError(f"{path}: expected {image} x86 32-bit export")
        cr = table(path / "calls.tsv", ("entry", "callees"), "\t")
        calls[image] = {int(r["entry"], 16): list(dict.fromkeys(int(a, 16) for a in r["callees"].split(",") if a)) for r in cr}
        extra = path / "console-calls.tsv"
        if extra.exists():
            for r in table(extra, ("entry", "callees"), "\t"):
                calls[image].setdefault(int(r["entry"], 16), list(dict.fromkeys(
                    int(a, 16) for a in r["callees"].split(",") if a)))
        strings[image] = collections.defaultdict(set)
        for r in table(path / "strings.tsv", ("hash", "entry"), "\t"):
            if not re.fullmatch("[0-9a-f]{64}", r["hash"]):
                raise ValueError(f"{path}: invalid string hash")
            strings[image][r["hash"]].add(int(r["entry"], 16))
        counts[image] = len(calls[image])
    return calls, strings, counts


def csv_text(pairs, names):
    out = io.StringIO(newline="")
    writer = csv.DictWriter(out, FIELDS, lineterminator="\n")
    writer.writeheader()
    for p in sorted(pairs, key=lambda p: (p.image, p.address, CLASSES.index(p.evidence), p.elf, p.via)):
        writer.writerow(dict(zip(FIELDS, (p.image, hx(p.address), names[p.elf], hx(p.elf), p.evidence, p.via))))
    return out.getvalue()


def generate(root, export, client_image, dedicated_image, binary, function_list, reach_bodies=None,
             growth_diagnostics=True):
    rows = client.load_ledger(root / "docs/tracks/client/ledger.csv")
    elf_rows = table(root / "docs/tracks/bf2/ledger.csv", ("address", "symbol"))
    names = {int(r["address"], 16): r["symbol"] for r in elf_rows}
    calls, strings, counts = load_exports(export)
    funcs = {int(r["entry"], 16) for r in table(function_list, ("entry",), "\t")}
    # String uniqueness must account for every client function, not a partial
    # project. The feature export may contain additional discovered functions.
    if not funcs <= set(calls[CLIENT]):
        raise ValueError("client feature export is incomplete; reanalyze the full image")
    pools = {CLIENT: funcs | {int(r["address"], 16) for r in rows},
             DED: set(calls[DED]), "bf2": set(names)}
    seeds = ledger_pairs(rows, elf_rows) + citation_pairs(root, pools)
    elf = Elf(binary)
    linux = elf_tables(elf, names)
    bindings = console.read_rows(root, export, client_image.parent)
    consoles, console_relations = console_pairs(root, elf, names, bindings)
    pair_excluded, pair_slots = pair_slot_exclusions(rows, console_relations)
    windows = {CLIENT: pe_tables(client_image, set(calls[CLIENT])),
               DED: pe_tables(dedicated_image, pools[DED])}
    from pe_evidence import PE
    registry = class_registry.decode(root, export, binary, client_image.parent)
    vtables = class_tables.load(export, linux, names, table, SUBDIRS, elf,
                               {im: PE(path) for im, path in ((CLIENT, client_image), (DED, dedicated_image))
                                if (export / SUBDIRS[im] / "class-tables.tsv").exists()}, registry,
                               registry_only=True, minimum=16, leaf_filter=True)
    members = class_members.load(vtables, names, registry, export, SUBDIRS, elf, demangle)
    folded = collections.defaultdict(set)
    for im, p, e, _, _ in console_relations:
        folded[im, p].add(e)
    members.slot_matcher.folded = {k for k, es in folded.items() if len(es) > 1}
    # Unknown ELF addresses and non-ledger PE functions cannot be emitted, but
    # retain their references when checking string uniqueness and call counts.
    def valid(p):
        return p.elf in names and p.address in pools.get(p.image, set())
    seeds = [p for p in seeds if valid(p)]
    consoles = {p for p in consoles if valid(p)}
    target_checks = console_target_checks(console_relations, seeds, strings)
    class_audit = []
    def measured(enabled, minimum=2):
        print("checking " + "+".join(e for e in DERIVED if e in enabled) +
              f" strings={minimum} registry-minimum={vtables.minimum}", file=sys.stderr, flush=True)
        disagreements = []
        stats = measure(seeds, rows, calls, strings, windows, linux, enabled, minimum, consoles, vtables,
                        pair_excluded=pair_excluded, members=members, disagreements=disagreements,
                        audit_evidence=None)
        class_audit.append(dict(enabled=sorted(enabled), string_minimum=minimum,
                                registry_minimum=vtables.minimum,
                                distinct_checks={e: len(stats.checks[e]) for e in (*class_members.RULES, "bridge")},
                                measurements=[r for r in stats if r[1] in (*class_members.RULES, "bridge")],
                                disagreements=[(label, p.__dict__, t.__dict__)
                                               for label, p, t in sorted(set(disagreements))
                                               if p.evidence in (*class_members.RULES, "bridge")]))
        if "console" in enabled:
            stats += [("bound targets " + im, "console", unique, checked, ok)
                      for im, evidence, _, unique, _, checked, ok in target_checks if evidence == "combined"]
        return stats
    def inferred(enabled, trace=None):
        return infer(seeds, rows, calls, strings, windows, linux, enabled, consoles=consoles, vtables=vtables,
                     pair_excluded=pair_excluded, members=members, trace=trace)
    enabled = set()
    measurements = [("direct cross-check", *m)
                    for m in measured(set())
                    if m[1] in CLASSES[:2]]
    measurements += [("single-string diagnostic", *m)
                    for m in measured({"string"}, 1)
                    if m[1] == "string"]
    # Validate primitives before allowing them to seed propagation. A failed
    # string class must not contaminate the measured calls or pair classes.
    for evidence in DERIVED:
        trial_enabled = enabled | {evidence}
        print("measuring " + "+".join(e for e in DERIVED if e in trial_enabled), file=sys.stderr, flush=True)
        stats = measured(trial_enabled)
        measurements.extend(("+".join(e for e in DERIVED if e in trial_enabled), *m)
                            for m in stats if m[1] in trial_enabled)
        enabled = precision_gate(stats, trial_enabled)
        print("admitted " + "+".join(e for e in DERIVED if e in enabled), file=sys.stderr, flush=True)
    while True:
        stats = measured(enabled)
        measurements.extend(("+".join(e for e in DERIVED if e in enabled), *m)
                            for m in stats if m[1] in enabled)
        admitted = precision_gate(stats, enabled)
        if admitted == enabled:
            break
        enabled = admitted
    fixed_validation = {}
    for evidence in (*class_members.RULES, "bridge"):
        stats = measured(enabled | {evidence})
        fixed_validation[evidence] = class_audit[-1]
        measurements.extend(("fixed-point " + evidence, *m) for m in stats if m[1] == evidence)
    if growth_diagnostics:
        measurements += [("single-string with final anchors", *m)
                         for m in measured(enabled | {"string"}, 1) if m[1] == "string"]
    iterations = []
    known, conflicts, proposals = inferred(enabled, iterations)
    # Save the actual fixed point before diagnostic trials mutate matchers.
    members.pairs(known, enabled)
    class_stats = list(members.tied)
    slot_audit = members.slot_audit(known, enabled)
    class_disagreements = [json.loads(s) for s in sorted({json.dumps(d, sort_keys=True)
                                                         for d in members.disagreement_history})]
    class_rejections = sorted(members.rejection_history)
    bridge_vetoes = members.bridge_exclusions(rows)[1]
    vtable_stats = (dict((im, len(ts)) for im, ts in vtables.windows.items()),
                    list(vtables.tied), list(vtables.rejected))
    without_bridge = infer(seeds, rows, calls, strings, windows, linux, enabled - {"pair", "bridge"},
                           consoles=consoles, vtables=vtables, pair_excluded=pair_excluded,
                           members=members)[0]
    bridge_only = {k for k in known if k[0] == CLIENT and k not in without_bridge}
    members.pairs(known, enabled | {"members"})
    member_reach = set(members.member_reach)
    disagreement = []
    if growth_diagnostics:
        vtables.minimum, saved_exclusions = 0, vtables.excluded
        vtables.excluded = set()
        try:
            measurements += [("unfiltered registry-table diagnostic", *m)
                             for m in measured(enabled | {"vtable"}) if m[1] == "vtable"]
        finally:
            vtables.minimum = 16
            vtables.excluded = saved_exclusions
        audit_stats = measure(seeds, rows, calls, strings, windows, linux, enabled | {"pair"},
                              consoles=consoles, vtables=vtables, pair_minimum=0, disagreements=disagreement,
                              members=members)
        measurements += [("unfiltered pair diagnostic", *m) for m in audit_stats if m[1] == "pair"]
    by_address = {int(r["address"], 16): r for r in rows}
    client_pe, ded_pe = (PE(client_image), PE(dedicated_image)) if disagreement else (None, None)
    audit = []
    for trial, p, truth in sorted(set(disagreement)):
        r = by_address[p.address]
        size, server = int(r["size"]), int(r["server"], 16)
        po, so = client_pe.off(p.address), ded_pe.off(server)
        identical = po is not None and so is not None and client_pe.data[po:po + size] == ded_pe.data[so:so + size]
        getter = size == 4 and identical and client_pe.data[po:po + 2] == b"\x8b\x41" and client_pe.data[po + 3] == 0xc3
        verdict = ("identical four-byte field getter; folded identity, no unique name" if getter else
                   "identical PE bytes; identity unresolved" if identical else "different PE bytes; requires instruction review")
        audit.append((trial, hx(p.address), r["server"], size, f"{hx(p.elf)} {names[p.elf]}",
                      f"{hx(truth.elf)} {names[truth.elf]}", verdict))
    # Evaluate rejected classes separately against the final anchors; these rows
    # never seed propagation and never enter the downstream body report.
    rejected = {p for p in string_pairs(strings, 1) - string_pairs(strings, 2) if valid(p)}
    for evidence in set(DERIVED) - enabled:
        candidate_known, _, candidates = inferred(enabled | {evidence})
        if evidence == "vtable":
            vtable_stats = (vtable_stats[0], list(vtables.tied), list(vtables.rejected))
        rejected |= {p for p in candidates if p.evidence == evidence and valid(p)}
    client_pool = {int(r["address"], 16) for r in rows}
    output = [p for p in known.values() if p.image == CLIENT and p.address in client_pool and valid(p)]
    candidates = {p for p in rejected if p.image == CLIENT and p.address in client_pool}
    summary = make_summary(output, candidates, seeds, proposals, conflicts, measurements, enabled,
                           counts, windows, linux, root, export, function_list, binary, client_image, dedicated_image,
                           rows, calls, funcs, console_relations, vtable_stats, audit, pair_slots,
                           bindings, target_checks, registry, growth_diagnostics)
    baseline, baseline_hash = None, ""
    if reach_bodies is not None:
        baseline = table(reach_bodies, ("image", "address", "body"))
        if ({r["address"] for r in baseline} != {r["address"] for r in rows} or
                len(baseline) != len(rows) or any(r["image"] != CLIENT for r in baseline)):
            raise ValueError("reach baseline must cover the exact original client ledger")
        baseline_hash = hashlib.sha256(reach_bodies.read_bytes()).hexdigest()
    summary += class_summary(members, class_stats, rows, member_reach, bridge_only,
                             baseline, baseline_hash)
    summary += growth_summary(iterations, slot_audit, class_disagreements, class_rejections, fixed_validation, enabled)
    conflict_out = io.StringIO(newline="")
    cw = csv.writer(conflict_out, lineterminator="\n")
    cw.writerow(("image", "pe_table", "elf_class", "elf_table", "reason", "detail"))
    cw.writerows((im, hx(va), cls, hx(eva), reason, repr(detail))
                 for im, va, (cls, eva), reason, detail in vtable_stats[2])
    return {"names.csv": csv_text(output, names), "names-candidates.csv": csv_text(candidates, names),
            "console-pairs.csv": console_csv(console_relations),
            "vtable-conflicts.csv": conflict_out.getvalue(),
            "class-evidence.json": json.dumps(dict(classes=class_stats, validation=class_audit,
                                                   iterations=iterations, slot_audit=slot_audit,
                                                   disagreements=class_disagreements,
                                                   rejected_table_ties=class_rejections,
                                                   known=[p.__dict__ for p in sorted(known.values())],
                                                   windows=[(im, va, ps) for im, ts in sorted(members.matcher.windows.items())
                                                            for va, ps, _ in ts],
                                                   class_ids=[(*key, identity) for key, identity in sorted(members.class_ids.items())],
                                                   member_reach=sorted(member_reach),
                                                   bridge_vetoes=bridge_vetoes,
                                                   reach_baseline_sha256=baseline_hash,
                                                   reach=class_reach(members, rows, member_reach, baseline),
                                                   bridge_only=sorted(bridge_only)),
                                                indent=2, sort_keys=True) + "\n",
            "names-summary.md": summary}


def growth_summary(iterations, slots, disagreements, rejected, validation, enabled):
    lines = ["", "## Shared-slot fixed point", "",
             "`shared` extends `slots` to physical functions present in several discovered Windows tables. "
             "Every occurrence in every established table must predict the same ELF address; aliases at "
             "that address are one choice. Complete console relations independently identify folded "
             "bodies and exclude them from anchors as well as predictions. Repeated PE addresses with "
             "different ELF functions within a table also abstain. Distinct ELF functions with identical "
             "complete exported instructions (normalizing only internal branch destinations to instruction "
             "indices) prove folding and supply no name. Calls, data addresses, constants and registers "
             "remain exact; neither name nor size similarity enters this negative test. Pure, thunk, destructor and weak or "
             "unlabelled slots supply no ordinary function identity. Tiny bodies and the complete setter "
             "pattern retain their original negative filters. Growth retains the two-distinct-named-function "
             "requirement even for registry identities: registry proves a class, not unchecked slot order. "
             "A proved folded body also withdraws any older seed or registry name and rebuilds its descendants. "
             "All choices are recomputed within each hold-out.", "",
             "Unexplained disagreements leave the physical function unnamed and remove whole weaker "
             "table ties by number of distinct agreeing named functions other than the disputed function. Equal support withdraws both; "
             "evidence precedence does not break that tie. Descendants are rebuilt after withdrawal. "
             "Tables below include registry identities; names count unique Windows addresses, including "
             "the remaining independent anchors. Iteration zero is the first pass; the last row confirms stability.", ""]
    lines += client.table(["Iteration", "Client tables", "Dedicated tables", "Client names", "Dedicated names",
                           "Client class-rule names", "Dedicated class-rule names"],
                          [(r["iteration"], r["tables"][CLIENT], r["tables"][DED], r["names"][CLIENT],
                            r["names"][DED], r["class_names"][CLIENT], r["class_names"][DED]) for r in iterations])
    lines += ["", "Fixed-point remeasurement uses the unchanged ledger/citation/console/fifth truth pools. "
              "Distinct checks count each image/address once across all trials. Lifetime requires at least "
              "30 distinct checks and 99% in every nonempty trial; receiver members require 100.", ""]
    for rule in ("slots", "shared", "lifetime"):
        final = validation[rule]
        lines += [f"`{rule}`: {final['distinct_checks'][rule]:,} distinct checks; "
                  f"{'admitted' if rule in enabled else 'quarantined'}.", ""]
    lines += client.table(["Image", "Reason", "Unnamed slot occurrences", "Distinct Windows functions"],
        [(im, reason, sum(r["image"] == im and r["reason"] == reason for r in slots),
          len({r["address"] for r in slots if r["image"] == im and r["reason"] == reason}))
         for im in (CLIENT, DED) for reason in sorted({r["reason"] for r in slots})])
    lines += ["", "`table layout not reconciled` includes a registry-proven class whose slot count, ABI "
              "special slots or established-slot constraints do not permit a whole-table correspondence. "
              "A numeric class identity alone supplies no unchecked slot names.", ""]
    grouped = collections.defaultdict(set)
    for r in disagreements:
        grouped[r["image"], r["reason"]].add(r["address"])
    lines += ["", "Disagreements observed while reaching the fixed point (unique functions per reason):", ""]
    lines += client.table(["Image", "Reason", "Functions"], [(im, reason, len(ps))
                          for (im, reason), ps in sorted(grouped.items())])
    removed = {(im, va, key) for im, va, key, reason, _ in rejected if reason == "shared-slot"}
    lines += ["", f"Removed table ties from unexplained shared-slot disagreements: {len(removed):,}. "
              "The private class-evidence JSON retains every slot, support count and rejected candidate.", ""]
    lines += client.table(["Image", "Windows table", "ELF class", "ELF table"],
                          [(im, hx(va), cls, hx(eva)) for im, va, (cls, eva) in sorted(removed)])
    return "\n".join(lines)


def class_reach(members, rows, reach, baseline=None):
    same = {int(r["address"], 16) for r in rows if r["kind"] == "same"}
    if baseline is not None:
        same &= {int(r["address"], 16) for r in baseline if not r["body"]}
    virtual = {p for _, ps, _ in members.matcher.windows.get(CLIENT, []) for p in ps}
    receiver = {p for im, p in reach if im == CLIENT}
    return dict(same=len(same), virtual=len(same & virtual), receiver=len(same & receiver),
                overlap=len(same & virtual & receiver), remainder=len(same - virtual - receiver))


def class_summary(members, tied, rows, reach, bridge_only, baseline=None, baseline_hash=""):
    lines = ["", "## Class growth and receiver evidence", "",
             "Growth keeps the original ledger, citation, console and seed-150 fifth hold-outs. "
             "Every trial rebuilds class identities and all their descendants from its remaining "
             "anchors. Registry identities contain no withheld function answers. `slots` needs two "
             "distinct eligible named functions at corresponding normalized slots, a unique complete "
             "table and agreement at every eligible known slot, including propagated slots. "
             "Unlike the earlier diagnostic fitter, one named slot plus a constructor is insufficient.", "",
             "`slots` retains the earlier single-table filter when `shared` is disabled. When admitted, "
             "`shared` permits inherited implementations only after whole-table slot consensus, with "
             "independent folded-body exclusions applied before matching. Registry-backed slot naming "
             "keeps its existing filter. "
             "Lengths and class-name similarity never supply positive identity evidence.", "",
             "The archived unfiltered fifth audit's two leaf failures are client 0x0068AED0 "
             "(a portal manager reference accessor versus an event type accessor) and dedicated "
             "0x005386B0 (a mod reference accessor versus a console type accessor). Fresh inspection "
             "of both instruction exports shows the same four-byte body: load EAX from ECX+4, "
             "then return. Their distinct ELF identities describe folded aliases, rather than "
             "evidence for choosing one name. Both are excluded before matching by the 16-byte "
             "minimum. Current validation uses the unchanged round-4 truth pools; the historical "
             "16/18 result is not substituted for a current measurement.", "",
             "`inheritance` requires an incoming-receiver call to an established base constructor "
             "before installation of the derived primary table. ELF typeinfo must attest a public, "
             "nonvirtual base at offset zero. The unique candidate must reconcile the whole slot "
             "count and every eligible named slot. Unknown adjustments and multiple candidate "
             "classes abstain. `lifetime` names only uniquely shaped default constructors (zero "
             "explicit argument bytes) and distinct nondeleting destructor bodies reached on this "
             "from an attested destructor slot. MSVC flag-taking deleting wrappers are not assigned "
             "an ELF D0 identity. Same-address C1/C2 or D1/D2 aliases are one choice. Admission needs "
             "at least 30 distinct hold-out checks in addition to 99% in every nonempty trial.", "",
             "`members` compares exact first-block receiver caller sets within an established class, "
             "requires a single nonvirtual ELF member and no other direct receiver callers in either "
             "image, and never seeds itself unless admitted. It needs 100 distinct hold-out "
             "checks as well as 99% in every nonempty trial. Repeated appearances of a key do not "
             "count twice. Entry-block instruction tracing models "
             "MSVC ECX and ELF stack receivers, saved registers and stack spills. It stops at branches "
             "and unmodelled writes; hidden-result and adjusted-subobject cases are unverified. "
             "Indirect calls and later blocks supply no positive receiver evidence. The complete "
             "exported direct-call and tail-jump graph supplies the negative caller constraints.", "",
             "`bridge` transfers only independently admitted class-derived dedicated names through "
             "same/layout/minor ledger pairs, with at least 16 bytes in both PE images and neither "
             "body excluded as a setter or folded implementation. Disjoint established "
             "class-slot identities with alternative peers veto a pair without renaming either body. "
             "It has its own hold-out gate; "
             "the broader `pair` rule remains separately measured. The ledger is never rewritten.", "",
             "Anonymous-namespace demangled labels can repeat across translation units. Class "
             "counts use the ELF table header's typeinfo identity (or the containing `_ZTV` symbol "
             "for runtime library tables without static typeinfo), keeping those classes distinct "
             "and grouping secondary address points of the same class. Name-scoped lifetime, "
             "inheritance and receiver rules abstain on ambiguous displayed labels.", "",
             "| Image | Rule | Distinct classes | Demangled labels | Tables |", "| --- | --- | ---: | ---: | ---: |"]
    for im in (CLIENT, DED):
        for rule in ("registry", "slots", "inheritance"):
            selected = [(key, va) for image, va, key, r in tied if image == im and r == rule]
            ids = {members.class_ids.get(key, key) for key, _ in selected}
            lines.append(f"| {im} | {rule} | {len(ids):,} | {len({key[0] for key, _ in selected}):,} | {len(selected):,} |")
    lines += ["", f"Linux has {len({members.class_ids.get(key, key) for key in members.matcher.tables}):,} classes with "
              "symbolized, fully labelled table layouts; these are identities, not new recovered bodies.", "",
              f"Client functions named only with the dedicated class bridge enabled: {len(bridge_only):,}. "
              "This counter reruns inference with bridge and general pair transfer disabled, so it "
              "also counts any otherwise-unreachable descendants.", "",
              "### Reach and limits", ""]
    if baseline is not None:
        lines += ["Reach is measured against the originally untied `same` subset in the explicitly "
                  f"supplied `--reach-bodies` baseline (SHA-256 `{baseline_hash}`). This frozen "
                  "input is copied under `out/` before regenerating bodies; it is never reread "
                  "from the evolving output table. Reproduce this report by adding "
                  "`--reach-bodies out/name-map/class-reach-baseline.csv` to the name-map commands. "
                  "The baseline can be restored read-only with "
                  "`git show 31d93380:docs/tracks/client/bodies.csv > out/name-map/class-reach-baseline.csv`.", ""]
    counts = class_reach(members, rows, reach, baseline)
    lines += [f"Of the {counts['same']:,} `same` functions, {counts['virtual']:,} occur in a "
              f"discovered client class table; {counts['receiver']:,} are eligible first-block receiver-call "
              "callees of currently named members of an established class (before Linux uniqueness). "
              f"Their overlap is {counts['overlap']:,}; "
              f"{counts['remainder']:,} have neither form of evidence in these exports.", "",
              "The last count is an unresolved remainder, **not** a count of proved free functions, "
              "static members or template instantiations. Unnamed nonvirtual members, later basic "
              "blocks, indirect calls and inlining are also in that remainder. No sound analysis can "
              "classify their source-level roles from absence of a table/receiver edge. Free/static "
              "functions lack the required instance receiver and cannot be named by these rules; "
              "template instantiations can be virtual or nonvirtual members and are not categorically "
              "out of reach. The exact number in each source-level category remains unknown. "
              "Full class, validation, disagreement, bridge-veto and receiver-candidate tables are "
              "retained in `out/name-map/class-evidence.json`.", ""]
    return "\n".join(lines)


def make_summary(output, candidates, seeds, proposals, conflicts, measurements, enabled,
                 counts, windows, linux, root, export, function_list, binary, client_image, dedicated_image,
                 rows, calls, funcs, console_relations=(), vtable_stats=({}, [], []), pair_audit=(), pair_slots=(),
                 bindings=(), target_checks=(), registry=(), growth_diagnostics=True):
    lines = ["# Client function names", "", "Generated by `python3 tools/tracks/name_map.py`; do not edit by hand.", "",
             "One row per original `BF2.exe` function with an established Linux ia-32 server function. "
             "Names are copied verbatim from the server ledger, including same-address aliases. "
             "A name tie does not establish source equivalence, testing or gameplay coverage.", "",
             f"Accepted: {len(output):,} client functions. Quarantined: {len({p.key for p in candidates}):,} "
             "client functions (possibly multiple candidate rows). Evidence precedence selects the "
             "displayed reason only; two distinct admitted ELF candidates suppress the function entirely.", "",
             "## Evidence", "",
             "`ledger` uses an exact existing Linux name, including exact same-address aliases. "
             "Rows marked `skipped` are not individually verified and supply neither anchors nor validation truth. "
             "`citation` parses definition/declaration/macro-attached source comments with explicit client "
             "or dedicated and ELF labels, matching parallel lists of known function entries. Bare PE labels, "
             "ranges, unequal lists, offsets and callee prose are dropped. List counts are checked "
             "inside each attached comment; unrelated one-sided citations elsewhere in a file do not "
             "suppress valid pairs. `rtti` reads primary MSVC RTTI "
             "tables and ELF `_ZTV` symbols, collapses the GCC destructor pair, reverses contiguous exact "
             "overload groups, and requires equal whole-table counts and agreement at every known slot. "
             "Destructors, template RTTI names, secondary bases and adjustment thunks are excluded. "
             "`string` requires at least two distinct identical string hashes to identify the same pair, "
             "each referenced by only one function in each image (at least four characters). Single-string "
             "matches failed the agreement gate and remain candidates only; the diagnostic trial below "
             "shows their agreement. Literal text is never emitted. `calls` uses equal-length lists "
             "of distinct direct callees in instruction-address order of first use, with agreement at "
             "every known callee, iterating to a fixed point. Indirect calls and tail jumps do not enter "
             "the lists; direct calls to thunks retain the thunk. `pair` transfers only same/layout/minor "
             "client-ledger counterparts from established dedicated functions; `via` records the dedicated "
             "address, evidence class and that pair's evidence locator. Propagation is rebuilt after a "
             "conflict, so descendants of revoked anchors cannot survive.", ""]
    if not growth_diagnostics:
        lines[8:8] = ["`--skip-growth-diagnostics` omits only the post-gate single-string, "
                      "unfiltered-registry and unfiltered-pair controls with grown anchors. "
                      "Every standard admission gate, ledger/citation/console/fifth hold-out, "
                      "fixed-point remeasurement and lifetime check still runs. Candidate inventories "
                      "remain available. The omitted controls cannot admit names.", ""]
    lines += ["`console` joins an exact public console spelling unique within each PE image and "
              "the Linux table. It checks all 33 MSVC slots against 34 ELF slots in the declaration "
              "order of `ConsoleObjectBase.h` and the hook overrides in `ConsoleObjectMacro.h`. "
              "The two leading GCC destructor slots become one MSVC slot; destructors are excluded "
              "from cross-ABI naming. Every slot identity is checked against the ELF symbol, using "
              "the table address rather than an anonymous class number as its identity. A bound "
              "target additionally requires one direct call/tail target in the client executor, no "
              "computed receiver dispatch, and the Linux table's proved sole direct target. "
              "Raw call/operand evidence makes no field-name claim. Many Linux members can share "
              "one folded PE body: every relation is retained in `out/name-map/console-pairs.csv`, "
              "but multiple distinct ELF addresses make no single-address name prediction or holdout "
              "check. No representative name is guessed, and folding is not a conflict.", ""]
    lines += ["`vtable` reads read-only code-pointer arrays stored through object registers, "
              "bounded by the next referenced data label or non-function pointer. RTTI is not needed. "
              "It requires a unique whole ELF table/sub-table, equal slot counts after GCC destructor "
              "collapse and MSVC contiguous-overload reversal, and no contradictory eligible established slot. "
              "The diagnostic anchor-only fitter requires two distinct established function slots, or "
              "one plus an independently tied constructor/destructor of that class. Accepted naming "
              "instead requires the independent registry chain described below. Pure slots require identified purecall bodies; "
              "unproved adjustment thunks reject a table. Destructors and thunks supply no new names. "
              "Shared-slot contradictions revoke whole weaker tables (equal-strength ties both withdraw). "
              "Every propagation round recomputes these constraints. No class-name or size similarity "
              "selects a table.", ""]
    selected = collections.Counter(p.evidence for p in output)
    produced = collections.Counter(p.evidence for p in {p for p in proposals if p.image == CLIENT})
    quarantined = collections.Counter(p.evidence for p in candidates)
    lines += client.table(["Class", "Selected client pairs", "Admitted proposals (overlap)", "Quarantined rows", "Use"],
                          [(e, selected[e], produced[e], quarantined[e], "accepted" if e in enabled or e in CLASSES[:2] else "candidates only") for e in CLASSES])
    lines += ["## Measured agreement", "",
              "Hold out all ledger seeds and all citation seeds in separate runs. Remove overlapping "
              "seeds at each withheld image/address as well. Independently cited dedicated functions "
              "remain available when testing client pair transfers; client labels are never transferred "
              "back to the dedicated image. Once console is admitted, its established pairs also form "
              "a separate holdout for the other classes and join the random-fifth truth pool. Remove "
              "all console anchors at withheld keys before downstream propagation; console's own "
              "independent predictions are scored directly only against ledger/citation truth. "
              "A random fifth of the unique established keys (Python Random seed 150) tests table growth, "
              "lifetime, receiver calls and transfers as well as the original calls/vtable/pair rules. "
              "Score each class before evidence precedence; "
              "within-class conflicting predictions abstain. Produced counts include both Windows images; "
              "checked counts are intersections with withheld truth, and agreeing means the identical ELF "
              "address. These are observed agreement rates on known functions, not a statistical proof "
              "for unknown functions. A derived class needs at least one checked prediction and at least "
              "99% agreement in every nonempty trial. Zero checks is unvalidated. Classes failing that "
              "gate are quarantined and cannot seed any downstream matches. Classes are tested in "
              "console/rtti/string/vtable/slots/shared/inheritance/lifetime/members/bridge/calls/pair order, "
              "using only already-admitted classes, then the combined "
              "configuration is checked until stable. Earlier configurations remain visible below.", ""]
    lines += ["Ledger and citation seeds are also checked directly against one another before "
              "overlaps are masked for derived-class validation. These direct checks evaluate "
              "independent evidence, while masking prevents their answers from leaking into "
              "the propagation trials.", ""]
    lines += client.table(["Enabled classes", "Holdout", "Class", "Pairs produced", "Checked", "Agreeing", "Agreement"],
                          [(config or "none", trial, e, n, checked, ok, f"{100 * ok / checked:.3f}%" if checked else "unmeasured")
                           for config, trial, e, n, checked, ok in measurements])
    found, tied, rejected = vtable_stats
    lines += ["## Class tables without RTTI", ""]
    lines += ["[class-registry.csv](class-registry.csv) records independently decoded registration chains. "
              "Each chain compares the exact numeric class ID and registration-name bytes (only their hash "
              "is published), follows the factory's direct constructor call and the table it installs. "
              "The ELF factory and constructor symbols must agree with that table's `_ZTV` class. "
              "Registry names are never converted into guessed C++ names. ClassRegInfo field offsets "
              "are decoded separately for MSVC and libstdc++; string constructor/copy provenance is "
              "tracked without copying STL layouts. Ambiguous chains and constructors writing multiple "
              "primary address points abstain. A registry anchor selects only that class's table, and "
              "still needs the complete slot-count, destructor, overload, pure-slot and thunk checks. "
              "Only independently registry-established classes supply `vtable` predictions. The previous "
              "anchor-only table fitter remains available for diagnostic use, but supplies no production "
              "name proposals. Registry anchors remain available when function names are held out; they contain no "
              "withheld slot answers. The same 99% gate governs these slot predictions.", ""]
    lines += ["Virtual-table naming, like pair transfer, abstains on PE bodies shorter than 16 bytes "
              "before consulting names. The unfiltered diagnostic below keeps its disagreements visible. "
              "The inspected failures are four-byte field getters shared with independently established "
              "console and event methods: dedicated 0x005386B0, 0x0055B970, 0x0055B920 and client "
              "0x0068AED0. A registry proves a class, but does not make a folded physical function "
              "have one ELF identity. Tiny functions provide neither slot-name anchors nor predictions; "
              "all table boundaries, slot counts and non-tiny constraints still apply. Length is a "
              "negative filter, never positive identity evidence.", ""]
    lines += ["A second negative filter recognizes complete six-instruction MSVC single-field setters: "
              "frame setup, load argument one into EAX, store EAX through ECX plus a constant field "
              "offset, restore the frame, return popping four bytes. It excludes the whole pattern "
              "independently of names and addresses. Client 0x00729130 is a 16-byte instance shared by "
              "the ObjectManager table's `setDrawStats(int)` and the ledger's "
              "`Player::setFailedExitAtTick(unsigned int)`, both writing +0x14C in the PE. The dedicated "
              "counterpart 0x0047BEF0 is byte-identical. Neither source identity is disproved; the "
              "physical setter supplies no unique ELF prediction. The unfiltered diagnostic disables "
              "both negative filters and does not admit its results.", ""]
    lines += client.table(["Image", "Registry chains", "Distinct established classes"], [
        (im, sum(r["image"] == im for r in registry), len({r["class"] for r in registry if r["image"] == im}))
        for im in SUBDIRS])
    lines += client.table(["Image", "Tables found", "Accepted tables", "Candidate tables (fixed point)", "Candidate functions (overlap)"], [
        (im, found.get(im, 0), sum(r[0] == im for r in tied) if "vtable" in enabled else 0, sum(r[0] == im for r in tied),
         len({p for image, _, _, relations, _ in tied if image == im for p, _ in relations})) for im in (CLIENT, DED)])
    lines += [f"{len(rejected):,} table rejections with sufficient anchors contradict an established or shared slot. "
              "Rejected ties supply no names. Counts below group the rejected slot relationships; "
              "every table, class and slot is retained in `out/name-map/vtable-conflicts.csv`. "
              "Candidate counts describe exploratory propagation and do not authorize body ties.", ""]
    grouped = collections.defaultdict(lambda: (set(), set()))
    for im, va, (_, eva), reason, detail in rejected:
        for d in detail:
            p, e = (d[1], d[2]) if reason == "established-slot" else (d[0], d[1])
            targets, tables = grouped[im, p, reason]
            targets.add(e)
            tables.add(va)
    lines += client.table(["Image", "PE function", "Reason", "Rejected ELF identities", "Affected tables"], [
        (im, hx(p), reason, ";".join(hx(e) for e in sorted(es)), len(ts))
        for (im, p, reason), (es, ts) in sorted(grouped.items())])
    lines += ["## Pair transfer audit", "",
              "The unfiltered diagnostic repeats pair transfer without the minimum-body filter, "
              "using the final admitted anchors. It does not admit its results. Both candidates for "
              "every disagreement are below. A byte-identical small getter can implement unrelated "
              "methods at one folded PE address; neither its client ledger name nor the console "
              "slot name is thereby disproved. The transfer cannot choose a unique ELF identity. "
              "Pair transfer now abstains on client bodies shorter than 16 bytes before inspecting "
              "names, then must pass the same 99% hold-out gate. Length is a negative filter, never "
              "positive identity evidence. Exact decoded console-slot owners also veto a pairing when "
              "the owner sets are disjoint and each has an alternative peer in the other image. "
              "This records a contradicted client-ledger pairing without rewriting that ledger. "
              "Folded slots retain every owner; no name is chosen from a disjoint set.", ""]
    if not growth_diagnostics:
        lines += ["The unfiltered pair control was not run in this report "
                  "(`--skip-growth-diagnostics`); the empty table below is not a zero-disagreement result.", ""]
    lines += client.table(["Holdout", "Client", "Dedicated", "Bytes", "Transferred candidate", "Held-out candidate", "Binary finding"], pair_audit)
    lines += [f"{len(pair_slots):,} ledger pairings are excluded by contradictory console-slot ownership:", ""]
    lines += client.table(["Client", "Ledger dedicated", "Client slot identity and actual dedicated peers", "Ledger peer's identity and actual client peers"], pair_slots)
    lines += ["## Console registrations", "",
              "Registration and source counts include all decoded classes, even when their functions "
              "are folded or outside the client ledger. Source matching is exact and case sensitive; "
              "duplicates and incompatible type/argument shapes abstain. Public spellings missing "
              "from source invocations are listed in [the body summary](bodies-summary.md#client-bindings-without-a-source-invocation).", ""]
    lines += client.table(["Image", "Bindings", "Unique Linux class ties", "Compatible source invocations", "Neither"], [
        (im, len(rs), sum(bool(r["linux_class"]) for r in rs), sum(bool(r["file"]) for r in rs),
         sum(not r["linux_class"] and not r["file"] for r in rs))
        for im in (CLIENT, DED) for rs in [[r for r in bindings if r["image"] == im]]])
    relation_groups = collections.defaultdict(set)
    for im, p, e, _, _ in console_relations:
        relation_groups[im, p].add(e)
    lines += client.table(["Image", "Slot/target relations", "Distinct PE functions", "Folded functions with multiple ELF identities"], [
        (im, sum(r[0] == im for r in console_relations), sum(k[0] == im for k in relation_groups),
         sum(k[0] == im and len(v) > 1 for k, v in relation_groups.items())) for im in (CLIENT, DED)])
    lines += ["## Independent bound-target checks", "",
              "These predictions use exact console registrations and the Linux executor's sole proved direct call. "
              "Truth uses only ledger, explicit citation and corroborated string evidence, before console, "
              "class-table, call or pair propagation. The dedicated image is decoded with the same rule. "
              "Registration counts and distinct physical-target counts are separate; repeated bindings are "
              "not extra independent checks. Conflicting truth abstains. Every nonempty combined image check "
              "also participates in the 99% console gate.", ""]
    lines += client.table(["Image", "Truth", "Eligible registrations", "Distinct targets", "Checked registrations",
                           "Checked target pairs", "Agreeing target pairs"], target_checks)
    skipped = [r for r in rows if r["symbol"] and r["status"] == "skipped"]
    lines += [f"{len(skipped):,} named client rows marked `skipped` are excluded uniformly.", ""]
    if any(r["address"] == "0x0045D330" for r in skipped):
        lines += ["The original console/ledger check was 2/3: client 0x0045D330 was labelled "
              "`dice::hfe::SquadManager::setCommanderOverheadCamZoomMode(int, bool)` (ELF 0x0811E440). "
              "Its 172-byte body instead opens a stream, constructs a string stream, calls 0x0045D1B0, "
              "writes and releases the stream, then compares the write count. The `reservedSlots.save` "
              "executor at 0x0043F311 calls it without stack arguments. This agrees with Linux "
              "`dice::hfe::ReservedSlots::save()` at 0x080BA0C0 and the explicit source body in "
              "`Game/GameServer/ReservedSlots.cpp`. It is a wrong unverified ledger name, not a folded "
              "leaf. The imported ledger and source are unchanged; no size filter or address exception "
              "is used to improve this class's agreement.", ""]
    lines += ["Console's independent checks are sparse; the table reports their exact denominators. "
              "Passing this observed-agreement gate does not prove every unknown pair. "
              "Folded functions can also have non-console aliases, so absence of a held-out alias "
              "from the console relation is not scored as a false single-name prediction.", ""]
    lines += ["## Inputs and regeneration", "",
              "Only the two explicitly named PE files and the ELF are opened. All inputs are read-only; "
              "exports and Ghidra projects belong under `out/`. Server status/evidence columns do not "
              "participate in naming and may evolve independently.", "",
              "Set `BF2_LINUX_SERVER_DIR` to the Linux server folder (containing `bin/ia-32/bf2`) "
              "and `BF2_RETAIL_GAME_DIR` to the original Windows 1.50 image folder. "
              "`--binary`, `--client-image` and `--dedicated-image` override those inputs. "
              "No installation path is assumed. `--functions` defaults to `BF2exe/functions.tsv` "
              "under `--export`.", ""]
    def display(path):
        if not path.is_absolute():
            return str(path)
        try:
            return str(path.relative_to(root))
        except ValueError:
            return "<supplied path>"
    inputs = [("Client function list", function_list), ("Feature exports", export), ("Linux image", binary),
              ("Client image", client_image), ("Dedicated image", dedicated_image)]
    configured = {"Linux image": "$BF2_LINUX_SERVER_DIR/bin/ia-32/bf2 (or --binary)",
                  "Client image": "$BF2_RETAIL_GAME_DIR/BF2.exe (or --client-image)",
                  "Dedicated image": "$BF2_RETAIL_GAME_DIR/Bf2_w32ded.exe (or --dedicated-image)"}
    lines += client.table(["Input", "Path"], [(label, configured.get(label, display(path))) for label, path in inputs])
    lines += ["The repository inputs are `docs/tracks/client/ledger.csv`, `docs/tracks/bf2/ledger.csv` "
              "and production comments under `Code/`. For each image use Ghidra headless with:", "", "```text",
              "analyzeHeadless <private-project-dir> <project> -import <image> -max-cpu 4 \\",
              "  -scriptPath tools/tracks/ghidra -postScript ExportFunctions.java <export>/<subdir> \\",
              "  -postScript ExportNameMap.java <export>/<subdir>", "```", "",
              "For existing fully analyzed projects replace `-import` with `-process <image> -noanalysis "
              "-readOnly`. Subdirectories are BF2exe, Bf2_w32ded and bf2. Required feature files are "
              "image.tsv (image/language/base), calls.tsv (entry/callees) and strings.tsv (hash/entry). "
              "The supplied function list is a separate input. A partial client feature export is refused.", "",
              "Export class-table boundaries and vptr stores from both PE projects, also read-only:", "",
              "```text",
              "analyzeHeadless out/name-map/projects client -process BF2.exe -noanalysis -readOnly \\",
              "  -scriptPath tools/tracks/ghidra -postScript ExportClassTables.java out/name-map/exports/BF2exe",
              "analyzeHeadless out/name-map/projects dedicated -process Bf2_w32ded.exe -noanalysis -readOnly \\",
              "  -scriptPath tools/tracks/ghidra -postScript ExportClassTables.java out/name-map/exports/Bf2_w32ded",
              "```", "",
              "Registry decoding also needs the symbolized ELF's instructions and installed tables. "
              "Export them from its read-only project in this order:", "", "```text",
              "analyzeHeadless out/name-map/ghidra/server-project bf2 -process bf2 -noanalysis -readOnly \\",
              "  -scriptPath tools/tracks/ghidra \\",
              "  -postScript ExportConsoleInstructions.java out/name-map/exports/bf2/console-instructions.tsv \\",
              "  -postScript ExportClassTables.java out/name-map/exports/bf2 \\",
              "  -postScript ExportFunctions.java out/name-map/exports/bf2",
              "```", "",
              "For each of the three programs also run `-postScript ExportClientClassify.java <export>/<subdir>`. "
              "It exports exact function ranges, outside-function references (including interior destinations), "
              "and the program's image name, architecture and SHA-256. Both classification tools compare "
              "that identity with the original image before using the exports. Literal strings are not exported.", "",
              "After client import, supplement positive-size ledger entries in the private project "
              "before exporting again:", "", "```text",
              "analyzeHeadless <private-project-dir> <project> -process BF2.exe -noanalysis \\",
              "  -scriptPath tools/tracks/ghidra \\",
              "  -preScript SeedNameMapFunctions.java docs/tracks/client/ledger.csv \\",
              "  -postScript ExportFunctions.java <export>/BF2exe \\",
              "  -postScript ExportNameMap.java <export>/BF2exe", "```", "",
              "Repeat that supplementation for Bf2_w32ded.exe with "
              "`-preScript SeedNameMapFunctions.java docs/tracks/client/ledger.csv dedicated`, "
              "exporting to Bf2_w32ded. Entries already contained in another function and "
              "zero-size rows are not turned into invented independent bodies. Ghidra 12.1.4 "
              "with x86:LE:32:default supplied these feature exports; function counts exclude "
              "external functions. Both PE images expose only one supported primary RTTI class, "
              "so RTTI provides no checked engine pairs.", "",
              "Console extraction uses the same read-only projects and never overwrites the earlier "
              "exports. First export `console-instructions.tsv` with `ExportConsoleInstructions.java`. "
              "For each PE, establish CRT/vtable entries and repeat the export with that entry list:", "",
              "```text",
              "python3 tools/tracks/console_bindings.py --seed-entries Bf2_w32ded.exe > out/name-map/dedicated-console-entries.txt",
              "analyzeHeadless out/name-map/projects dedicated -process Bf2_w32ded.exe -noanalysis -readOnly \\",
              "  -scriptPath tools/tracks/ghidra -postScript ExportConsoleInstructions.java \\",
              "  out/name-map/exports/Bf2_w32ded/console-instructions.tsv out/name-map/dedicated-console-entries.txt",
              "python3 tools/tracks/console_bindings.py", "```", "",
              "The optional entry list comes only from actual `_initterm` ranges and console vtables "
              "identified by their two name accessor instruction bodies. Ghidra creates those functions "
              "and direct callees in memory and discards changes on close. `console-calls.tsv` supplements "
              "missing call-list entries without replacing any earlier function's call list. "
              "The dedicated image needs supplementation; all client registrations already have entries. "
              "Console constructors are read with constant propagation across register copies and known "
              "base-constructor stores. Calls clobber volatile registers; unknown writes and branches "
              "discard values. Actual CRT initializer order supplies defaults, including static versus "
              "lowercase-first dynamic prefixes. Unknown metadata refuses generation.", "",
              "```text", "python3 tools/tracks/name_map.py " +
              ("" if growth_diagnostics else "--skip-growth-diagnostics ") + f"--export {display(export)} \\",
              f"  --functions '{display(function_list)}'",
              "python3 tools/tracks/class_registry.py", "python3 tools/tracks/client_classify.py",
              "python3 tools/tracks/client_bodies.py", "python3 tools/tracks/class_slots.py",
              "python3 tools/tracks/untied_report.py",
              "python3 tools/tracks/progress.py", "```", ""]
    lines += client.table(["Image", "Exported functions", "Primary RTTI class names"],
                          [(image, counts[image], len(linux) if image == "bf2" else len(windows[image])) for image in SUBDIRS])
    missing = [r for r in rows if int(r["address"], 16) not in calls[CLIENT]]
    lines += [f"The supplied Ghidra list contains {len(funcs):,} entries; the imported client ledger "
              f"contains {len(rows):,} rows. After supplementation, {len(missing):,} ledger rows "
              f"({sum(int(r['size']) == 0 for r in missing):,} with size zero; "
              f"{sum(int(r['size']) > 0 for r in missing):,} with positive size, "
              f"{sum(int(r['size']) for r in missing):,} bytes) are not distinct Ghidra entries. "
              "They can still receive direct ledger/citation names, but no call list is fabricated "
              "for an interior or unestablished entry. Ghidra function boundaries, not next-entry size "
              "approximations, determine call and string ownership. String hashes reflect defined "
              "strings and their instruction references; incomplete string recognition can affect "
              "uniqueness, which is one reason independent holdouts are required.", ""]
    lines += ["## Conflicts", "", f"{len(conflicts):,} Windows functions have competing admitted candidates. "
              "Both images are listed because a dedicated conflict can suppress a client transfer.", ""]
    lines += client.table(["Image", "Address", "ELF candidates and evidence"],
                          [(im, hx(a), "; ".join(f"{hx(p.elf)} {p.evidence} ({p.via})" for p in sorted(ps)))
                           for (im, a), ps in sorted(conflicts.items())])
    lines += ["## Limits and next evidence", "",
              "Quarantined classes are exploratory and must not be joined into body coverage. "
              "Disposable `names-candidates.csv` and `console-pairs.csv` are written under `out/name-map/`; "
              "their counts are retained here, and --check does not read or require either file. "
              "Single-string proposals also remain quarantined even though corroborated strings pass. "
              "Primary-table-only RTTI intentionally leaves multiple-inheritance and destructor identity "
              "unresolved; platform-dependent virtual declarations can prevent whole-table reconciliation. "
              "The most useful next evidence is exact metadata from handwritten source binding classes "
              "and their receiver/argument/field data flow, followed by definition-level client/ELF "
              "address pairs for independent validation. Many missing macro names have handwritten "
              "implementations; others differ in prefix case or shape. Those cases need explicit "
              "source evidence rather than normalization or guessed wrappers. General call-order and "
              "single-string matches remain subject to the same 99% gate.", ""]
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=client.REPO)
    parser.add_argument("--export", type=Path, default=Path("out/name-map/exports"))
    parser.add_argument("--functions", type=Path,
                        help="client entries (default: BF2exe/functions.tsv under --export)")
    parser.add_argument("--reach-bodies", type=Path,
                        help="frozen original bodies.csv for reach analysis of its untied same subset")
    parser.add_argument("--binary", type=Path, help="Linux ia-32 image; defaults to $BF2_LINUX_SERVER_DIR/bin/ia-32/bf2")
    parser.add_argument("--client-image", type=Path, help="client PE; defaults to $BF2_RETAIL_GAME_DIR/BF2.exe")
    parser.add_argument("--dedicated-image", type=Path, help="dedicated PE; defaults to $BF2_RETAIL_GAME_DIR/Bf2_w32ded.exe")
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--skip-growth-diagnostics", action="store_true",
                        help="omit post-gate unfiltered controls; retain all standard and fixed-point hold-outs")
    args = parser.parse_args(argv)
    require_input(parser, args, "--binary", "BF2_LINUX_SERVER_DIR", "bin", "ia-32", "bf2")
    require_input(parser, args, "--client-image", "BF2_RETAIL_GAME_DIR", CLIENT)
    require_input(parser, args, "--dedicated-image", "BF2_RETAIL_GAME_DIR", DED)
    args.functions = args.functions or args.export / "BF2exe/functions.tsv"
    try:
        outputs = generate(args.root, args.export, args.client_image, args.dedicated_image, args.binary,
                           args.functions, args.reach_bodies, not args.skip_growth_diagnostics)
        valid = True
        for name, text in outputs.items():
            intermediate = name in ("names-candidates.csv", "console-pairs.csv", "vtable-conflicts.csv", "class-evidence.json")
            if intermediate and args.check:
                continue
            path = args.root / ("out/name-map" if intermediate else "docs/tracks/client") / name
            if args.check:
                valid = client.check_text(path, text) and valid
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8")
        return 0 if valid else 1
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"name_map.py: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
