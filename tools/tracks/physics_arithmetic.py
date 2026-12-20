#!/usr/bin/env python3
"""Inventory dedicated movement arithmetic from original ELF instructions.

[CHOSEN, not recovered] Selection/bookkeeping only. The ledger supplies source
attribution, never instruction counts or function sizes. Run with --binary pointing
to the original ia-32 server. Zero-count functions remain visible in the table.
Priority is an inspection order, not an equivalence or gameplay claim.
"""
import argparse
import csv
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
OBJECT_FILES = {
    "Game/" + name + ".cpp" for name in (
        "CarEngine", "Engine", "EngineBase", "FloatingBundle", "ForceObject",
        "LandingGear", "RotationalBundle", "Rotor", "Soldier", "SoldierAnimation",
        "SoldierTemplate", "Spring", "Wing", "DynamicBundle", "Parachute",
        "PlayerControlObject", "PlayerControlObjectHelpers", "PlayerControlObjectUtils",
        "AntennaObject", "DropVehicle", "GrapplingHookRope", "GrapplingHookRopeContainer",
        "RopeLink", "Zipline", "ZiplineContainer", "ZiplineRope",
        "RemoteControlledObject", "TurnableRemoteControlledObject", "UAVVehicle", "UAVVehicleManager",
        "Ladder", "LadderContainer")
} | {name + ".cpp" for name in (
    "EngineTemplate", "LandingGearTemplate", "RotationalBundleLeaves",
    "RotationalBundleTemplate", "TemplateLeaves", "Base/SimpleObjectTemplate",
    "Base/SimpleObject", "Base/Bundle", "WindAffector")}
OBJECT_FILES |= {"Game/SoldierTemplate.h", "Game/PlayerControlObject.h",
                 "RotationalBundleTemplate.h", "TemplateLeaves.h",
                 "Base/SimpleObjectTemplate.h", "Game/GrapplingHookRope.h"}
ARITHMETIC = re.compile(r"^fi?(?:add|subr?|mul|divr?)(?:p|s|l)?$")
SPECIAL = {"fsqrt", "fpatan", "fsin", "fcos", "frndint"}
COMPARE = re.compile(r"^(?:f(?:u?com|tst)|fcmov)")
CONVERSION = re.compile(r"^(?:cvtt?|vcvtt?)(?:ss|sd|si|usi)2(?:ss|sd|si|usi)(?:l|q)?$")
INSTRUCTION = re.compile(r"^\s*([0-9a-fA-F]+):\s+(?:(?:[0-9a-fA-F]{2})\s+)+([a-z][a-z0-9]*)\b")


def triage(instructions):
    """Conservatively prove isolated binary32 operations along every local path.

    Stack entries record whether arithmetic has occurred since a memory load.
    A store without a pop does not erase that fact. Unknown stack effects, joins
    with different depths and floating returns from calls require full comparison.
    This classifies precision risk, never source equivalence.
    """
    if not instructions:
        raise ValueError("empty ELF instruction range")
    by_address = {address: i for i, (address, _, _) in enumerate(instructions)}
    pending, seen = [(0, ())], {}
    while pending:
        index, incoming = pending.pop()
        if index in seen:
            if seen[index] != incoming:
                return "b", f"x87 stack state differs at join {instructions[index][0]:08X}"
            continue
        seen[index] = incoming
        address, op, operands = instructions[index]
        stack = list(incoming)
        regs = [int(n or 0) for n in re.findall(r"%st(?:\((\d+)\))?", operands)]
        def fail(reason):
            return "b", f"{reason} at {address:08X} ({op})"
        try:
            if op in ("flds", "fldl", "fldt", "filds", "fildl", "fildll", "fldz", "fld1", "fldpi", "fldl2e", "fldl2t", "fldln2", "fldlg2"):
                stack.insert(0, False)
            elif op == "fld":
                stack.insert(0, stack[regs[0]])
            elif op == "fxch":
                n = regs[0] if regs else 1
                stack[0], stack[n] = stack[n], stack[0]
            elif op in ("fst", "fstp"):
                stack[regs[0]] = stack[0]
                if op == "fstp": stack.pop(0)
            elif op.startswith(("fsts", "fstps", "fstpl", "fstpt", "fstl", "fstt", "fist")):
                if not stack: return fail("unmodelled floating call return or stack underflow")
                if stack[0] and not op.startswith(("fsts", "fstps")):
                    return fail("arithmetic reaches a non-binary32 store")
                if op.startswith(("fstp", "fistp")): stack.pop(0)
            elif ARITHMETIC.fullmatch(op) or op in SPECIAL:
                used = list(set([0] + regs))
                if op == "fpatan": used = [0, 1]
                if any(stack[n] for n in used):
                    return fail("arithmetic consumes a live arithmetic result")
                if op.endswith("p") and len(regs) != 2:
                    return fail("implicit popping arithmetic operands require comparison")
                dest = 1 if op == "fpatan" else regs[-1] if len(regs) == 2 else 0
                stack[dest] = True
                if op.endswith("p") or op == "fpatan": stack.pop(0)
            elif op.startswith(("fcom", "fucom", "ftst")):
                used = [0, 1] if op in ("fcompp", "fucompp") else list(set([0] + regs))
                if any(stack[n] for n in used):
                    return fail("comparison consumes a live arithmetic result")
                if op in ("fcompp", "fucompp"): stack.pop(0); stack.pop(0)
                elif op in ("fcomp", "fcomps", "fcompl", "fucomp", "fcomip", "fucomip", "fcompi", "fucompi"): stack.pop(0)
            elif op in ("fabs", "fchs"):
                stack[0] = stack[0]
            elif op.startswith("f") and op not in ("fnstsw", "fstsw", "fnstcw", "fstcw", "fldcw", "fwait", "fnclex", "fclex", "fnop"):
                return fail("unmodelled x87 instruction")
            elif op.startswith("call") and stack:
                return fail("x87 value live across call")
            elif op.startswith("ret"):
                if any(stack): return fail("live arithmetic return")
                continue
        except IndexError:
            return fail("unmodelled floating call return or stack underflow")
        outgoing = tuple(stack)
        if op.startswith("j"):
            target = re.match(r"(?:0x)?([0-9a-fA-F]+)\b", operands)
            if not target or int(target[1], 16) not in by_address:
                return fail("nonlocal or indirect branch")
            pending.append((by_address[int(target[1], 16)], outgoing))
            if op.startswith("jmp"): continue
        if index + 1 < len(instructions): pending.append((index + 1, outgoing))
    return "a", "Every modelled arithmetic result is stored to binary32 before reuse; comparisons/conversions use loaded values; no live arithmetic crosses calls or returns."


def triage_table(binary, table, selection, sequences=None):
    """Extract every candidate range once, preserving existing comparison states."""
    import bisect
    disassembly = subprocess.check_output(["objdump", "-d", str(binary)], text=True)
    instructions = []
    for line in disassembly.splitlines():
        match = INSTRUCTION.match(line)
        if match:
            instructions.append((int(match[1], 16), match[2], line[match.end():].strip()))
    addresses = [instruction[0] for instruction in instructions]
    with selection.open(newline="") as stream:
        sizes = {row["elf_address"]: int(row["size"]) for row in csv.DictReader(stream)}
    with table.open(newline="") as stream:
        reader = csv.DictReader(stream)
        fields, rows = list(reader.fieldnames), list(reader)
    for line, row in enumerate(rows, 2):
        if None in row or None in row.values():
            raise ValueError(f"{table}:{line}: row does not match the CSV header; table was not changed")
    for field in ("triage_class", "triage_reason"):
        if field not in fields: fields.append(field)
    extracted = []
    for row in rows:
        start = int(row["elf_address"], 16)
        begin = bisect.bisect_left(addresses, start)
        end = bisect.bisect_left(addresses, start + sizes[row["elf_address"]])
        body = instructions[begin:end]
        row["triage_class"], row["triage_reason"] = triage(body)
        extracted.append(dict(function=row["function"], elf_address=row["elf_address"],
                              instructions=body,
                              x87=[item for item in body if item[1].startswith("f")]))
    with table.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader(); writer.writerows(rows)
    if sequences:
        import json
        sequences.write_text(json.dumps(extracted, indent=2) + "\n")
    from collections import Counter
    print(dict(Counter(row["triage_class"] for row in rows)))


def in_scope(file):
    return (file.startswith(("Code/BF2/Physics/", "Code/BF2/Game/Objects/Networkables/"))
        or file in {f"Code/BF2/Math/{name}.{extension}" for name in
                    ("Mat4", "Vec3", "Quat", "Mat3", "LocalBoundingBox", "Intersect", "Plane3", "TriangleToAABBIntersection")
                    for extension in ("cpp", "h")}
        or file in {f"Code/BF2/Animation/BoneAnimation/{name}.cpp" for name in ("RagDoll", "RagDollTemplate")}
        or (
        file.startswith("Code/BF2/Game/Objects/") and
        file.removeprefix("Code/BF2/Game/Objects/") in OBJECT_FILES))


def counts(mnemonics):
    result = dict(x87_arithmetic=0, x87_special=0, x87_integer_store=0,
                  sse_scalar_conversion=0, x87_compare_select=0, x87_sign=0, sse_scalar_compare=0)
    for mnemonic in mnemonics:
        if ARITHMETIC.fullmatch(mnemonic): result["x87_arithmetic"] += 1
        if mnemonic in SPECIAL: result["x87_special"] += 1
        if mnemonic.startswith("fistp"): result["x87_integer_store"] += 1
        if CONVERSION.fullmatch(mnemonic): result["sse_scalar_conversion"] += 1
        if COMPARE.match(mnemonic): result["x87_compare_select"] += 1
        if mnemonic in ("fabs", "fchs"): result["x87_sign"] += 1
        if mnemonic in ("ucomiss", "ucomisd", "comiss", "comisd", "vucomiss", "vucomisd", "vcomiss", "vcomisd"):
            result["sse_scalar_compare"] += 1
    return result


def priority(function, file):
    method = function.split("(",1)[0].rsplit("::",1)[-1].lower()
    area = file + " " + function.split("(",1)[0]
    if "/Networkables/" in file: return 11
    if "PhysicsNode" in area and method in (
            "updatephysics", "updatepositionalphysics", "updaterotationalphysics", "postframeupdate",
            "getdragmod", "updatepositionaldragsimple", "updaterotationaldragsimple",
            "updatepositionaldragadvanced", "updaterotationaldragadvanced", "addpositionalspeed"):
        return 1
    if "Mat4" in area and method in ("rotmult", "setrotateaboutline"): return 1
    if "Soldier" in area: return 8
    if "ForceObject" in area: return 2
    if any(x in area for x in ("PhysicsNode", "PhysicsNodeManager")):
        if method in ("updatephysics", "updatepositionalphysics", "updaterotationalphysics", "postframeupdate"):
            return 1
        if any(x in method for x in ("gravity", "drag", "force", "acceleration", "velocity", "speed")): return 2
        if any(x in method for x in ("impulse", "friction", "inertia")): return 3
    if any(x in area for x in ("Response", "CollisionManager")): return 3
    if "Spring" in area or "LandingGear" in area: return 4
    if "Engine" in area or "Rotor" in area: return 5
    if "Wing" in area: return 6
    if "Floating" in area: return 7
    if "Parachute" in area or "PlayerControlObject" in area: return 8
    if "RotationalBundle" in area: return 9
    return 10


def inventory(binary, ledger):
    # A complete local disassembly avoids per-function subprocess overhead. Match
    # instructions to symbol-table ranges, including aliases at the same address.
    symbols = subprocess.check_output(["objdump", "-t", str(binary)], text=True)
    sizes = {}
    for line in symbols.splitlines():
        parts = line.split()
        if len(parts) >= 6 and parts[2] == "F" and parts[3] == ".text":
            sizes[(int(parts[0], 16), parts[-1])] = int(parts[4], 16)
    disassembly = subprocess.check_output(["objdump", "-d", str(binary)], text=True)
    instructions = []
    for line in disassembly.splitlines():
        match = INSTRUCTION.match(line)
        if match: instructions.append((int(match[1], 16), match[2]))
    import bisect
    addresses = [address for address, _ in instructions]
    sizes_by_address = {}
    for (address, _), size in sizes.items():
        sizes_by_address.setdefault(address, set()).add(size)
    rows = []
    for entry in ledger:
        if entry["image"] != "bf2" or not in_scope(entry["file"]): continue
        address = int(entry["address"], 16)
        available = sizes_by_address.get(address, set())
        if len(available) != 1:
            raise ValueError(f"missing or ambiguous ELF function size at {entry['address']}")
        size = next(iter(available))
        begin, end = bisect.bisect_left(addresses, address), bisect.bisect_left(addresses, address + size)
        count = counts(mnemonic for _, mnemonic in instructions[begin:end])
        rows.append(dict(function=entry["symbol"], elf_address=f"0x{address:08x}",
                         file=entry["file"], **count, size=size,
                         candidate=int(sum(count.values()) > 0),
                         priority=priority(entry["symbol"], entry["file"])))
    return sorted(rows, key=lambda row: (row["priority"], int(row["elf_address"], 16), row["function"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--ledger", type=Path, default=ROOT / "docs/tracks/bf2/ledger.csv")
    parser.add_argument("--output", type=Path, default=ROOT / "docs/tracks/bf2/physics-arithmetic-selection.csv")
    parser.add_argument("--files-output", type=Path, default=ROOT / "docs/tracks/bf2/physics-arithmetic-files.csv")
    parser.add_argument("--triage-table", type=Path,
                        help="classify the comparison table instead of regenerating selection")
    parser.add_argument("--sequences", type=Path, help="optional scratch JSON of extracted instructions")
    args = parser.parse_args()
    if args.triage_table:
        triage_table(args.binary, args.triage_table, args.output, args.sequences)
        return
    with args.ledger.open(newline="") as stream: rows = inventory(args.binary, csv.DictReader(stream))
    with args.output.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    with args.files_output.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=["file","functions","candidates"],lineterminator="\n")
        writer.writeheader()
        for file in sorted(set(row["file"] for row in rows)):
            attributed = [row for row in rows if row["file"] == file]
            writer.writerow(dict(file=file,functions=len(attributed),
                                 candidates=sum(row["candidate"] for row in attributed)))
    print(f"{len(rows)} functions; {sum(row['candidate'] for row in rows)} candidates; "
          f"{len(set(row['file'] for row in rows))} files")


if __name__ == "__main__":
    main()
