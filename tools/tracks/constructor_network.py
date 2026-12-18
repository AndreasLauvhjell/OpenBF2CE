#!/usr/bin/env python3
"""Inventory original gameplay replication reads and unresolved receiver/callee seams.

Constructor byte coverage is an inventory fact, not a proof of first-use ordering.
Record arrays, virtual return aliases,
component pointers and unexpanded callees remain explicit boundaries.
"""

import argparse
import collections
import csv
import functools
import hashlib
import io
from pathlib import Path

from constructor_defaults import ELF_SHA256, ROOT, STORE_KINDS, header_members
from constructor_reads import (constructor_effects, is_constructor, load_listing,
                               primary_ancestors, table_rows, template_receivers)
from constructor_stores import Image, extract


# Object bindings read from each init's +44 store and its typed source contract.
# Engine dispatch uses the common EngineBase subobject; derived engine overrides
# and component/physics return values still require separate lifetime inspection.
OBJECTS = {name + "Networkable": "dice::hfe::world::" + name for name in (
    "ControlPoint", "DestroyableObject", "DestroyableWindowsBundle", "FreeCamera",
    "GenericProjectile", "Item", "Kit", "OverheadCamera", "PlayerControlObject",
    "RotationalBundle", "SimpleObject", "Soldier", "Spring", "TargetObject", "TriggerableTarget")}
OBJECTS["EngineNetworkable"] = "dice::hfe::world::EngineBase"
SELF_SOURCES = {"dice::hfe::Player": "Code/BF2/Game/GameLogic/Player.h",
                "dice::hfe::SpawnGroup": "Code/BF2/Game/GameLogic/SpawnSystem/SpawnGroup.h",
                "dice::hfe::world::ScoreManager": "Code/BF2/Game/GameLogic/ScoreSystem/ScoreManager.h"}
BINDINGS = {"dice::hfe::" + name: cls for name, cls in OBJECTS.items()}
BINDINGS.update({cls: cls for cls in SELF_SOURCES})
ALIASES = {"ControlPointNetworkable": 0x58, "DestroyableWindowsBundleNetworkable": 0x58,
           "EngineNetworkable": 0x58, "TargetObjectNetworkable": 0x58}
RECORDS = {name: 0x54 for name in OBJECTS if name != "KitNetworkable"}
RECORDS.update(EngineNetworkable=0x5c, RotationalBundleNetworkable=0x58,
               SimpleObjectNetworkable=0x58, SpringNetworkable=0x58,
               Player=0x240, SpawnGroup=0x80, ScoreManager=0x1c8)
STAGES = {"init", "reset", "updateStateMask", "getNetUpdate", "getBaseLine"}
FIELDS = ("networkable", "stage", "entry", "object_class", "kind", "read_or_call",
          "offset", "width", "member", "constructor_coverage", "evidence", "status")


def covers(event, offset, width):
    if event["kind"] not in STORE_KINDS or event.get("conditional") or not event.get("width"):
        return False
    if event.get("range_start") is not None:
        start, end, stride = event["range_start"], event["range_end"], event["range_stride"]
        return (start <= offset and offset + width <= end and
                (stride <= event["width"] or (offset - start) % stride + width <= event["width"]))
    return (event.get("offset") is not None and not event.get("indexed") and not event.get("loop")
            and event["offset"] <= offset and offset + width <= event["offset"] + event["width"])


def coverage(chains, offset, width):
    if offset is None or not width or not chains:
        return "not established", ""
    stores = [[e for e in events if covers(e, offset, width)] for _, events in chains]
    if not all(stores):
        return "covering constructor store not established", ""
    return "all constructor variants cover bytes; ordering not proved", "; ".join(
        "0x%08x:0x%08x" % (ctor, events[-1]["address"]) for (ctor, _), events in zip(chains, stores))


def method_rows(symbol, body, image, cls, chains, fields):
    owner, stage = symbol["demangled"].split("(", 1)[0].rsplit("::", 1)
    short = owner.rsplit("::", 1)[-1]
    self_state = owner in SELF_SOURCES
    roots = {} if self_state else {0x44: cls}
    if short in ALIASES:
        roots[ALIASES[short]] = cls
    record_class = owner + "::replication record"
    if short in RECORDS:
        roots[RECORDS[short]] = record_class
    events = extract(body, image, include_reads=True, immutable_receiver=True,
                     receiver_members=roots, receiver_arguments={8: cls} if stage == "init" and not self_state else None)
    common = dict(networkable=owner, stage=stage,
                  entry="0x%08x" % symbol["address"], object_class=cls)
    result = [dict(common, kind="entry", status="direct reads inventoried; aliases and callees require inspection")]
    tracked_calls = set()
    for event in events:
        if event["kind"] == "load" and event.get("receiver_class") == record_class:
            result.append(dict(common, kind="record payload load",
                               read_or_call="0x%08x" % event["address"],
                               offset="" if event.get("offset") is None else hex(event["offset"]),
                               width=event.get("width", ""),
                               constructor_coverage="record allocation/init write requires inspection",
                               status="indexed record/field extent requires inspection" if event.get("indexed") else
                               "record initialization and first-read ordering require inspection"))
        if (event["kind"] == "load" and "receiver_class" not in event and
                event.get("offset") == RECORDS.get(short)):
            result.append(dict(common, kind="record pointer load", read_or_call="0x%08x" % event["address"],
                               offset=hex(event["offset"]), width=event.get("width", ""),
                               status="record alias followed where proven; indexed consumers and unknown aliases require inspection"))
        if event.get("receiver_class") != cls and not (self_state and "receiver_class" not in event):
            continue
        address = "0x%08x" % event["address"]
        if event["kind"] == "receiver call" or (self_state and event["kind"] in ("call", "tail call")):
            tracked_calls.add(event["address"])
            result.append(dict(common, kind="object call", read_or_call=address,
                               offset="" if event.get("offset") is None else hex(event["offset"]), evidence=event["callee"],
                               status="callee and virtual-return field reads require inspection"))
        elif event["kind"] == "load":
            off, width = event.get("offset"), event.get("width")
            proof, evidence = coverage(chains, None if event.get("indexed") else off, width)
            result.append(dict(common, kind="object load", read_or_call=address,
                               offset="" if off is None else hex(off), width=width or "",
                               member="; ".join(sorted(fields.get(off, ()))) if off is not None else "",
                               constructor_coverage=proof, evidence=evidence,
                               status="indexed extent requires inspection" if event.get("indexed") else
                               "vptr supplied by compiler" if off == 0 else
                               "first-read lifecycle requires inspection"))
    for instruction in body:
        if instruction.mnemonic.startswith("call") and instruction.address not in tracked_calls:
            result.append(dict(common, kind="call boundary", read_or_call="0x%08x" % instruction.address,
                               evidence=instruction.text,
                               status="receiver/callee not expanded; may read records, components or returned aliases"))
    return result


def generate(image, tables):
    if hashlib.sha256(image.data).hexdigest() != ELF_SHA256:
        raise ValueError("replication inventory requires the recorded BF2 1.50 x86 ELF")
    image.name = functools.lru_cache(maxsize=None)(image.name)
    _, bases = template_receivers(image, tables, with_bases=True)
    fields = collections.defaultdict(lambda: collections.defaultdict(set))
    for table in tables:
        for row in table_rows(table):
            if row["member"] and row["offset"]:
                fields[row["class"]][int(row["offset"], 16)].add(row["member"])
    for cls, path in SELF_SOURCES.items():
        raw = (ROOT / path).read_text(encoding="utf-8-sig")
        for field in header_members(raw, qualified=True, all_records=True).get(cls, []):
            if field["offset"] is not None:
                fields[cls][field["offset"]].add(field["name"])
    constructors = collections.defaultdict(set)
    selected = []
    for symbol in image.symbols:
        if not symbol["function"]:
            continue
        qualified = symbol["demangled"].split("(", 1)[0]
        if "::" not in qualified:
            continue
        owner, leaf = qualified.rsplit("::", 1)
        if is_constructor(symbol):
            constructors[owner].add(symbol["address"])
        if owner in BINDINGS and leaf in STAGES:
            selected.append(symbol)
    load_listing(image, {s["address"] for s in selected} |
                 {a for cls in BINDINGS.values() for a in constructors[cls]})
    rows, seen, cache = [], set(), {}
    for symbol in sorted(selected, key=lambda s: (s["demangled"], s["address"])):
        if symbol["address"] in seen:
            continue
        seen.add(symbol["address"])
        owner = symbol["demangled"].split("(", 1)[0].rsplit("::", 1)[0]
        cls = BINDINGS[owner]
        named = collections.defaultdict(set)
        for base in [cls] + primary_ancestors(cls, bases):
            for offset, names in fields[base].items():
                named[offset].update(names)
        chains = [(a, constructor_effects(image, a, cache=cache)) for a in sorted(constructors[cls])]
        body = image.instructions(symbol["address"])
        rows.extend(method_rows(symbol, body, image, cls, chains, named))
    stream = io.StringIO(newline="")
    writer = csv.DictWriter(stream, FIELDS, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    directory = ROOT / "docs/tracks/bf2"
    text = generate(Image(args.binary), [directory / name for name in ("template-defaults.csv", "instance-defaults.csv")])
    output = directory / "constructor-network-state.csv"
    if args.check:
        if not output.exists() or output.read_text() != text:
            raise SystemExit("replication read inventory is stale")
        print("replication read inventory is current")
    else:
        output.write_text(text)


if __name__ == "__main__":
    main()
