"""[CHOSEN, not recovered] Recheck imported client/server comparisons read-only.

The byte shape is a prerequisite; twin_operands must also prove every masked
reference. This establishes no Linux function identity. The original comparison
uses image-hash-bound ExportClientClassify ranges. twin_routes can correct extents
by conservative flow and prove the explicitly permitted compiler differences.
No next-entry approximation or prefix match can establish a complete function.
"""
from bisect import bisect_left
import collections
import csv
import hashlib
import re
import subprocess

import client_classify as effects
import console_bindings as console
import client_pairings
from input_paths import input_path
from pe_ledger import Image

# The default Ghidra inventory misses these event-maker entries. Each complete
# 38-byte body was read directly: allocation, null arm, GameEvent constructor,
# installed event vtable, and both returns. Maker tables 899D7C/78E2BC align;
# installed getType slots also return the same event ids. These are exact ranges,
# not next-entry estimates. Retain the original bytes as a prerequisite.
REVIEWED_DEDICATED_SHA256 = "6707351b6ecb35198725c69f76dff30edb2c0783745a664b349605e197f7edae"
REVIEWED_DEDICATED_RANGES = {
    0x00436310: (38, "425469bb62705fc8ce2b5061655005731b52481cde80b214da1428fe9ed84605"),
    0x00436340: (38, "0424570f35b174bd3b419630c6a6123bd18f95480ba745f2ec9d8990d7bfb644"),
    0x004364C0: (38, "14c0ecaf72eeb9515ee4e036d4a4adc78b4250cd687c0dec8f39534a07dd96ee"),
    0x004364F0: (38, "5476cd53069b0baaa8b8dfa1f3dabedbcda040ecd83e7918d0a02088e53c99a5"),
    0x00436580: (38, "8baf8804df4399b7d0bbd9959f8b9fabcc49fa87180ce74ea41384c279e0e2b9"),
    0x004365B0: (38, "469ab447f6fe8e967ebad687daacf1c1881cf51f3356b9a1fb672c911876c6c0"),
    0x00436670: (38, "313b8d7bdeae12c9605cf88de37f041b2880fb7a49088af816954661f2b90897"),
    0x004366A0: (38, "3633292ffacf009eba86fbaf51a77b6558ae4cf89984f1eca56798848dde0101"),
    0x004366D0: (38, "fac5f7006655d7bc5f3a5135cc8eb213752e71a7daa48d7739a6244b0e2df5a2"),
    0x00436980: (38, "cccd6a05c5ca3e80c47cb83e038ff08273332dafdc005c4c20d3ea1bc703c68f"),
    0x004369B0: (38, "792ebdde1c6f3d8965a0f9c46037111f57a09220f7f484f645f1b287e0dbf065"),
    0x004369E0: (38, "76e6985669a6601574c8be779c91d789a5297953a30a21b6ff638b003e44fbcf"),
    0x00436A40: (38, "ac2fea15ec09927a7e278d534c016a09555913b53f0835c3e6f85f99f4c8eced"),
    0x00436A70: (38, "ecc4ad5a35ea5ddc139ecd6e8662f4d50edd8edd316494faa78c81804fe836a8"),
}


def supplement_dedicated_ranges(pe, ranges):
    """Add individually checked missing entries only for the exact original PE."""
    if hashlib.sha256(pe.data).hexdigest() != REVIEWED_DEDICATED_SHA256:
        return ranges
    result = dict(ranges)
    for entry, (size, digest) in REVIEWED_DEDICATED_RANGES.items():
        offset = pe.off(entry)
        if (offset is None or pe.section(entry) != ".text" or
                pe.off(entry + size - 1) != offset + size - 1 or
                hashlib.sha256(pe.data[offset:offset + size]).hexdigest() != digest):
            raise ValueError(f"reviewed dedicated body changed: {entry:#010x}")
        body = [(entry, size)]
        if entry in result and result[entry] != body:
            raise ValueError(f"conflicting reviewed dedicated ranges: {entry:#010x}")
        result[entry] = body
    return result


def supplement_client_ranges(pe, ranges):
    """Admit the inspected folded counter omitted from the client function export."""
    if hashlib.sha256(pe.data).hexdigest() != effects.REVIEWED_SHA256:
        return ranges
    address, code = 0x0062E4A0, bytes.fromhex('834150018b4150c3')
    # Client tables8FCBA8/8FCD18 and dedicated7E0868/7E09D8 share this
    # counter body. Complete ADD [ECX+50],1 / MOV EAX,[ECX+50] / RET.
    offset = pe.off(address)
    if offset is None or pe.data[offset:offset + len(code)] != code:
        raise ValueError('reviewed client counter bytes changed')
    result = dict(ranges)
    body = [(address, len(code))]
    if address in result and result[address] != body:
        raise ValueError('conflicting reviewed client counter ranges')
    result[address] = body
    return result


class Instructions(dict):
    """Instruction bytes and their objdump operand-width spellings."""
    def __init__(self):
        super().__init__()
        self.texts = {}


def disassembly(path, reuse=None):
    """Read instruction boundaries and bytes freshly from the original image."""
    result = subprocess.run(["objdump", "-d", "-M", "intel", str(path)],
                            capture_output=True, text=True, check=True)
    instructions = Instructions()
    for line in result.stdout.splitlines():
        match = re.match(r"^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)\s*(\S.*)", line)
        if match:
            pc, raw, text = int(match[1], 16), bytes.fromhex(match[2]), ' '.join(match[3].split())
            # Sharing immutable spellings saves memory for private-image
            # controls. The entire changed image was still disassembled above;
            # no instruction boundary or operand is imported without equality.
            if reuse is not None and reuse.get(pc) == raw and reuse.texts.get(pc) == text:
                raw, text = reuse[pc], reuse.texts[pc]
            instructions[pc], instructions.texts[pc] = raw, text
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
    """Raw shape prerequisite only; twin_operands must also prove masked references."""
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


def missing_control_rows(root, rows, ledger):
    """Replay refusal controls even after their bodies gain source attribution."""
    with (root / 'tools/tracks/fixtures/twin-route-controls.csv').open(newline='') as stream:
        controls = list(csv.DictReader(stream))
    present = {r['address'] for r in rows}
    imported = {r['address']: r for r in ledger}
    result = []
    for control in controls:
        row = imported.get(control['address'])
        if row is None or row['server'] != control['server']:
            raise ValueError('negative control pair changed: ' + control['address'])
        if row['address'] not in present:
            result.append(row)
    return result


def saved(root, rows, ledger, routes):
    """Reuse operand-checked results only for unchanged comparison inputs."""
    import json
    import twin_operands
    try:
        inputs = json.loads((root / 'docs/tracks/client/twin-operand-inputs.json').read_text())
        if inputs['comparison_sha256'] != twin_operands.input_digest(root, ledger):
            raise ValueError('stale operand proof')
        with (root / 'docs/tracks/client/twin-routes.csv').open(newline='') as stream:
            proofs = {(r['address'], r['server'], r['size']): r for r in csv.DictReader(stream)}
    except (OSError, KeyError, ValueError):
        return {r['address']: 'missing or stale operand proof; run --verify-server-twins' for r in rows}
    failures = {}
    for row in rows:
        proof = proofs.get((row['address'], row['server'], row['size']))
        if proof and proof['route']:
            routes[row['address']] = proof['route']
        else:
            failures[row['address']] = proof['reason'] if proof else 'missing operand proof'
    return failures


def verify(root, rows, *, routes=None, ledger=None, console_rows=(), source_bodies=None, proof_context=None,
           publish=True, memory_library_candidate=None):
    """Check every fallback candidate; return per-client-entry refusal reasons."""
    if routes is None:
        routes = {}
    if publish and memory_library_candidate is not None:
        raise ValueError('candidate provider policy cannot publish admissions')
    game = input_path(None, "BF2_RETAIL_GAME_DIR")
    export = root / "out/name-map/exports"
    images, ranges, instructions, paths = [], [], [], []
    for name in (console.CLIENT, console.DED):
        path, directory = game / name, export / console.SUBDIRS[name]
        paths.append(path)
        effects.verify_image(path, directory, name)
        pe = Image(path)
        pe.relocations.sort()
        images.append(pe)
        ranges.append({a: sorted(rs) for a, rs in effects.body_ranges(directory / "effects-ranges.tsv").items()})
        instructions.append(disassembly(path))
    from memory_library_pair import verification_candidate
    memory_library_candidate = verification_candidate(root, game, images, memory_library_candidate)
    ranges[0] = supplement_client_ranges(images[0], ranges[0])
    ranges[1] = supplement_dedicated_ranges(images[1], ranges[1])
    if ledger is None:
        with (root / 'docs/tracks/client/ledger.csv').open(newline='') as stream:
            ledger = list(csv.DictReader(stream))
    if routes is not None:
        import twin_routes
        import twin_operands
        import pe_flow
        import compiler_variants
        # Retain the full compared population when independent source ties
        # remove rows from the live attribution fallback. These extra decisions
        # are diagnostic only and never replace an existing source tie.
        with (root / 'tools/tracks/fixtures/twin-candidate-scope.csv').open(newline='') as stream:
            scope = list(csv.DictReader(stream))
        imported = {r['address']: r for r in ledger}
        if len(scope) != 9915 or len({r['address'] for r in scope}) != len(scope):
            raise ValueError('incomplete frozen twin candidate scope')
        for row in scope:
            row = client_pairings.corrected(row)
            current = imported.get(row['address'])
            if current is None or any(row[k] != current[k] for k in ('address', 'server', 'size')):
                raise ValueError('frozen twin candidate key changed: ' + row['address'])
        live_addresses = {r['address'] for r in rows}
        missing = [imported[r['address']] for r in scope if r['address'] not in live_addresses]
        checked_rows = sorted(rows + missing, key=lambda r: r['address'])
        cleanups = twin_routes.delete_cleanup_facts(game, images)
        flows = [pe_flow.Flow(path, pe, rs, ins, cleanup_facts=facts)
                 for path, pe, rs, ins, facts in zip(paths, images, ranges, instructions, cleanups)]
        operands = twin_operands.Operands(images, ranges, instructions, flows, ledger,
                                          compiler_variants.protection(images[1]))
        operands.memory_library_candidate = memory_library_candidate
        operands.establish_constants((root / 'Code/BF2/External/zlib-1.2.3/crc32.h').read_text())
        if source_bodies is None:
            with (root / 'docs/tracks/client/bodies.csv').open(newline='') as stream:
                source_bodies = list(csv.DictReader(stream))
        operands.correspondence.load_sources(root, source_bodies)
        operands.census.prepare([(int(r['address'], 16), int(r['server'], 16)) for r in checked_rows])
        operands.correspondence.seed(operands)
        legacy_results = twin_routes.verify_export_passes(root, images, ranges, instructions, operands)
        operands.recheck_scope(root, publish=publish)
        operands.recheck_cleanups(root, publish=publish)
        records = twin_routes.inspect(checked_rows, images, ranges, instructions, paths, ledger,
                                      root=root, legacy_results=legacy_results, operands=operands)
        operands.settle_conflicts(records)
        operands.correspondence.seed(operands)
        operands.correspondence.establish_tables(operands, records)
        # Source attribution can remove a refusal control from the fallback
        # candidates. Keep checking that original pair without publishing it as
        # a live fallback or changing either acceptance rule or hold-out sample.
        controls = missing_control_rows(root, rows, ledger)
        control_records = (twin_routes.inspect(controls, images, ranges, instructions, paths, ledger,
                                              legacy_results=legacy_results) if controls else [])
        twin_routes.verify_holdouts(root, records + control_records, tightened=True)
        import twin_controls
        control_results = twin_controls.verify(operands) if publish else []
        print(f'masked-operand adversarial controls: {len(control_results)} refused', flush=True)
        if publish:
            write_controls(root, control_results)
        operands.recheck_strings(root, publish=publish)
        operands.recheck_sites()
        operands.recheck_dependencies(root, records, publish=publish)
        if publish:
            twin_routes.publish(root, records, console_rows)
            operands.publish(root)
        routes.update({r['address']: r['route'] for r in records if r['route'] and r['address'] in live_addresses})
        failures = {r['address']: r['reason'] for r in records if not r['route'] and r['address'] in live_addresses}
        if proof_context is not None:
            proof_context['operands'] = operands
            proof_context['records'] = records
    counts = collections.Counter(failures.values())
    print(f"server-twin verification: {len(rows):,} checked; {len(rows) - len(failures):,} passed; "
          f"{len(failures):,} refused")
    for reason, count in sorted(counts.items()):
        print(f"  {reason}: {count:,}")
    return failures


def write_controls(root, control_results):
    with (root / 'docs/tracks/client/twin-mutation-controls.csv').open('w', newline='') as stream:
        writer = csv.DictWriter(stream, ('control', 'reason', 'baseline', 'focused_reason',
                                          'baseline_focus', 'new_local_failures'), lineterminator='\n')
        writer.writeheader()
        writer.writerows(control_results)
