"""Pinned deliberate removals and linked runtime/library copies.

[CHOSEN, not recovered] bookkeeping. Each entry requires the exact ELF symbol,
instruction digest and evidence-file digest. Archived source additionally requires
one exact parsed definition. No archive enters an image's source manifest.
"""

import csv
import hashlib
import os

import bf2_memory
import srv_ledger as srv

TABLE = os.path.join(os.path.dirname(__file__), "bf2_omissions.csv")
OPEN_FACTS = os.path.join(os.path.dirname(__file__), "bf2_open_facts.csv")


def annotate_open(rows, elf, entries=None):
    """Attach inspected missing facts without changing any recovery status."""
    if entries is None:
        with open(OPEN_FACTS, newline="", encoding="utf-8") as f:
            entries = list(csv.DictReader(f))
    by_address = {r["addr"]: r for r in rows}
    for entry in entries:
        row = by_address.get(int(entry["address"], 16))
        if row is None or row["status"] != "todo" or row.get("mangled") != entry["mangled"]:
            continue
        offset = elf.offset(row["addr"])
        if offset is not None and hashlib.sha256(elf.data[offset:offset + row["size"]]).hexdigest() == entry["sha256"]:
            row["evidence"] = "open-fact: " + entry["missing"]


def apply(rows, elf, parser, entries=None, repo=srv.REPO):
    if entries is None:
        with open(TABLE, newline="", encoding="utf-8") as f:
            entries = list(csv.DictReader(f))
    by_address = {r["addr"]: r for r in rows}
    matched = []
    for entry in entries:
        row = by_address.get(int(entry["address"], 16))
        if row is None or row["status"] != "todo" or row.get("mangled") != entry["mangled"]:
            continue
        offset = elf.offset(row["addr"])
        if offset is None or hashlib.sha256(elf.data[offset:offset + row["size"]]).hexdigest() != entry["sha256"]:
            continue
        path = os.path.join(repo, entry["file"])
        if entry["file"]:
            if not os.path.isfile(path):
                continue
            with open(path, "rb") as f:
                if hashlib.sha256(f.read()).hexdigest() != entry["source_sha256"]:
                    continue
        if entry["status"] == "chosen":
            if not entry["file"].startswith("Code/Archive/NovintFalcon/") or not entry["source_symbol"]:
                continue
            definitions = [d for d in parser(entry["file"])[0]
                           if bf2_memory.signature(d) == entry["source_symbol"]]
            if len(definitions) != 1:
                continue
        elif entry["status"] != "library" or not entry["library"]:
            continue
        row.update(status=entry["status"], file=entry["file"], inferred=0,
                   library=entry["library"], evidence="pinned-exclusion: " + entry["note"])
        matched.append(row)
    return matched
