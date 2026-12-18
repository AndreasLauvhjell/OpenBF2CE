"""[CHOSEN, not recovered] Recheck imported client/server comparisons read-only.

This checks bytes, not Linux identities or equivalence of referenced objects.
Function extents come from image-hash-bound ExportClientClassify exports; no
next-entry approximation or prefix match can establish a complete function.
"""
from bisect import bisect_left
import collections
import re
import subprocess

import client_classify as effects
import console_bindings as console
from input_paths import input_path
from pe_ledger import Image


def disassembly(path):
    """Read instruction boundaries and bytes freshly from the original image."""
    result = subprocess.run(["objdump", "-d", "-M", "intel", str(path)],
                            capture_output=True, text=True, check=True)
    instructions = {}
    for line in result.stdout.splitlines():
        match = re.match(r"^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)\s*\S", line)
        if match:
            instructions[int(match[1], 16)] = bytes.fromhex(match[2])
    if not instructions:
        raise ValueError("objdump returned no instruction bytes")
    return instructions


def relative_operand(raw):
    """Supported unprefixed x86 relative control transfers: (offset, width)."""
    if len(raw) == 5 and raw[0] in (0xE8, 0xE9):
        return 1, 4
    if len(raw) == 2 and (raw[0] == 0xEB or 0x70 <= raw[0] <= 0x7F):
        return 1, 1
    if len(raw) == 6 and raw[0] == 0x0F and 0x80 <= raw[1] <= 0x8F:
        return 2, 4
    return None


def signature(pe, entry, ranges, instructions):
    """Return all body bytes plus their mask and relative range boundaries.

    Mask PE HIGHLOW relocation words and external relative branch/call operands.
    Keep internal control-flow displacements, opcodes, constants and field offsets.
    Masks themselves must match across images; a relocation cannot hide an opcode
    difference in the other image. Missing bytes/instructions refuse verification.
    """
    if not ranges or ranges[0][0] != entry:
        raise ValueError("missing entry range")
    result, end = [], entry
    for start, size in ranges:
        if size <= 0 or start < end:
            raise ValueError("invalid body ranges")
        end = start + size
        off = pe.off(start)
        if (off is None or pe.section(start) != ".text" or
                pe.off(end - 1) != off + size - 1 or off + size > len(pe.data)):
            raise ValueError("unreadable body range")
        raw = bytearray(pe.data[off:off + size])
        mask = bytearray(size)
        n = bisect_left(pe.relocations, start - 3)
        while n < len(pe.relocations) and pe.relocations[n] < end:
            address = pe.relocations[n]
            if not start <= address <= end - 4:
                raise ValueError("partial relocation")
            mask[address - start:address - start + 4] = b"\1" * 4
            n += 1
        address = start
        while address < end:
            ins = instructions.get(address)
            if (not ins or address + len(ins) > end or
                    ins != raw[address - start:address - start + len(ins)]):
                raise ValueError("incomplete disassembly")
            operand = relative_operand(ins)
            if operand:
                offset, width = operand
                target = (address + len(ins) + int.from_bytes(ins[offset:], "little", signed=True)) & 0xFFFFFFFF
                if not any(a <= target < a + n for a, n in ranges):
                    index = address - start + offset
                    mask[index:index + width] = b"\1" * width
            address += len(ins)
        for index, hidden in enumerate(mask):
            if hidden:
                raw[index] = 0
        result.append((start - entry, bytes(raw), bytes(mask)))
    return tuple(result)


def compare(row, client_pe, dedicated_pe, client_ranges, dedicated_ranges, client_ins, dedicated_ins):
    """An empty reason admits the complete pair; every other result abstains."""
    address, server = int(row["address"], 16), int(row["server"], 16)
    left, right = client_ranges.get(address, []), dedicated_ranges.get(server, [])
    if not left or not right:
        return "missing function ranges"
    if not int(row["size"]) or sum(n for _, n in left) != int(row["size"]):
        return "client size/ranges mismatch"
    if [(a - address, n) for a, n in left] != [(a - server, n) for a, n in right]:
        return "different function extents"
    try:
        a = signature(client_pe, address, left, client_ins)
        b = signature(dedicated_pe, server, right, dedicated_ins)
    except ValueError as error:
        return str(error)
    return "" if a == b else "masked bytes or masks differ"


def verify(root, rows):
    """Check every fallback candidate; return per-client-entry refusal reasons."""
    game = input_path(None, "BF2_RETAIL_GAME_DIR")
    export = root / "out/name-map/exports"
    images, ranges, instructions = [], [], []
    for name in (console.CLIENT, console.DED):
        path, directory = game / name, export / console.SUBDIRS[name]
        effects.verify_image(path, directory, name)
        pe = Image(path)
        pe.relocations.sort()
        images.append(pe)
        ranges.append({a: sorted(rs) for a, rs in effects.body_ranges(directory / "effects-ranges.tsv").items()})
        instructions.append(disassembly(path))
    failures = {r["address"]: reason for r in rows
                if (reason := compare(r, *images, *ranges, *instructions))}
    counts = collections.Counter(failures.values())
    print(f"server-twin verification: {len(rows):,} checked; {len(rows) - len(failures):,} passed; "
          f"{len(failures):,} refused")
    for reason, count in sorted(counts.items()):
        print(f"  {reason}: {count:,}")
    return failures
