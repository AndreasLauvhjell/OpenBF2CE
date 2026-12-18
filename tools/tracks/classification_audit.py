#!/usr/bin/env python3
"""Check proposed BF2.exe library/generated classifications against primary evidence.

[CHOSEN, not recovered] Offline analysis, using Python's standard library. Input
TSVs need address, size, kind, class_name, member and evidence columns. Only
library/generated rows are considered. --disassembly is an LLVM objdump -d
listing with instruction bytes; it independently checks exported boundaries and
mnemonics against the hash-bound PE. Reports and instruction samples are private
artifacts. This tool never changes a classification table or reads verdicts as
proof of a body. Unsupported shapes abstain.
"""
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import random
import re
import subprocess
import struct

import client_classify as classify

SEED = 0xBF2150


def disassembly(path):
    return decode_listing(path.read_text())


def decode_listing(text):
    result = {}
    pattern = re.compile(r"^\s*([0-9a-f]+):\s+([0-9a-f ]+)\t(\S+)\s*(.*)$")
    for line in text.splitlines():
        match = pattern.match(line)
        if match:
            result[int(match[1], 16)] = (bytes.fromhex(match[2]), match[3].upper(), match[4].strip())
    return result


def mnemonic(value):
    value = value.split('.')[0]
    return {"JE": "JZ", "JNE": "JNZ", "SAL": "SHL", "RETN": "RET",
            "SETB": "SETC", "JAE": "JNC", "JB": "JC", "SETE": "SETZ", "SETNE": "SETNZ",
            "REP": "MOVSD", "REPE": "CMPSB", "REPNE": "SCASB"}.get(value, value)


def entry_error(address, size, metadata, ranges, funcs, pe, raw):
    if address not in metadata:
        return "not an exported function entry"
    if size <= 0:
        return "zero-size inventory/data entry, not a callable body"
    if int(metadata[address]["size"]) != size or sum(n for _, n in ranges.get(address, ())) != size:
        return "recorded size differs from function/range exports"
    ins = funcs.get(address, [])
    if not ins or ins[0].address != address:
        return "no instructions at exported entry"
    for i in ins:
        decoded = raw.get(i.address)
        if not decoded:
            return "exported instruction is not a raw disassembly boundary"
        data, op, _ = decoded
        off = pe.off(i.address)
        if pe.data[off:off + len(data)] != data:
            return "disassembly bytes differ from image"
        # LLVM spells string instructions by element width; Ghidra adds .REP.
        if mnemonic(i.mnemonic) != mnemonic(op) and not (
                i.mnemonic.startswith(("MOVS", "STOS", "CMPS", "SCAS")) and
                op in ("REP", "REPE", "REPNE", "MOVSB", "MOVSD", "STOSD")):
            return "export/raw mnemonic mismatch at " + classify.console.hx(i.address)
    return ""


def calls(ins, pe, funcs):
    local = {i.address for i in ins}
    return [(classify.console.number(i.ops[0]), classify.import_target(i, pe, funcs))
            for i in ins if i.mnemonic in ("CALL", "JMP") and len(i.ops) == 1 and
            not (i.mnemonic == "JMP" and classify.console.number(i.ops[0]) in local)]


def scalar_deleting(ins):
    """Inlined teardown is allowed; the deletion suffix must still be complete."""
    tests = [n for n, i in enumerate(ins) if i.mnemonic == "TEST" and len(i.ops) == 2 and
             i.ops[1] == "0x1" and re.fullmatch(r"byte ptr \[(?:EBP|ESP) \+ 0x[0-9a-f]+\]", i.ops[0])]
    for n in tests:
        suffix = ins[n:]
        branches = [i for i in suffix[1:6] if i.mnemonic == "JZ"]
        delete = [j for j, i in enumerate(suffix) if i.mnemonic == "CALL" and
                  classify.console.number(i.ops[0]) in (0x00402D10, 0x00737D70)]
        if (len(suffix) >= 7 and delete and branches and
                any(i.mnemonic == "MOV" and i.ops in (("EAX", "ESI"), ("EAX", "EDI")) for i in suffix) and
                suffix[-1].mnemonic == "RET" and suffix[-1].ops == ("0x4",)):
            target = classify.console.number(branches[0].ops[0])
            if target and suffix[delete[0]].address < target <= suffix[-1].address:
                return True
    return False


def generated_shape(row, ins, pe, funcs, ranges, established=None):
    member = row["member"]
    text = (row["class_name"] + " " + member).lower()
    if any(word in text for word in ("fragment", "artifact", "interior", "jump table", "jump-table", "marker inventory")):
        return "", "interior control-flow/data entry does not establish a generated callable body"
    if "deleting destructor" in member or "scalar-deleting" in member:
        return ("flag-bit0 deletion wrapper; conditional free; return self/ret4", "") if scalar_deleting(ins) else ("", "deleting-destructor suffix not established")
    sh = [(i.mnemonic, i.ops) for i in ins]
    if "descriptor" in text or "getBaseType" in member:
        op = member.rsplit("::", 1)[-1]
        if op in ("getInstanceCount", "getInstanceSize"):
            if len(sh) == 2 and sh[0][0] == "MOV" and sh[0][1][0] == "EAX" and sh[1] == ("RET", ()):
                value = classify.console.memory(sh[0][1][1], {})
                if (op == "getInstanceSize" and classify.console.number(sh[0][1][1]) is not None or
                        op == "getInstanceCount" and value and pe.section(value) == ".data"):
                    return "descriptor " + op + "; exact load/ret", ""
        if op in ("addInstance", "removeInstance"):
            if (len(sh) == 2 and sh[0][0] == ("ADD" if op == "addInstance" else "SUB") and
                    sh[0][1][1:] == ("0x1",) and sh[1] == ("RET", ())):
                value = classify.console.memory(sh[0][1][0], {})
                if value and pe.section(value) == ".data":
                    return "descriptor " + op + "; static counter +/-1/ret", ""
        if op in ("getBaseType", "getBaseType tail thunk", "getDescription") or "tail thunk" in member:
            if len(ins) == 1 and ins[0].mnemonic == "JMP" and classify.console.number(ins[0].ops[0]) in funcs:
                return "descriptor tail jump to " + ins[0].ops[0], ""
        if op == "create":
            targets = {a for a, _ in calls(ins, pe, funcs)}
            if (targets & {0x00402CD0, 0x00737D60} and
                    any(i.mnemonic in ("JZ", "JNZ") for i in ins) and
                    any(i.mnemonic == "RET" for i in ins)):
                return "descriptor factory; allocation/null branch and construction", ""
        if "descriptor cast" in member:
            indirect = [i for i in ins if i.mnemonic == "CALL" and i.ops in
                        (("dword ptr [EAX + 0x4]",), ("dword ptr [EDX + 0x4]",))]
            if (len(indirect) == 2 and ("CMP", ("EDI", "EAX")) in sh and
                    ("TEST", ("ESI", "ESI")) in sh and ("MOV", ("EAX", "ESI")) in sh and
                    ("XOR", ("EAX", "EAX")) in sh and any(i.mnemonic == "JNZ" for i in ins)):
                return "cast template; null check, descriptor/base walk, self-or-null return", ""
        return "", "descriptor instruction pattern not established"
    if "checkPointer<T>" in member:
        if (("TEST", ("ESI", "ESI")) in sh and ("MOV", ("EAX", "ESI")) in sh and
                any(i.mnemonic == "JNZ" for i in ins) and
                sum("MSVCP71" in imp.upper() for _, imp in calls(ins, pe, funcs)) >= 3):
            return "pointer guard template; null-only diagnostic stream; return self", ""
    if "node allocation/construction" in member:
        if ({a for a, _ in calls(ins, pe, funcs)} & {0x00402CD0, 0x00737D60} and
                any(i.mnemonic == "MOV" and i.ops[0] == "dword ptr FS:[0x0]" for i in ins) and
                any(i.mnemonic in ("JZ", "JNZ") for i in ins)):
            return "list node template; allocate, construct links/payload, EH frame", ""
        if (sum(i.mnemonic == "MOV" and i.ops[0].startswith("dword ptr [EAX") for i in ins) >= 2 and
                any(i.mnemonic == "RET" and i.ops == ("0xc",) for i in ins)):
            return "list node template; copy links and payload; ret12", ""
    if "implicit copy" in member or "copy assignment" == member:
        targets = {a for a, _ in calls(ins, pe, funcs)}
        if targets <= {0x00700E60, 0x004531C0} and any(i.mnemonic == "MOV" and "ptr [" in i.ops[0] for i in ins):
            return "implicit memberwise copy; field/array copies", ""
    # Implicit/defaulted HUD record construction and teardown. No policy call is
    # allowed: only imported strings, allocation release, or proved STL helpers.
    if "::~" in member or "::" in member or "defaulted destructor" in member:
        cs = calls(ins, pe, funcs)
        stl = established if established is not None else {a for a, (_, kind, _) in classify.REVIEWED_BODIES.items() if kind == 'library'}
        if cs and all("MSVCP71" in imp.upper() or a in (0x00402D10, 0x00737D70) or a in stl
                      for a, imp in cs):
            return "implicit special member; string/container member construction or teardown", ""
    return "", "no supported generated instruction pattern"


def stl_shape(member, ins, pe, funcs, established=()):
    """Necessary container/algorithm shapes, never a production inference rule."""
    sh = [(i.mnemonic, i.ops) for i in ins]
    text = " ".join(" ".join(i.ops) for i in ins)
    stores = [i for i in ins if i.mnemonic == "MOV" and "ptr [" in i.ops[0]]
    stores += [i for i in ins if i.mnemonic.startswith("MOVS")]
    branches = [i for i in ins if i.mnemonic.startswith("J") and i.mnemonic != "JMP"]
    if "bitset" in member:
        if "count" in member:
            for i in ins:
                for op in i.ops:
                    for token in re.findall(r"0x[0-9a-f]+", op):
                        a = int(token, 16)
                        if pe.section(a) == ".rdata" and pe.data[pe.off(a):pe.off(a) + 16] == bytes(bin(n).count('1') for n in range(16)):
                            return "bitset nibble-popcount table and shift loop"
        if (any(i.mnemonic == "SHR" and i.ops[-1] == "0x5" for i in ins) and
                any(i.mnemonic == "AND" and i.ops[-1] == "0x1f" for i in ins) or
                any(i.mnemonic in ("BT", "SHL", "AND", "OR", "XOR", "NOT") for i in ins) and not calls(ins, pe, funcs)):
            return "bitset word/mask operations"
    if (branches and " + 0x4]" in text and " + 0x8]" in text and
            any(i.mnemonic == "CMP" and i.ops[-1] == "0x0" and i.ops[0].startswith("byte ptr [") for i in ins)):
        return "tree template; parent/left/right links and nil-sentinel tests"
    if ("FS:[0x0]" in text and len(stores) >= 5 and " + 0x4]" in text and " + 0x8]" in text and
            any(i.mnemonic == "MOV" and i.ops[0].startswith('byte ptr [') and i.ops[-1] == '0x1' for i in ins)):
        return "tree template; EH-protected sentinel self-links and copy"
    if ("operator=" in member and branches and len(calls(ins, pe, funcs)) == 1 and
            ("CMP", ("ESI", "EAX")) in sh and ("MOV", ("EAX", "ESI")) in sh):
        return "container assignment; self check, range assignment, return self"
    if any(i.mnemonic == "CALL" and classify.console.number(i.ops[0]) in established for i in ins):
        return "template calls established STL specialization"
    if "copy" in member and any(imp.endswith('!memmove') for _, imp in calls(ins, pe, funcs)):
        if any(i.mnemonic == "SAR" for i in ins) and any(i.mnemonic == "ADD" and i.ops[0] == "EAX" for i in ins):
            return "trivial-element uninitialized copy; byte-span memmove and end return"
    if ("node constructor" in member or "_Construct" in member or "placement-copy" in member):
        if stores or any(i.mnemonic == "TEST" for i in ins) and len(calls(ins, pe, funcs)) == 1:
            return "placement/node construction; null guard or link/payload stores"
    if "rotat" in member.lower():
        if len(stores) >= 5 and " + 0x4]" in text and " + 0x8]" in text and branches and not calls(ins, pe, funcs):
            return "tree rotation; parent/left/right rewiring and sentinel branch"
    if any(word in member.lower() for word in ("allocation", "allocate", "sentinel")):
        if ({a for a, _ in calls(ins, pe, funcs)} & {0x00402CD0, 0x00737D60} and
                "FS:[0x0]" in text and (stores or branches)):
            return "container allocation; EH frame and node initialization"
    if any(word in member.lower() for word in ("copy", "fill", "construct", "iterator", "size", "operator", "test", "erase", "insert", "push_back", "pair/tree")):
        if branches and stores and any(i.mnemonic in ("ADD", "SUB", "INC", "DEC") for i in ins):
            return "container/algorithm; element loads/stores and bounded pointer loop"
        if branches and stores and any(i.mnemonic == "RET" for i in ins):
            return "container template; guarded member/element construction"
        if "size" in member and branches and any(i.mnemonic in ("SAR", "IDIV", "IMUL") for i in ins):
            return "container size; null-begin check and byte-distance/stride"
    return ""


def source_proof(row, ins, pe, funcs, definitions, named):
    """Match upstream calls/literals to actual instructions; retain only locators."""
    if row['member'] == 'get_crc_table' and len(ins) == 2 and ins[0].mnemonic == 'MOV' and ins[0].ops[0] == 'EAX' and ins[1].mnemonic == 'RET':
        address = classify.console.number(ins[0].ops[1])
        if address and pe.section(address) == '.rdata':
            table = []
            for n in range(256):
                value = n
                for _ in range(8):
                    value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
                table.append(value)
            off = pe.off(address)
            if pe.data[off:off + 1024] == struct.pack('<256I', *table):
                return 'zlib', 'CRC-32 table getter; all 256 polynomial-table words match'
    for lib, path, body in definitions.get(row["member"], []):
        names = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(", body))
        matched = []
        for target, imported in calls(ins, pe, funcs):
            name = named.get(target, "")
            if name and name in names:
                matched.append(name)
            # CRT imports also establish an upstream wrapper's operation, e.g.
            # Speex's calloc/realloc/free/memmove adapters.
            if imported and imported.rsplit('!', 1)[-1].lstrip('_') in names:
                matched.append(imported)
        for value in classify.c_literals(body):
            if len(value) < 8:
                continue
            for i in ins:
                for op in i.ops:
                    a = classify.console.number(op)
                    if a and pe.section(a) in (".data", ".rdata"):
                        off = pe.off(a)
                        if pe.data[off:off + len(value) + 1] == value + b'\0':
                            return lib, "upstream literal reference; " + path
        if matched:
            return lib, "upstream call match " + ",".join(sorted(set(matched))) + "; " + path
        # Independently check the operations exposed by source-only leaf helpers.
        # Record the definition and operation, rather than copying PE literals.
        indirect = any(i.mnemonic in ("CALL", "JMP") and
                       classify.console.number(i.ops[0]) is None and '[' in i.ops[0] for i in ins)
        if indirect and re.search(r"->\s*\w+\s*\(", body):
            return lib, "upstream callback dispatch; " + path
        backedge = any(i.mnemonic.startswith('J') and (classify.console.number(i.ops[0]) or 1 << 32) < i.address
                       for i in ins)
        if backedge and re.search(r"\b(?:for|while)\s*\(", body):
            fpu = any(i.mnemonic.startswith('F') for i in ins)
            if fpu:
                return lib, "upstream numeric loop; " + path
            if any(i.mnemonic == 'MOV' and 'ptr [' in i.ops[0] for i in ins):
                return lib, "upstream field/element iteration; " + path
        if (not re.search(r"\b(?:for|while)\s*\(", body) and
                not re.search(r"\b[A-Za-z_]\w*\s*\(", body) and
                not calls(ins, pe, funcs) and len(ins) <= 20 and ('->' in body or '=' in body) and
                any(i.mnemonic in ('MOV', 'FLD', 'FSTP', 'SUB') for i in ins)):
            return lib, "upstream leaf field access; " + path
        constants = {int(token, 0) for token in re.findall(r"\b(?:0x[0-9a-fA-F]+|[1-9][0-9]+)\b", body)} - set(range(16))
        immediates = {classify.console.number(op) for i in ins for op in i.ops}
        if constants & immediates:
            return lib, "upstream integer constant/operation; " + path
    return "", ""


def macro_shape(row, ins, owners):
    a = int(row["address"], 16)
    method = row["member"].split('::')[-1]
    sh = [(i.mnemonic, i.ops) for i in ins]
    bindings = owners.get(a, [])
    if bindings and any(method == name or method == "constructor" and name == "constructor"
                        for name, _ in bindings):
        return "console macro " + method + "; exact registered constructor/vtable slot"
    if "console registration helper" in row["member"]:
        if (any(i.mnemonic == "LEA" and i.ops in (("EAX", "[ESP + 0x4]"), ("EAX", "[EBP + 0x8]")) for i in ins) and
                ("PUSH", ("EAX",)) in sh and
                any(i.mnemonic == "CALL" and i.ops == ("0x00410fff",) for i in ins) and
                sh[-1] == ("RET", ("0x4",))):
            return "console macro list registration; address of argument to list push"
    if "static-list initialize/finalize" in row["member"]:
        if (len(ins) == 5 and sh[0] == ("MOV", ("ECX", "dword ptr [0x00978da0]")) and
                ins[1].mnemonic == "PUSH" and sh[2] in (("CALL", ("0x004c4030",)), ("CALL", ("0x004c4290",))) and
                sh[3:] == [("MOV", ("AL", "0x1")), ("RET", ())]):
            return "console macro static-list registration/unregistration"
    if "flag-set specialization" in row["member"]:
        if (sum(i.mnemonic == "CALL" and i.ops[0] in ("dword ptr [EDX + 0x5c]", "dword ptr [EDX + 0x48]") for i in ins) == 1 and
                any(i.mnemonic == "CMP" and i.ops[-1] == "0x0" for i in ins) and
                any(i.mnemonic == "PUSH" and i.ops == ("0x0",) for i in ins) and ins[-1].mnemonic == "RET"):
            return "flag template; Boolean selects set/clear mask; virtual updateFlags"
    if "flag-get specialization" in row["member"]:
        if (len(ins) == 9 and ins[-2].mnemonic == "SETNZ" and ins[-2].ops == ("AL",) and
                any(i.mnemonic == "CALL" and i.ops == ("dword ptr [EDX + 0x44]",) for i in ins)):
            return "flag template; virtual flags query and masked Boolean return"
    return ""


def vendor_definitions(root):
    """Locate upstream definitions; names alone never admit a classification."""
    result = collections.defaultdict(list)
    pattern = re.compile(r"\b([A-Za-z_]\w*)\s*\([^;{}()]*\)\s*\{")
    for path in sorted((root / "Code/BF2/External").rglob("*")):
        lib = classify.source_library(str(path.relative_to(root)))
        if not lib or path.suffix not in (".c", ".cpp", ".h"):
            continue
        text = path.read_text(errors="replace")
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
        for m in pattern.finditer(text):
            if m[1] not in ("if", "while", "switch", "for"):
                end, depth = m.end(), 1
                while end < len(text) and depth:
                    depth += (text[end] == '{') - (text[end] == '}')
                    end += 1
                result[m[1]].append((lib, str(path.relative_to(root)), text[m.end():end - 1]))
    return result


def audit(decisions, export, image, raw_path):
    snapshots = {p: p.read_bytes() for p in decisions}
    tables = {p: list(csv.DictReader(io.StringIO(data.decode()), delimiter='\t'))
              for p, data in snapshots.items()}
    for path, table in tables.items():
        if not table or not {"address", "size", "kind", "class_name", "member", "evidence"} <= table[0].keys():
            raise ValueError("missing decision columns: " + str(path))
        addresses = [r["address"] for r in table]
        if len(addresses) != len(set(addresses)):
            raise ValueError("duplicate decision address: " + str(path))
    pe = classify.Image(image)
    if hashlib.sha256(pe.data).hexdigest() != classify.REVIEWED_SHA256:
        raise ValueError("image hash mismatch")
    classify.verify_image(image, export, "BF2.exe")
    metadata = {int(r["entry"], 16): r for r in classify.rows(export / "functions.tsv")}
    ranges = classify.body_ranges(export / "effects-ranges.tsv")
    funcs = classify.console.instructions(export / "console-instructions.tsv")
    bindings, _, _ = classify.console.decode("BF2.exe", image, export)
    owners = collections.defaultdict(list)
    for b in bindings:
        owners[int(b["constructor"], 16)].append(("constructor", b["vtable"]))
        for name, slot in zip(classify.console.SLOTS, b["slots"].split(';')):
            owners[int(slot, 16)].append((name, b["vtable"]))
    refs = collections.defaultdict(list)
    for r in classify.rows(export / "effects-refs.tsv"):
        refs[int(r["function"], 16)].append((int(r["target"], 16), classify.console.number(r["from"])))
    auto_gen = classify.generated(pe, funcs, refs)
    root = Path(__file__).resolve().parents[2]
    literals, arrays = classify.source_constants(root)
    dedicated = export.parent / "Bf2_w32ded"
    signatures = {}
    if (dedicated / "effects-ranges.tsv").exists():
        classify.verify_image(image.parent / classify.console.DED, dedicated, classify.console.DED)
        signatures = classify.runtime_signatures(classify.Image(image.parent / classify.console.DED),
                     classify.rows(dedicated / "functions.tsv"), classify.body_ranges(dedicated / "effects-ranges.tsv"))
    auto_lib = classify.libraries(pe, funcs, metadata,
               classify.constant_locations(pe, {v + b"\0": lib for v, lib in literals.items()}),
               classify.constant_locations(pe, arrays), signatures, ranges=ranges)
    _, reviewed_lib = classify.reviewed_evidence(pe, metadata, ranges)
    anchors = {a: cs[0][0] for a, cs in (auto_lib | reviewed_lib).items()}
    definitions = vendor_definitions(root)
    named = {int(r["address"], 16): r["member"] for p in decisions for r in tables[p]
             if r["kind"] == "library"}
    for a, (_, detail) in classify.REVIEWED_GAMESPY_BODIES.items():
        named[a] = detail.split(';', 1)[0].split(' ', 1)[0]
    candidates = {int(r["address"], 16) for p in decisions for r in tables[p]
                  if r["kind"] in ("library", "generated")}
    # Replaying after insertion must not use the proposed rows as their own seeds.
    anchors = {a: lib for a, lib in anchors.items() if a not in candidates or a in auto_lib}
    established_stl = {a for a, lib in anchors.items() if lib == 'stl'}
    code_references = collections.defaultdict(set)
    for caller, body in funcs.items():
        for i in body:
            for op in i.ops:
                target = classify.console.number(op)
                if target in candidates:
                    code_references[target].add(caller)
    raw = disassembly(raw_path)
    results = []
    for path in decisions:
        for row in tables[path]:
            if row["kind"] not in ("library", "generated"):
                continue
            address, size = int(row["address"], 16), int(row["size"])
            result = dict(input=str(path), address=classify.console.hx(address), size=size,
                          kind=row["kind"], member=row["member"], outcome="rejected", reason="")
            results.append(result)
            if address in auto_gen or address in auto_lib:
                result.update(outcome="rule", reason="existing instruction/runtime rule")
                continue
            if funcs.get(address) and any(i.address not in raw for i in funcs[address]):
                # Linear whole-section disassembly can lose alignment at embedded
                # data. Decode independently from the exported entry in that case.
                listing = subprocess.run(["objdump", "-d", "--x86-asm-syntax=intel",
                           "--start-address=" + hex(address),
                           "--stop-address=" + hex(max(i.address for i in funcs[address]) + 16), str(image)],
                          check=True, capture_output=True, text=True, timeout=30)
                raw.update(decode_listing(listing.stdout))
            error = entry_error(address, size, metadata, ranges, funcs, pe, raw)
            if error:
                result["reason"] = error
                continue
            if row["kind"] == "generated":
                proof, error = generated_shape(row, funcs[address], pe, funcs, ranges, established_stl)
                if not proof:
                    proof = macro_shape(row, funcs[address], owners)
                if not proof and (row["class_name"] == "std" or "std::" in row["member"]):
                    proof = stl_shape(row["member"], funcs[address], pe, funcs, established_stl)
                result.update(outcome="import" if proof else "rejected", reason=proof or error)
            else:
                source = definitions.get(row["member"], [])
                libs = {lib for lib, _, _ in source}
                lib = "stl" if "STL" in row["class_name"] or "std::" in row["class_name"] else next(iter(libs)) if len(libs) == 1 else "GameSpy"
                cs = calls(funcs[address], pe, funcs)
                direct = sorted({a for a, _ in cs if anchors.get(a) == lib})
                imports = sorted({imp for _, imp in cs if lib == "stl" and "MSVCP71" in imp.upper()})
                result.update(library=lib, targets=[classify.console.hx(a) for a in direct], imports=imports)
                result["source"] = sorted({path for owner, path, _ in source if owner == lib})
                if direct or imports:
                    result.update(outcome="import", reason="library call evidence")
                else:
                    result["reason"] = "needs independent library shape/source evidence"
                    proof = stl_shape(row["class_name"] + " " + row["member"], funcs[address], pe, funcs, established_stl) if lib == "stl" else ""
                    source_lib, source_ev = source_proof(row, funcs[address], pe, funcs, definitions, named)
                    if proof or source_lib:
                        result.update(outcome="import", reason=proof or source_ev, library=lib if proof else source_lib)
    # A direct call to a newly established vendor body can supply the next
    # individually checked row. Circular candidate-only components never seed.
    changed = True
    while changed:
        changed = False
        for r in results:
            if r["outcome"] == "import" and r["kind"] == "library":
                anchors[int(r["address"], 16)] = r["library"]
        for r in results:
            if r["reason"] != "needs independent library shape/source evidence":
                continue
            targets = sorted({a for a, _ in calls(funcs[int(r["address"], 16)], pe, funcs)
                              if anchors.get(a) == r["library"]})
            if targets:
                r.update(outcome="import", reason="library call evidence",
                         targets=[classify.console.hx(a) for a in targets])
                changed = True
        # A named upstream leaf can be linked by its established SDK callers or
        # callback installation, provided its exported body also exposes the
        # source's field access, loop, or indirect-dispatch operation.
        for r in results:
            if r["reason"] != "needs independent library shape/source evidence" or not r.get("source"):
                continue
            a = int(r["address"], 16)
            inbound = sorted(caller for caller in code_references[a] if anchors.get(caller) == r["library"])
            if not inbound:
                continue
            ins = funcs[a]
            if any(i.mnemonic in ("MOV", "FLD", "FSTP", "CMP", "SUB", "JMP", "CALL") for i in ins):
                r.update(outcome="import", reason="upstream definition and established library caller " + classify.console.hx(inbound[0]))
                changed = True
        templates = {int(r['address'], 16) for r in results if r['outcome'] == 'import' and
                     (r.get('library') == 'stl' or r['kind'] == 'generated' and r['member'].startswith('std::'))}
        for r in results:
            if r['reason'] != 'no supported generated instruction pattern' or not r['member'].startswith('std::'):
                continue
            cs = calls(funcs[int(r['address'], 16)], pe, funcs)
            if cs and all(target in templates for target, _ in cs):
                r.update(outcome='import', reason='STL template wrapper; calls independently checked element algorithm')
                changed = True
    # Samples use address order and a separate fixed-seed draw per input. They
    # contain complete exported instructions plus independent raw bytes.
    samples = []
    for path in decisions:
        accepted = sorted((r for r in results if r["input"] == str(path) and r["outcome"] == "import"),
                          key=lambda r: r["address"])
        for row in random.Random(SEED).sample(accepted, min(15, len(accepted))):
            a = int(row["address"], 16)
            samples.append(dict(row, instructions=[dict(address=classify.console.hx(i.address),
                                mnemonic=i.mnemonic, operands=i.ops,
                                raw=raw[i.address][0].hex()) for i in funcs[a]]))
    return dict(image_sha256=classify.REVIEWED_SHA256, seed=SEED,
                inputs={str(p): hashlib.sha256(snapshots[p]).hexdigest() for p in decisions},
                results=results, samples=samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--decisions", type=Path, action="append", required=True)
    parser.add_argument("--export", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--disassembly", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = audit(args.decisions, args.export, args.image, args.disassembly)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(dict(collections.Counter(r["outcome"] for r in report["results"])))


if __name__ == "__main__":
    main()
