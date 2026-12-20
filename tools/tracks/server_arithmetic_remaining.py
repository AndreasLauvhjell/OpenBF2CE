#!/usr/bin/env python3
"""Inventory floating instructions outside the two dedicated arithmetic tables.

[CHOSEN, not recovered] Static scheduling, not equivalence or runtime profiling.
Uses original ELF STT_FUNC ranges and fresh local objdump, including load/store,
compare and conversion instructions. Aliases share one address row. Zero-sized
symbols use an explicitly marked next-symbol scan extent, never a claimed size.
"""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict, deque
import csv
import hashlib
from pathlib import Path
import re
import subprocess
import struct

from physics_arithmetic import triage

ROOT = Path(__file__).resolve().parents[2]
FLOAT = re.compile(r"^(?:f[a-z0-9]+|(?:v)?(?:mov|add|sub|mul|div|min|max|sqrt|rsqrt|rcp|comi|ucomi|round)(?:ss|sd)|(?:v)?cvtt?(?:ss|sd|si|usi)2(?:ss|sd|si|usi)(?:l|q)?)$")
NONFLOAT = {"fwait", "fnop", "fnstsw", "fstsw", "fnstcw", "fstcw", "fldcw", "fnclex", "fclex", "fxsave", "fxrstor"}
SSE = re.compile(r"^(?:v)?(?:(?:add|sub|mul|div|min|max|sqrt|rsqrt|rcp|comi|ucomi|round)(?:ss|sd)|cvt)")
INSTRUCTION = re.compile(r"^\s*([0-9a-fA-F]+):\s+([a-z][a-z0-9]*)\b")
FREQUENCY_RANK = {"per tick for active bots": 0, "per tick for active objects": 1,
                  "per tick candidate: virtual dispatch unresolved": 1.5,
                  "per tick candidate: table dispatch unresolved": 1.5,
                  "per tick candidate: callback dispatch unresolved": 1.5,
                  "per event": 2, "load or map start": 3, "console or debug": 4,
                  "unrated: indirect/event path": -1,
                  "no direct caller in image": 5}


def frequency_rank(rating):
    # Unknown schedules can be hotter than any known path. A new partial path
    # cannot prove that the rest of an unrated function's callers are colder.
    return FREQUENCY_RANK.get(rating, -1)


def frequency_certainty(evidence):
    if evidence.startswith("Candidate frequency;"):
        return "unresolved: retained upper bound"
    if "Virtual call " in evidence:
        return "confirmed" if "[confirmed]" in evidence else "possible by slot"
    return "inferred" if evidence.startswith("[INFERRED]") else "unresolved"


def retain_candidate_frequency(previous, rating, evidence):
    """Keep the higher candidate until receiver-specific dispatch is established.

    A lack of direct callers is not evidence against a virtual or registered
    callback. Candidate ratings remain work to inspect, including per-tick ones.
    """
    # One recorded receiver path proves a possible frequency, not that every
    # other slot, callback or export path is colder. A partial dispatch record
    # must not clear a previously higher inspection priority.
    if (previous and rating != "excluded" and
            frequency_rank(previous["frequency"]) < frequency_rank(rating)):
        prefix = "Candidate frequency; receiver-specific dispatch unresolved. "
        retained = previous["frequency_evidence"]
        while retained.startswith(prefix):
            retained = retained[len(prefix):]
        return previous["frequency"], prefix + retained
    return rating, evidence


def read_csv(path):
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    if any(None in row or None in row.values() for row in rows):
        raise ValueError(f"malformed CSV: {path}")
    return rows


def write_csv(path, rows, fields=None):
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fields or list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def write_counts(base, rows):
    counts = Counter((r["image"], r["area"], r["triage_class"], r["frequency"], bool(r["excluded"])) for r in rows)
    write_csv(base / "server-arithmetic-counts.csv", [dict(image=i, area=a, triage_class=c, frequency=f, excluded=int(e), functions=n)
              for (i, a, c, f, e), n in sorted(counts.items())])


def neutral_frequency_evidence(rows):
    """Keep saved frequency evidence about code, including excluded source areas."""
    for row in rows:
        for old in ("Retain this function and its direct callees in the per-tick inspection queue.",
                    "Retain in the per-tick inspection queue."):
            row["frequency_evidence"] = row["frequency_evidence"].replace(
                old, "Receiver-specific dispatch frequency is not fully established.")
        row["frequency_certainty"] = frequency_certainty(row["frequency_evidence"])


def scan(binary):
    symbols = subprocess.check_output(["objdump", "-t", "-C", str(binary)], text=True)
    functions = defaultdict(list)
    for line in symbols.splitlines():
        match = re.match(r"^([0-9a-fA-F]+)\s+\w*\s*F\s+(\.\S+)\s+([0-9a-fA-F]+)\s+(.+)$", line)
        if match and match[2] != ".plt":
            functions[int(match[1], 16)].append((int(match[3], 16), match[4], match[2]))
    asm = subprocess.check_output(["objdump", "-d", "--no-show-raw-insn", str(binary)], text=True)
    instructions = []
    labels = {}
    for line in asm.splitlines():
        label = re.match(r"^([0-9a-fA-F]+) <(.+)>:$", line)
        if label:
            labels[int(label[1], 16)] = label[2]
        match = INSTRUCTION.match(line)
        if match:
            instructions.append((int(match[1], 16), match[2], line[match.end():].strip()))
    instructions.sort()
    addresses = [item[0] for item in instructions]
    ordered = sorted(functions)
    entries = {name: address for address, name in labels.items() if address in functions}
    bodies, incoming = {}, defaultdict(set)
    for i, start in enumerate(ordered):
        aliases = functions[start]
        sizes = {size for size, _, _ in aliases if size}
        if len(sizes) > 1:
            raise ValueError(f"conflicting symbol extents at {start:x}")
        size = next(iter(sizes), 0)
        end = start + size if size else ordered[i + 1] if i + 1 < len(ordered) else addresses[-1] + 1
        body = instructions[bisect_left(addresses, start):bisect_left(addresses, end)]
        bodies[start] = (size, end - start, sorted({name for _, name, _ in aliases}), body)
        for _, op, operands in body:
            if op.startswith(("call", "jmp")):
                target = re.match(r"(?:0x)?([0-9a-fA-F]+)\b", operands)
                if target:
                    destination = int(target[1], 16)
                    name = labels.get(destination, "")
                    if name.endswith("@plt"):
                        destination = entries.get(name[:-4], destination)
                    if destination in functions and destination != start:
                        incoming[destination].add(start)
    return bodies, incoming


def exclusion(entry, names):
    if entry.get("library"):
        return "library: " + entry["library"]
    if entry.get("status") in ("library", "skip-lib"):
        return "library/compiler: ledger " + entry["status"]
    for name in names:
        if re.match(r"(?:std::|__gnu_cxx::|__cxxabiv1::|__gnu_cxx::__|operator new|operator delete)", name):
            return "library: outer STL/CRT namespace or allocator"
        if re.match(r"(?:_GLOBAL__|__static_initialization_and_destruction|__tcf_|non-virtual thunk|virtual thunk|guard variable)", name):
            return "compiler-generated initializer/cleanup/thunk"
    return ""


def frequency(start, bodies, incoming, image, excluded, dispatch=None, virtuals=None,
              references=None, code_refs=None):
    if excluded:
        return "excluded", excluded
    # Shortest direct call path to a recognizable dispatch boundary. It is a
    # static upper-frequency rating, not proof that every bot takes the branch.
    pending, seen = deque([(start, [start])]), {start}
    ratings = []
    dispatch = dispatch or {}
    while pending:
        address, path = pending.popleft()
        name = bodies[address][2][0]
        method = name.split("(", 1)[0]
        label = None
        if image == "libaidll.so" and re.search(r"(?:Entry\w+::execute|(?:Boat|Plane|Heli|Tank|Car|Infantery|Mouse)Control::(?:move|turn|aim|update)|Aimer::(?:update|aim)|Bot::update|BotNavigation::update)", method):
            label = "per tick for active bots"
        elif re.search(r"(?:handleUpdate|handleFrameUpdate|updatePhysics|simulateFrame|::tick)$", method):
            label = "per tick for active objects"
        elif re.search(r"(?:draw|debug|Debug|Console|console|::print)", method):
            label = "console or debug"
        elif re.search(r"(?:::load|::init|::create|::start|Template::|::deserialize)", method):
            label = "load or map start"
        elif re.search(r"(?:handleEvent|handleMessage|handleCollision|::fire|::spawn|::set|::write|::read|::execute)", method):
            label = "per event"
        # A name alone says nothing about how an uncalled entry is scheduled.
        # In particular a virtual Template getter can run on every damage event.
        if not incoming.get(address):
            label = None
        indirect = dispatch.get(address, ())
        if not incoming.get(address) and not indirect and address in (virtuals or {}):
            ratings.append((1.5, len(path), path, "per tick candidate: virtual dispatch unresolved",
                            "Present in an image vtable; receiver-specific dispatch unresolved. "
                            "This function and its direct callees have no complete receiver-specific frequency proof."))
        elif not incoming.get(address) and not indirect and address in (references or {}):
            ratings.append((1.5, len(path), path, "per tick candidate: table dispatch unresolved",
                            "Address present in allocated non-executable image data; "
                            "callback/table dispatch frequency remains unresolved."))
        elif not incoming.get(address) and not indirect and address in (code_refs or {}):
            ratings.append((1.5, len(path), path, "per tick candidate: callback dispatch unresolved",
                            "Function address materialized in image instructions; callback or "
                            "cross-image dispatch frequency remains unresolved."))
        for record in indirect:
            rank = {"per tick for active bots": 0, "per tick for active objects": 1,
                    "per event": 2, "load or map start": 3, "console or debug": 4}[record["frequency"]]
            ratings.append((rank, len(path), path, record["frequency"], record["evidence"]))
        if label:
            rank = {"per tick for active bots": 0, "per tick for active objects": 1,
                    "per event": 2, "load or map start": 3, "console or debug": 4}[label]
            ratings.append((rank, len(path), path, label, ""))
        for caller in sorted(incoming.get(address, ())):
            if caller not in seen:
                seen.add(caller)
                pending.append((caller, path + [caller]))
    if ratings:
        # For the same frequency, prefer a recorded receiver/slot path over a
        # nearer name-based inference. The latter must not hide actual evidence.
        _, _, path, label, evidence = min(ratings, key=lambda row:
            (row[0], not row[4].startswith("Virtual call "), row[1], row[2]))
        route = " <- ".join(f"0x{p:08X} {bodies[p][2][0]}" for p in path)
        return label, (evidence + "; " + route if evidence else "[INFERRED] highest static frequency in the direct caller graph: " + route)
    if not incoming.get(start):
        if start in (virtuals or {}):
            return "per tick candidate: virtual dispatch unresolved", "Present in an image vtable; receiver-specific dispatch frequency remains unresolved."
        return "no direct caller in image", "No direct call/tail jump in disassembly; virtual, exported, callback and cross-image callers not resolved."
    return "unrated: indirect/event path", "Direct callers exist; no known dispatch boundary in the direct caller graph; execution frequency not established."


def virtual_entries(binary):
    """Read function-pointer candidates from the image's attested ELF32 vtables.

    This establishes table membership only. It never infers a receiver class or
    execution frequency from a matching slot number.
    """
    raw = Path(binary).read_bytes()
    if raw[:6] != b"\x7fELF\x01\x01" or raw[18:20] != b"\x03\x00":
        raise ValueError("virtual entries require a little-endian i386 ELF")
    phoff = struct.unpack_from("<I", raw, 28)[0]
    count = struct.unpack_from("<H", raw, 44)[0]
    segments = [struct.unpack_from("<8I", raw, phoff + 32 * n) for n in range(count)]
    symbols = subprocess.check_output(["objdump", "-t", "-C", str(binary)], text=True)
    result = defaultdict(list)
    for line in symbols.splitlines():
        match = re.match(r"^([0-9a-fA-F]+)\s+.*\bO\s+\.\S+\s+([0-9a-fA-F]+)\s+vtable for (.+)$", line)
        if not match:
            continue
        address, size, name = int(match[1], 16), int(match[2], 16), match[3]
        segment = next(((off, va) for kind, off, va, _, length, *_ in segments
                        if kind == 1 and va <= address and address + size <= va + length), None)
        if segment is None or size % 4:
            raise ValueError(f"vtable {address:08X}: file extent is invalid")
        off, va = segment
        words = struct.unpack_from("<" + "I" * (size // 4), raw, off + address - va)
        point, displacement = address + 8, 8
        while displacement < size:
            target = words[displacement // 4]
            # A secondary table starts with a nonpositive offset-to-top and
            # the same RTTI pointer as the primary table. These are data, not
            # callable slots; each secondary receiver has its own slot zero.
            if (displacement + 4 < size and (target == 0 or target >= 0x80000000)
                    and words[displacement // 4 + 1] == words[1]):
                point = address + displacement + 8
                displacement += 8
                continue
            result[target].append(dict(vtable=f"0x{address:08X}",
                entry=f"0x{address+displacement:08X}", name=name,
                address_point=f"0x{point:08X}", slot_offset=f"0x{address+displacement-point:X}"))
            displacement += 4
    return result


def data_references(binary, targets):
    """Locate aligned function pointers in allocated ELF32 data sections.

    Membership is evidence of an address being taken, never of a receiver type
    or scheduling frequency. Code operands are excluded to avoid treating an
    immediate constant as a callback registration. Unnamed tables are included.
    """
    raw = Path(binary).read_bytes()
    if raw[:6] != b"\x7fELF\x01\x01" or raw[18:20] != b"\x03\x00":
        raise ValueError("data references require a little-endian i386 ELF")
    shoff = struct.unpack_from("<I", raw, 32)[0]
    entsize, count, strings_index = struct.unpack_from("<HHH", raw, 46)
    if entsize != 40 or shoff + count * entsize > len(raw):
        raise ValueError("invalid ELF32 section table")
    strings = b""
    if strings_index:
        if strings_index >= count:
            raise ValueError("invalid ELF32 section names")
        _, _, _, _, offset, size, *_ = struct.unpack_from("<10I", raw, shoff + strings_index * entsize)
        strings = raw[offset:offset + size]
    result = defaultdict(list)
    for n in range(count):
        name, kind, flags, address, offset, size, *_ = struct.unpack_from("<10I", raw, shoff + n * entsize)
        section_name = strings[name:].split(b"\0", 1)[0]
        # Symbol values, relocations and exception/unwind metadata are not
        # registrations. Only allocated program data can contain these tables.
        if (kind not in (1, 14, 15, 16) or not flags & 2 or flags & 4 or
                section_name.startswith((b".eh_frame", b".gcc_except_table", b".gnu"))):
            continue
        if offset + size > len(raw):
            raise ValueError("invalid ELF32 data section extent")
        for displacement in range((-address) % 4, size - 3, 4):
            target = struct.unpack_from("<I", raw, offset + displacement)[0]
            if target in targets:
                result[target].append(f"0x{address+displacement:08X}")
    return result


def code_references(bodies):
    """Find materialized function addresses without claiming a registration type."""
    result = defaultdict(list)
    for _, (_, _, _, body) in bodies.items():
        for address, operation, operands in body:
            match = None
            if operation.startswith(("mov", "push")):
                match = re.match(r"\$0x([a-fA-F0-9]+)(?:,|$)", operands)
            elif operation.startswith("lea"):
                match = re.match(r"0x([a-fA-F0-9]+),", operands)
            if match and int(match[1], 16) in bodies:
                result[int(match[1], 16)].append(f"0x{address:08X}")
    return result


def indirect_calls(bodies):
    """Index slot candidates, including a register loaded in the same basic block.

    Neither a memory offset nor its register copy establishes a vptr or receiver.
    Other register-indirect calls require separate dataflow inspection.
    """
    result = defaultdict(list)
    parents = {"%"+alias: "%e"+family+"x"
               for family in "abcd" for alias in (family+"l", family+"h", family+"x")}
    parents.update({"%si":"%esi", "%di":"%edi", "%bp":"%ebp", "%sp":"%esp"})
    for caller, (_, _, names, body) in bodies.items():
        registers = {}
        for address, operation, operands in body:
            slot = re.fullmatch(r"\*(?:(0x[0-9a-fA-F]+))?\(%[a-z]+\)", operands)
            offset = int(slot[1] or "0", 16) if slot else registers.get(operands[1:])
            if operation.startswith(("call", "jmp")) and offset is not None:
                result[offset].append(dict(
                    caller_address=f"0x{caller:08X}", call_address=f"0x{address:08X}",
                    caller=names[0], operation=operation))
            if operation.startswith(("call", "j", "ret")):
                registers.clear()
            elif operation.startswith("mov"):
                parts = operands.rsplit(", ", 1)
                if len(parts) == 2 and re.fullmatch(r"%[a-z]+", parts[1]):
                    source, destination = parts
                    parent = parents.get(destination, destination)
                    loaded = re.fullmatch(r"(?:(0x[0-9a-fA-F]+))?\(%[a-z]+\)", source)
                    value = (int(loaded[1] or "0", 16) if loaded else registers.get(source)) if operation == "movl" else None
                    registers.pop(parent, None)
                    if value is not None and parent == destination:
                        registers[destination] = value
            elif not operation.startswith(("cmp", "test", "push", "f")):
                destination = operands.rsplit(", ", 1)[-1]
                registers.pop(parents.get(destination, destination), None)
    return result


def dispatch_report(image, bodies, incoming, virtuals, references, rows, code_refs=None):
    """List every uncalled inventory function, its tables and candidate slot calls.

    Register-indirect calls cannot be joined by offset without dataflow analysis;
    they remain explicitly unresolved. Offset matches are not dispatch evidence.
    """
    calls = indirect_calls(bodies)
    ratings = {int(row["address"], 16): row for row in rows if row["image"] == image}
    result = []
    for target, row in sorted(ratings.items()):
        if row["excluded"] or incoming.get(target):
            continue
        members = virtuals.get(target, ())
        for member in members or [{}]:
            slot = int(member["slot_offset"], 16) if member else None
            candidates = calls.get(slot, ()) if slot is not None else ()
            result.append(dict(image=image, function_address=row["address"], function=row["function"],
                frequency=row["frequency"], vtable=member.get("name", ""),
                address_point=member.get("address_point", ""), vtable_entry=member.get("entry", ""),
                slot_offset=member.get("slot_offset", ""),
                data_references="; ".join(references.get(target, ())),
                code_references="; ".join((code_refs or {}).get(target, ())),
                candidate_calls="; ".join(call["call_address"] for call in candidates),
                candidate_caller_frequencies="; ".join(sorted({
                    ratings.get(int(call["caller_address"], 16), {}).get("frequency", "not inventoried")
                    for call in candidates})),
                dispatch_status=frequency_certainty(row["frequency_evidence"]) if
                    "Virtual call " in row["frequency_evidence"] else
                    "receiver unresolved" if members or references.get(target) or (code_refs or {}).get(target) else
                    "no direct call, table or immediate address reference; register dispatch unresolved"))
    return result


def dispatch_evidence(image, binary, bodies, records):
    """Validate recorded virtual dispatch facts before using their frequency.

    Slot offsets alone do not establish a receiver class. Each record includes
    the manually inspected receiver path; the image checks its table entry,
    call instruction and caller-function membership. Unknown dispatch stays open.
    """
    raw = Path(binary).read_bytes()
    phoff = struct.unpack_from("<I", raw, 28)[0]
    count = struct.unpack_from("<H", raw, 44)[0]
    segments = [struct.unpack_from("<8I", raw, phoff + 32 * n) for n in range(count)]
    result = defaultdict(list)
    for record in records:
        if record["image"] != image:
            continue
        target, caller, call = (int(record[k], 16) for k in ("function_address", "caller_address", "call_address"))
        if not record["receiver_evidence"].strip():
            raise ValueError("dispatch record has no receiver evidence")
        body = bodies[caller][3]
        instruction = next((item for item in body if item[0] == call), None)
        offset = int(record["slot_offset"], 16)
        displacement = f"0x{offset:x}" if offset else r"(?:0x0)?"
        if not instruction or not instruction[1].startswith("call") or not re.match(r"\*" + displacement + r"\(", instruction[2]):
            raise ValueError(f"{image} {call:08X}: dispatch slot or caller differs")
        entry = int(record["vtable_entry"], 16)
        if entry != int(record["vtable_address_point"], 16) + offset:
            raise ValueError(f"{image} {entry:08X}: entry is not at the recorded vtable slot")
        stored = next((struct.unpack_from("<I", raw, off + entry - va)[0]
                       for kind, off, va, _, size, *_ in segments if kind == 1 and va <= entry <= va + size - 4), None)
        if stored != target:
            raise ValueError(f"{image} {entry:08X}: virtual target differs")
        certainty = record.get("dispatch_certainty", "possible by slot")
        if certainty not in ("confirmed", "possible by slot"):
            raise ValueError("invalid dispatch certainty")
        if certainty == "confirmed" and not record.get("receiver_class_evidence", "").strip():
            raise ValueError("confirmed dispatch needs receiver class evidence")
        evidence = (f'Virtual call {call:08X} [{certainty}], table entry {entry:08X}, slot +{offset:X}: '
                    + record["receiver_evidence"] + ' Receiver class: '
                    + record.get("receiver_class_evidence", "not established."))
        result[target].append(dict(frequency=record["frequency"], evidence=evidence,
                                   dispatch_certainty=certainty))
    return result


def inventory(image, binary, ledger, finished, libraries, dispatch_records=()):
    bodies, incoming = scan(binary)
    virtuals = virtual_entries(binary)
    references = data_references(binary, bodies)
    code_refs = code_references(bodies)
    dispatch = dispatch_evidence(image, binary, bodies, dispatch_records) if dispatch_records else {}
    attribution = {int(r["address"], 16): r for r in ledger}
    by_name = defaultdict(list)
    for row in finished:
        by_name[row["function"]].append(row)
    finished_addresses = {int(row["elf_address"], 16) for row in finished}
    libsites = defaultdict(list)
    for row in libraries:
        if row["image"] == image:
            libsites[int(row["enclosing_function_address"], 16)].append(row)
    rows, copies = [], []
    for start, (size, extent, names, body) in bodies.items():
        floating = [item for item in body if FLOAT.fullmatch(item[1]) and item[1] not in NONFLOAT]
        if not floating:
            continue
        entry = attribution.get(start, {})
        symbol = entry.get("symbol") or names[0]
        matches = [r for name in set(names + [symbol]) for r in by_name.get(name, [])]
        if image == "bf2" and start in finished_addresses:
            continue
        if image == "libaidll.so" and matches:
            evidence = " | ".join(r.get("note", "") + " " + r.get("live_result_callees", "") for r in matches)
            # Keep unrecognized prose pending. A citation alone is not a verdict.
            cited = re.search(r"(?:0x)?0*" + f"{start:x}" + r"\b", evidence, re.I)
            proved = bool((cited and re.search(r"(?:aidll verdict|compared|both (?:image )?copies.*read|read in both copies)", evidence, re.I))
                          or re.search(r"whole server and AI bodies compared", evidence, re.I))
            copies.append(dict(image=image, address=f"0x{start:08x}", size=size, function=symbol,
                               file=entry.get("file", ""), state="comparison recorded" if proved else "pending: AI copy comparison not recorded",
                               server_addresses="; ".join(sorted({r["elf_address"] for r in matches})), evidence=evidence))
            continue
        excluded = exclusion(entry, names)
        cls, reason = triage(body)
        scalar = next((item for item in body if SSE.match(item[1])), None)
        if scalar:
            cls, reason = "b", f"scalar SSE needs instruction comparison at {scalar[0]:08X} ({scalar[1]})"
        sites = libsites.get(start, [])
        live = [r for r in sites if "live-" in r["consumption_class"]]
        if live:
            cls, reason = "b", "live library result: " + "; ".join(r["call_address"] for r in live)
        rating, evidence = frequency(start, bodies, incoming, image, excluded, dispatch, virtuals, references, code_refs)
        file = entry.get("file", "")
        rows.append(dict(image=image, address=f"0x{start:08x}", size=size, scan_extent=extent,
                         extent_evidence="STT_FUNC size" if size else "[INFERRED] zero size; scan to next function symbol",
                         function=symbol, aliases="; ".join(n for n in names if n != symbol),
                         file=file, attribution="ledger" if file else "unattributed in ledger" if entry else "not in ledger",
                         area=str(Path(file).parent) if file else "unattributed",
                         triage_class=cls, triage_reason=reason,
                         floating_instructions=len(floating),
                         library_call_sites="; ".join(r["call_address"] + " " + r["library_function"] + " " + r["consumption_class"] for r in sites),
                         frequency=rating, frequency_evidence=evidence,
                         direct_callers="; ".join(f"0x{p:08X} {bodies[p][2][0]}" for p in sorted(incoming.get(start, ()))),
                         excluded=excluded, verdict="excluded" if excluded else "not yet compared"))
    return rows, copies, len(bodies)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--ai", required=True, type=Path)
    parser.add_argument("--frequency-only", action="store_true", help="update only frequency columns of existing rows")
    parser.add_argument("--exclude-source-prefix", action="append", default=[])
    parser.add_argument("--dispatch-report", type=Path,
                        help="write every uncalled function's tables and slot-call candidates (requires --frequency-only)")
    args = parser.parse_args()
    if args.dispatch_report and not args.frequency_only:
        parser.error("--dispatch-report requires --frequency-only")
    base = ROOT / "docs/tracks/bf2"
    finished = read_csv(base / "physics-arithmetic.csv") + read_csv(base / "dedicated-arithmetic.csv")
    libraries = read_csv(base / "library-returns.csv")
    dispatch_records = read_csv(base / "server-dispatch-frequency.csv")
    if args.frequency_only:
        rows = read_csv(base / "server-arithmetic-remaining.csv")
        changes = Counter()
        reports = []
        for image, binary in (("bf2", args.server), ("libaidll.so", args.ai)):
            raw = binary.read_bytes()
            expected = {r["image_sha256"] for r in libraries if r["image"] == image}
            if raw[:6] != b"\x7fELF\x01\x01" or raw[18:20] != b"\x03\x00" or expected != {hashlib.sha256(raw).hexdigest()}:
                raise ValueError(f"{image}: expected the ia-32 ELF identity from library-returns.csv")
            bodies, incoming = scan(binary)
            virtuals = virtual_entries(binary)
            references = data_references(binary, bodies)
            code_refs = code_references(bodies)
            dispatch = dispatch_evidence(image, binary, bodies, dispatch_records)
            for row in rows:
                if row["image"] != image or row["file"].startswith(tuple(args.exclude_source_prefix)):
                    continue
                rating, evidence = frequency(int(row["address"], 16), bodies, incoming, image, row["excluded"], dispatch, virtuals, references, code_refs)
                rating, evidence = retain_candidate_frequency(row, rating, evidence)
                before = row["frequency"]
                if before != rating:
                    changes[before, rating] += 1
                    if rating.startswith("per tick") or rating == "per event":
                        print("MOVED", row["address"], row["function"], before, "->", rating)
                row["frequency"], row["frequency_evidence"] = rating, evidence
            if args.dispatch_report:
                reports.extend(dispatch_report(image, bodies, incoming, virtuals, references, rows, code_refs))
        if args.dispatch_report:
            write_csv(args.dispatch_report, reports)
        neutral_frequency_evidence(rows)
        write_csv(base / "server-arithmetic-remaining.csv", rows)
        write_counts(base, rows)
        for (before, after), count in sorted(changes.items()):
            print(count, before, "->", after)
        return
    rows, copies, sources = [], [], []
    for image, binary, ledger in (("bf2", args.server, base / "ledger.csv"),
                                  ("libaidll.so", args.ai, ROOT / "docs/ai-reconstruct/ledger.csv")):
        raw = binary.read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        expected = {r["image_sha256"] for r in libraries if r["image"] == image}
        if raw[:6] != b"\x7fELF\x01\x01" or raw[18:20] != b"\x03\x00" or expected != {digest}:
            raise ValueError(f"{image}: expected the ia-32 ELF identity from library-returns.csv")
        selected, shared, count = inventory(image, binary, read_csv(ledger), finished, libraries, dispatch_records)
        for row in selected:
            row["image_sha256"] = digest
        rows.extend(selected)
        copies.extend(shared)
        sources.append((image, digest, count))
    # Comparison states are handwritten only after whole-function inspection.
    output = base / "server-arithmetic-remaining.csv"
    prior = {(r["image"], r["address"]): r for r in read_csv(output)} if output.exists() else {}
    for row in rows:
        old = prior.get((row["image"], row["address"]))
        row["frequency"], row["frequency_evidence"] = retain_candidate_frequency(
            old, row["frequency"], row["frequency_evidence"])
        row["comparison"] = old.get("comparison", "") if old else ""
        row["test_access"] = old.get("test_access", "") if old else ""
        if old and not row["excluded"]:
            row["verdict"] = old["verdict"]
    rows.sort(key=lambda r: (r["image"], int(r["address"], 16)))
    neutral_frequency_evidence(rows)
    write_csv(output, rows)
    write_csv(base / "server-arithmetic-ai-copies.csv", copies,
              "image,address,size,function,file,state,server_addresses,evidence".split(","))
    write_counts(base, rows)
    for image, digest, count in sources:
        print(image, digest, "function addresses:", count)
    print("remaining", len(rows), "excluded", sum(bool(r["excluded"]) for r in rows))
    print("classes", dict(Counter(r["triage_class"] for r in rows if not r["excluded"])))
    print("frequencies", dict(Counter(r["frequency"] for r in rows if not r["excluded"])))
    print("AI copies", len(copies), dict(Counter(r["state"] for r in copies)))


if __name__ == "__main__":
    main()
