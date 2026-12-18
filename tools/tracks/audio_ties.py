#!/usr/bin/env python3
"""Produce conservative BF2Audio source ties from a private Ghidra evidence export.

python3 tools/tracks/audio_ties.py --evidence out/audio-ties/exports/BF2Audiodll \
    --image '<game>/BF2Audio.dll'

Export instructions/references with ExportAudioEvidence.java after adding the existing
extra-functions.csv entries with AddPeFunctions.java. Only addresses, slot counts and
source identities are published. Raw strings/instructions stay under out/. This is
attribution, not a fidelity comparison. No debug-build body is an input.
"""
import argparse
import collections
import hashlib
from pathlib import Path
import re

import pe_ledger as pl

IMAGE = "BF2Audio.dll"
SHA256 = "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28"
OUTPUT = Path(pl.REPO) / "docs/tracks/audio"

# Full tables inspected in the 1.50 PE. Adjacent tables are separate, even when
# all their words are code pointers. MSVC reverses each overload group.
# (table, class, source interface, full slots including deleting destructor)
TABLES = (
    (0x1003A3D0, "BfSoundEngine", "ISoundEngine", 55),
    (0x1003A938, "OpenALProvider", "ISoundProvider", 15),
    (0x1003AEA8, "OpenALSample", "Sample", 16),
    (0x1003AEE8, "StaticSample", "Sample", 16),
    (0x1003AF28, "StreamingSample", "Sample", 16),
    (0x1003B128, "Sound", "ISound", 30),
    (0x1003B1A0, "SoundTemplate", "ISoundTemplate", 54),
    (0x1003A238, "NullSound", "ISound", 29),
    (0x1003A2B0, "NullSoundTemplate", "ISoundTemplate", 53),
    (0x1003A048, "DefaultSoundTrace", "ISoundTrace", 5),
    (0x1003A034, "DefaultSoundFileIO", "ISoundFileIO", 4),
)


def virtuals(result, cls):
    """Read virtual declarations in source order, retaining MSVC overload order."""
    def is_virtual(d):
        if "head" in d:
            return bool(re.search(r"\bvirtual\b", d["head"]))
        # The parser can attach the first declaration to its access label.
        text = "\n".join(pl.mc.read(d["file"]).splitlines()[d["line"] - 1:])
        text, _ = pl.mc.bl.blank_code(text)
        return bool(re.search(r"\bvirtual\b", text.split(";", 1)[0]))
    ds = [d for d in result["decls"] + result["defs"] if d["comps"][:-1] == [cls]
          and is_virtual(d)]
    ds.sort(key=lambda d: (d["file"], d["line"]))
    groups = []
    for d in ds:
        if not groups or groups[-1][0]["comps"][-1] != d["comps"][-1]:
            groups.append([])
        groups[-1].append(d)
    return [d for group in groups for d in reversed(group)]


def literal_values(body):
    """Decode ordinary narrow C++ literals; omit paths and escaped literals."""
    return [s[1:-1] for s in re.findall(r'"(?:\\.|[^"\\])*"', body)
            if len(s) >= 7 and "\\" not in s]


def candidate_ties(pe, instructions, strings, result, functions):
    defs = result["defs"]
    candidates = collections.defaultdict(list)
    unresolved = []
    by_entry = collections.defaultdict(list)
    refs = collections.defaultdict(set)
    for r in instructions:
        entry = int(r["entry"], 16)
        by_entry[entry].append(r)
        for target in re.findall(r"(?:DATA|READ|PARAM):([0-9a-f]{8})(?:;|$)", r["references"]):
            refs[int(target, 16)].add(entry)

    def add(addr, d, kind, detail):
        if addr in functions and not functions[addr]["thunk"]:
            candidates[addr].append((d, kind, detail))

    # A literal must have one source definition and one original referencing body.
    # Uniqueness includes every exported Ghidra body, not just ledger entries.
    source_literals = collections.defaultdict(set)
    binary_literals = collections.defaultdict(set)
    for i, d in enumerate(defs):
        for s in literal_values(d["body"]):
            source_literals[s].add(i)
    for r in strings:
        binary_literals[r["value"]].update(refs[int(r["address"], 16)])
    for r in strings:
        s = r["value"]
        if len(source_literals[s]) == len(binary_literals[s]) == 1:
            a = next(iter(binary_literals[s]))
            add(a, defs[next(iter(source_literals[s]))], "string",
                "literal %s; 1 referencing function; 1 source definition" % r["address"])
        elif source_literals[s] and binary_literals[s]:
            for a in binary_literals[s]:
                for i in sorted(source_literals[s]):
                    unresolved.append((a, defs[i], "non-unique literal reference or source use at " + r["address"]))

    # The named OpenAL pointer slots are explicit data-address evidence in BfOpenAL.h.
    al = {int(a, 16): name for name, a in re.findall(
        r"extern\s+\w+\s+(\w+);\s*// ds:([0-9A-Fa-f]{8})",
        pl.mc.read("Code/BF2/Sound/SoundEngine/BfOpenAL.h"))}
    binary_sequences = collections.defaultdict(list)
    source_sequences = collections.defaultdict(list)
    for a, rows in by_entry.items():
        seq = []
        for r in rows:
            m = re.fullmatch(r"CALL dword ptr \[(0x[0-9a-f]+)\]", r["instruction"])
            if m and int(m[1], 16) in al:
                seq.append(int(m[1], 16))
            # The only register-loaded call through these 39 pointers in this
            # fingerprinted image: detectEax5 tests the loaded pointer then calls it.
            # Include it in uniqueness checks rather than comparing a partial sequence.
            if a == 0x10002FD0 and r["instruction"] == "CALL EAX":
                if not any(x["instruction"] == "MOV EAX,[0x10046384]" for x in rows):
                    raise ValueError("register-loaded OpenAL call evidence changed")
                seq.append(0x10046384)
            load = re.fullmatch(r"MOV (EAX|EBX|ECX|EDX|ESI|EDI),(?:dword ptr )?\[(0x[0-9a-f]+)\]",
                                r["instruction"])
            if load and int(load[2], 16) in al and a != 0x10002FD0:
                raise ValueError("unhandled register-loaded OpenAL pointer")
        if seq:
            binary_sequences[tuple(seq)].append(a)
    reverse_al = {name: a for a, name in al.items()}
    for d in defs:
        seq = tuple(reverse_al[c] for c in pl.mc.calls(d["code"]) if c in reverse_al)
        if seq:
            source_sequences[seq].append(d)
    for seq, entries in binary_sequences.items():
        if len(entries) == 1 and len(source_sequences[seq]) == 1:
            add(entries[0], source_sequences[seq][0], "imports",
                "OpenAL slots " + ">".join("0x%08X" % a for a in seq) +
                "; unique ordered sequence in image and source")
        elif source_sequences[seq]:
            for a in entries:
                for d in source_sequences[seq]:
                    unresolved.append((a, d, "non-unique OpenAL call sequence"))

    # Distinguish the otherwise identical buffer generators through detectEax5's
    # two ordered enum-result stores. The source uses the same resolved modes.
    for addr, name, mode, literal in ((0x10002EE0, "genBuffersAutomatic", 0x10046414, 0x10039788),
                                       (0x10002F10, "genBuffersAccessible", 0x10046418, 0x100397A0)):
        ds = [d for d in defs if d["comps"] == [name]]
        if len(ds) != 1 or addr not in by_entry:
            continue
        code = [r["instruction"] for r in by_entry[addr]]
        detect = [r["instruction"] for r in by_entry[0x10002FD0]]
        if ("CALL dword ptr [0x100463cc]" in code and "CALL dword ptr [0x10046410]" in code
                and "MOV EAX,[0x%x]" % mode in code and "MOV [0x%x],EAX" % mode in detect
                and "PUSH 0x%x" % literal in detect):
            add(addr, ds[0], "constants", "imports 0x100463CC>0x10046410; mode load 0x%08X; "
                "tied detectEax5 0x10002FD0 stores enum result for literal 0x%08X" % (mode, literal))

    # These constructor relations were checked at their specific allocation/type
    # branches, including one pointer argument and ret 4. They establish subclass
    # identity before table propagation; no neighbour or guessed destructor shift.
    relations = (
        (0x10007AD0, 0x10006510, "BfSoundEngine", "export getSoundEngine; allocation 0x20C; 0 explicit arguments"),
        (0x100116F0, 0x10013280, "StaticSample", "createSample type 1; allocation 0x88; 1 pointer argument"),
        (0x100116F0, 0x10013430, "StreamingSample", "createSample type 2; allocation 0xA0; 1 pointer argument"),
        (0x10013430, 0x10012F60, "OpenALSample", "StreamingSample base construction; 1 pointer argument"),
        (0x10016AF0, 0x100165B0, "Sound", "createSound allocation 0x68; 1 template pointer argument"),
        (0x100044C0, 0x10017560, "SoundTemplate", "createTemplate allocation 0x9C; 0 explicit arguments"),
    )

    def ctor_relations():
        for caller, callee, cls, detail in relations:
            if len({id(c[0]) for c in candidates.get(caller, ())}) != 1 and caller not in pe.exports:
                continue
            if not any(r["instruction"] == "CALL 0x%x" % callee for r in by_entry[caller]):
                raise ValueError("constructor call evidence changed")
            ds = [d for d in defs if d["comps"] == [cls, cls]]
            if len(ds) == 1:
                add(callee, ds[0], "calls", "caller 0x%08X; %s" % (caller, detail))

    ctor_relations()
    for _ in range(3):
        for table, cls, interface, count in TABLES:
            slots = virtuals(result, interface)
            if interface == "Sample":
                slots += [d for d in virtuals(result, "OpenALSample")
                          if d["comps"][-1] in ("getCurrentBlockStart", "startBuffers", "updateBuffers",
                                                 "endLoop", "isLoopingDone", "releaseBuffers")]
            if cls in ("BfSoundEngine", "Sound", "SoundTemplate"):
                slots += [None]  # New deleting destructor slot after the inherited interface.
            if len(slots) != count:
                raise ValueError("full source/table slot count mismatch: " + cls)
            entries = [pe.dword(table + 4 * i) for i in range(count)]
            if any(pe.section(a) != ".text" for a in entries):
                raise ValueError("non-code slot in " + cls)
            chain = [cls] + (["OpenALSample", "Sample"] if interface == "Sample" else [])
            mapped = []
            for slot, declaration in enumerate(slots):
                if declaration is None or declaration["comps"][-1].startswith("~"):
                    mapped.append(None)  # Compiler deleting wrappers are not destructor bodies.
                    continue
                ds = []
                for owner in chain:
                    ds = [d for d in defs if d["comps"] == [owner, declaration["comps"][-1]]
                          and d["types"] == declaration["types"] and d["const"] == declaration["const"]]
                    if ds:
                        break
                mapped.append(ds[0] if len(ds) == 1 else None)
            anchors = [i for i, (a, d) in enumerate(zip(entries, mapped)) if d is not None and
                       len({id(c[0]) for c in candidates[a]}) == 1 and
                       any(c[0] is d and c[1] != "vtable" for c in candidates[a])]
            constructors = [a for a, cs in candidates.items() if any(
                c[0]["comps"] == [cls, cls] for c in cs) and any(
                "0x%x" % table in r["instruction"] for r in by_entry[a])]
            if cls in ("NullSound", "NullSoundTemplate") and any(
                    "0x%x" % table in r["instruction"] for r in by_entry[0x10007AD0]):
                constructors.append(0x10007AD0)  # Exported factory constructs the named null pair.
            if not anchors and not constructors:
                continue
            for slot, (a, d) in enumerate(zip(entries, mapped)):
                if d is None:
                    continue
                # ret cleanup independently checks overloaded argument counts.
                returns = [r["instruction"] for r in by_entry[a] if r["instruction"].startswith("RET")]
                expected = "RET" if not d["nparams"] else "RET 0x%x" % (4 * d["nparams"])
                if returns and any(r != expected for r in returns):
                    raise ValueError("slot argument count disagrees: %s %d" % (cls, slot))
                add(a, d, "vtable", "table 0x%08X; %s slot %d/%d; anchors %s; constructors %s" % (
                    table, cls, slot, count, ",".join(map(str, anchors)) or "none",
                    ",".join("0x%08X" % a for a in constructors) or "none"))
        ctor_relations()

    # A function with multiple identities or a definition with multiple original
    # bodies is ambiguous, including inlined copies and platform alternatives.
    owners = collections.defaultdict(set)
    for a, cs in candidates.items():
        for d, _, _ in cs:
            owners[id(d)].add(a)
    ties, ambiguous = [], []
    for a, cs in sorted(candidates.items()):
        if not cs:
            continue
        identities = {id(d) for d, _, _ in cs}
        if len(identities) != 1 or any(len(owners[id(d)]) != 1 for d, _, _ in cs):
            for d, _, _ in sorted(cs, key=lambda c: pl.signature(c[0])):
                item = dict(address="0x%08X" % a, symbol=pl.signature(d), file=d["file"],
                            line=d["line"], reason="multiple function/definition candidates")
                if item not in ambiguous:
                    ambiguous.append(item)
            continue
        # Prefer independently unique literals/import sequences over table propagation.
        d, kind, detail = min(cs, key=lambda c: (("string", "imports", "constants", "calls", "vtable").index(c[1]), c[2]))
        ties.append(dict(image=IMAGE, address="0x%08X" % a, symbol=pl.signature(d),
                         file=d["file"], evidence=kind, detail=detail))
    accepted = {int(r["address"], 16) for r in ties}
    for a, d, reason in unresolved:
        if a in functions and a not in accepted:
            item = dict(address="0x%08X" % a, symbol=pl.signature(d), file=d["file"], line=d["line"], reason=reason)
            if item not in ambiguous:
                ambiguous.append(item)
    grouped = {}
    for r in ambiguous:
        key = r["address"], r["symbol"], r["file"], r["line"]
        if key not in grouped:
            grouped[key] = dict(r)
        elif r["reason"] not in grouped[key]["reason"].split("; "):
            grouped[key]["reason"] += "; " + r["reason"]
    ambiguous = sorted(grouped.values(), key=lambda r: (r["address"], r["symbol"], r["file"], r["line"]))
    return ties, ambiguous


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--evidence", type=Path, required=True)
    ap.add_argument("--image", type=Path, required=True)
    ap.add_argument("--output", type=Path, default=OUTPUT)
    args = ap.parse_args()
    pe = pl.Image(args.image)
    if hashlib.sha256(pe.data).hexdigest() != SHA256:
        raise ValueError("expected original 1.50 BF2Audio.dll")
    functions = {int(r["address"], 16): dict(thunk=r["status"] == "skip")
                 for r in pl.read_csv(OUTPUT / "ledger.csv")}
    result = pl.mc.analyse_ex(pl.mc.files_under(pl.PATHS["audio"]))
    ties, ambiguous = candidate_ties(pe, pl.read_csv(args.evidence / "instructions.tsv", "\t"),
                                     pl.read_csv(args.evidence / "strings.tsv", "\t"), result, functions)
    pl.write_csv(args.output / "ties.csv", pl.TIE_COLS, ties)
    pl.write_csv(args.output / "ambiguous.csv", ("address", "symbol", "file", "line", "reason"), ambiguous)
    print("ties:", dict(sorted(collections.Counter(r["evidence"] for r in ties).items())),
          "ambiguous candidates:", len(ambiguous))


if __name__ == "__main__":
    main()
