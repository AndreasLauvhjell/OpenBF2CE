"""Exact cross-image Memory-library identities for the Linux server ledger.

[CHOSEN, not recovered] bookkeeping. bf2_memory_ties.csv is an explicit identity
map, established from the ia-32 ELF instructions and the Memory.dll-addressed
source definitions. It is not a fuzzy name/namespace rewrite. Each entry pins
the ELF address, mangled symbol, complete instruction-byte digest, source file,
qualified signature and attached Memory.dll citation. All must agree and exactly
one source definition must exist. Constructor variants are separate ELF rows.

These matches measure available source bodies, not linkage into the bf2 target
or ABI/fidelity equivalence between images. Return-contract differences and
unknown Memory.dll signatures are deliberately absent from the map. They remain
open; a source body with similar effects is insufficient.
"""

import csv
import hashlib
import os
import re

import bf2_open
import srv_ledger as srv

TIES = os.path.join(os.path.dirname(__file__), "bf2_memory_ties.csv")
OPEN = {
    0x0804fea0: ("Callstack.cpp", "callstackModuleCount has an unattested parameter list; ELF getLoadedModules takes ModuleInfo*, int"),
    0x0804ff70: ("ChunkPools.cpp", "ELF getNextFreePool returns the selected head; source updateFreeList returns void"),
    0x080503e0: ("ChunkPools.cpp", "ELF internalAddNewPool returns bool; source setInternalPoolByIndex returns void"),
    0x08050710: ("Memory.cpp", "ELF pthread_self helper; source uses a different POSIX thread-id API; no cross-image identity proved"),
    0x08050720: ("Memory.cpp", "ELF callback is empty; source defaultErrorCallback reports and can terminate"),
    0x08051210: ("MemoryTrace.cpp", "ELF pthread_self helper; no separately cited matching source definition in this TU"),
}


def signature(definition):
    return "::".join(bf2_open.full_components(definition)) + "(" + ",".join(
        definition["types"]) + ")" + (" const" if definition["const"] else "")


def match(rows, elf, parser, ties=None):
    """Apply only fully validated map entries to previously open rows."""
    if ties is None:
        with open(TIES, newline="", encoding="utf-8") as f:
            ties = list(csv.DictReader(f))
    by_addr = {r["addr"]: r for r in rows}
    matches = []
    for tie in ties:
        addr = int(tie["address"], 16)
        row = by_addr.get(addr)
        if row is None or row["status"] != "todo":
            continue
        if tie["mangled"] not in row["mangled"].split(" | "):
            continue
        offset = elf.offset(addr)
        if offset is None or hashlib.sha256(elf.data[offset:offset + row["size"]]).hexdigest() != tie["sha256"]:
            continue
        definitions = [d for d in parser(tie["file"])[0] if d["file"] == tie["file"] and
                       signature(d) == tie["source_symbol"] and
                       re.search(r"\bPE\s+" + re.escape(tie["memory_address"]) + r"\b", d["comment"], re.I)]
        if len(definitions) != 1:
            continue
        d = definitions[0]
        row.update(status="stop" if srv.bl.frontier_in(d["body"]) else
                   "chosen" if srv.CHOSEN in d["comment"] else "done",
                   file=d["file"], inferred=0, evidence="memory-image")
        matches.append(row)
    return matches
