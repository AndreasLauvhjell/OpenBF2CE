"""Exact cross-image Memory-library identities for the Linux server ledger.

[CHOSEN, not recovered] bookkeeping. bf2_memory_ties.csv is an explicit identity
map, established from the ia-32 ELF instructions and the Memory.dll-addressed
source definitions. It is not a fuzzy name/namespace rewrite. Each entry pins
the ELF address, mangled symbol, complete instruction-byte digest, source file,
qualified signature and attached Memory.dll citation. These pins override generic
name matches, which lose the anonymous-namespace TU key in demangled signatures.
All must agree and exactly one source definition must exist. Constructor variants
are separate ELF rows. A failed pin reopens its row.

An empty memory_address pins an independently recovered ELF-only definition to
its attached ELF citation instead; it asserts no PE body or cross-image alias.
These matches measure available source bodies, not linkage into the bf2 target.
"""

import csv
import hashlib
import os
import re

import bf2_open
import srv_ledger as srv

TIES = os.path.join(os.path.dirname(__file__), "bf2_memory_ties.csv")
OPEN = {}


def signature(definition):
    return "::".join(bf2_open.full_components(definition)) + "(" + ",".join(
        definition["types"]) + ")" + (" const" if definition["const"] else "")


def match(rows, elf, parser, ties=None):
    """Pin source identity even when a generic matcher already claimed the row."""
    if ties is None:
        with open(TIES, newline="", encoding="utf-8") as f:
            ties = list(csv.DictReader(f))
    by_addr = {r["addr"]: r for r in rows}
    matches = []
    for tie in ties:
        addr = int(tie["address"], 16)
        row = by_addr.get(addr)
        if row is None:
            continue
        row.update(status="todo", file="", inferred=1, evidence="")
        if tie["mangled"] not in row["mangled"].split(" | "):
            continue
        offset = elf.offset(addr)
        if offset is None or hashlib.sha256(elf.data[offset:offset + row["size"]]).hexdigest() != tie["sha256"]:
            continue
        citation = (r"\bPE\s+" + re.escape(tie["memory_address"]) if tie["memory_address"] else
                    r"\bELF\s+" + re.escape(tie["address"])) + r"\b"
        definitions = [d for d in parser(tie["file"])[0] if d["file"] == tie["file"] and
                       signature(d) == tie["source_symbol"] and
                       re.search(citation, d["comment"], re.I)]
        if len(definitions) != 1:
            continue
        d = definitions[0]
        row.update(status="stop" if srv.bl.frontier_in(d["body"]) else
                   "chosen" if srv.CHOSEN in d["comment"] else "done",
                   file=d["file"], inferred=0,
                   evidence="memory-image" if tie["memory_address"] else "memory-elf")
        matches.append(row)
    return matches
