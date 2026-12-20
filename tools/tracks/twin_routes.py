"""[CHOSEN, not recovered] Image-checked extent and compiler twin routes.

The exported-range shape comparison runs first; masked-operand proof is mandatory
for every route. Flow corrections and compiler normalization apply after the
exported comparison refuses; the imported size remains mandatory.
"""
import collections
import csv
import hashlib
import json
import difflib
import re
from bisect import bisect_left
from pathlib import Path

import compiler_variants
import pe_flow
import server_twins
import twin_operands

# Irregular extents require individual identity/classification evidence, not this
# rule. In particular the export includes CRT EH frames and switch-table spans.
IRREGULAR = {
    0x4021d0, 0x4023a0, 0x402730, 0x444b40, 0x4eeb30, 0x54cd80,
    0x595b40, 0x596f90, 0x5a5e80, 0x5b3720, 0x70ddd0, 0x723770,
    0x7f44b0, 0x7f4d80, 0x83d82b, 0x83da7d, 0x83daa1,
    0x83db55, 0x83db68, 0x83db99,
}
ROUTES = ('server-twin', 'compiler-variant-twin')
HOLDOUT_SEEDS = {'flow': 2026120301, 'compiler-variant-twin': 2026120302}


def verify_delete_wrappers(images):
    """Attest scalar and array wrappers before treating their calls as returning."""
    for pe, entries, slot, expected_module in zip(images,
            ((0x402d10, 0x402d20), (0x402390, 0x4023a0)), (0x87f660, 0x783568),
            ('Memory.dll', 'Memory_w32ded.dll')):
        code = bytes.fromhex('558bec5dff25') + slot.to_bytes(4, 'little')
        module, _, name = pe.imports.get(slot, '').partition('!')
        if module.lower() != expected_module.lower() or name != '?bf_free@memory@hfe@dice@@YAXPAX@Z':
            raise ValueError('delete wrapper no longer imports bf_free')
        for entry in entries:
            offset = pe.off(entry)
            if offset is None or pe.data[offset:offset + len(code)] != code:
                raise ValueError(f'delete wrapper changed: {entry:#x}')


def delete_cleanup_facts(game, images):
    """Prove import-tail cleanup from each image's complete memory-DLL bf_free body."""
    from pe_ledger import Image
    verify_delete_wrappers(images)
    entry, size = 0x10002060, 184
    results = []
    for module, expected, entries in (
            ('Memory.dll', 'e7e2de04a5026b8a1fee2c12b2df708f88f109fceebdc23d2c644d7d08de0d99',
             (0x402d10, 0x402d20)),
            ('Memory_w32ded.dll', '8ff5c622ed2ed1c567a18fe74ed90fdae748c552221c2a5641720e9797f15b4d',
             (0x402390, 0x4023a0))):
        path = game / module
        pe = Image(path)
        offset = pe.off(entry)
        if (pe.exports.get(entry) != ['?bf_free@memory@hfe@dice@@YAXPAX@Z'] or offset is None or
                hashlib.sha256(pe.data[offset:offset + size]).hexdigest() != expected):
            raise ValueError(module + ' bf_free cleanup body changed')
        flow = pe_flow.Flow(path, pe, {entry: [(entry, size)]})
        proof = flow.return_cleanup(entry)
        if proof != (0, [0x10002117]):
            raise ValueError(module + ' bf_free no longer has uniform cdecl cleanup')
        results.append({a: proof for a in entries})
    return results


def matching_switches(a, b):
    """Keep the ordered case destinations, not just the set of reached blocks."""
    return ([[pc - a.entry for pc in targets] for _, targets in a.tables] ==
            [[pc - b.entry for pc in targets] for _, targets in b.tables])


def diagnostic_kind(a, b, images, security, refusal=''):
    """Describe refusals; this deliberately lossy shape can never accept a twin."""
    def shape(body, pe, protection=None):
        items = sorted(body.instructions.items())
        cookie = protection and any(raw == b'\xa1' + protection.cookie.to_bytes(4, 'little')
                                    for _, (raw, _) in items)
        result = []
        for address, (raw, text) in items:
            if raw in pe_flow.ALIGNMENT and raw != b'\xcc':
                continue
            if text in ('push ebp', 'mov ebp, esp', 'pop ebp', 'mov esp, ebp', 'leave'):
                continue
            target = pe_flow.relative(raw, address)
            if cookie and (raw == b'\xa1' + protection.cookie.to_bytes(4, 'little') or
                           (text in ('mov dword ptr [ebp - 0x4], eax', 'mov ecx, dword ptr [ebp - 0x4]')) or
                           (text.startswith('call ') and target == protection.check)):
                continue
            text = re.sub(r'\s*<[^>]*>', '', text)
            if target is not None:
                text = text.split()[0] + (' internal' if target in body.instructions else ' direct')
            elif pe_flow.import_slot(raw) in pe.imports:
                text = text.split()[0] + ' import:' + pe.imports[pe_flow.import_slot(raw)].split('!')[-1]
            else:
                i = bisect_left(pe.relocations, address)
                while i < len(pe.relocations) and pe.relocations[i] <= address + len(raw) - 4:
                    reloc = pe.relocations[i]
                    value = int.from_bytes(raw[reloc - address:reloc - address + 4], 'little')
                    text = re.sub(rf'\b0x{value:x}\b', 'relocation', text)
                    i += 1
                text = re.sub(r'\[(?:ebp|esp)[^\]]*\]', '[stack]', text)
                text = re.sub(r'^(sub|add) esp, 0x[0-9a-f]+$', r'\1 esp, allocation', text)
            result.append(text)
        return result
    left, right = shape(a, images[0]), shape(b, images[1], security)
    if refusal == 'unproved paired direct callee':
        return 'client/dedicated callee identity unproved'
    if left == right:
        return 'compiler variant: proof pending'
    def without_field_offsets(items):
        return [re.sub(r'(\[e[a-z]{2}) [+-] 0x[0-9a-f]+(\])', r'\1 + field\2', t)
                for t in items]
    if without_field_offsets(left) == without_field_offsets(right):
        return 'client/dedicated field offsets differ'
    if max(len(left), len(right)) <= 6:
        return 'stub: individual inspection pending'
    matcher = difflib.SequenceMatcher(None, left, right, autojunk=False)
    dl, dr = [], []
    for tag, i, j, k, n in matcher.get_opcodes():
        if tag != 'equal':
            dl += left[i:j]
            dr += right[k:n]
    calls_l = [t for t in dl if t.startswith('call ')]
    calls_r = [t for t in dr if t.startswith('call ')]
    if calls_l or calls_r:
        return 'client/dedicated calls differ'
    if len(dl) + len(dr) <= 8:
        return 'peephole/layout candidate: not equivalent by rule'
    return 'larger instruction/layout difference: inspection pending'


def verify_export_passes(root, images, ranges, instructions, operands=None):
    path = root / 'tools/tracks/fixtures/twin-export-pass-scope.csv'
    if not path.exists():
        raise ValueError('missing original export-pass scope')
    with path.open(newline='') as stream:
        rows = list(csv.DictReader(stream))
    if len(rows) != 8796 or len({r['address'] for r in rows}) != len(rows):
        raise ValueError('original export-pass scope changed')
    results = {}
    for row in rows:
        if len(results) % 1000 == 0:
            print(f'exported-range recheck: {len(results):,}/{len(rows):,}', flush=True)
        if operands is not None:
            operands.begin()
        reason = server_twins.compare(row, *images, *ranges, *instructions)
        if not reason and operands is not None:
            operands.begin()
            try:
                spans = [rs[int(row[key], 16)] for rs, key in zip(ranges, ('address', 'server'))]
                operands.references(operands.export_items(0, spans[0]), operands.export_items(1, spans[1]),
                                    'exported-ranges', ranges=spans)
                operands.commit()
            except ValueError as error:
                reason = str(error)
        results[(row['address'], row['server'], row['size'])] = reason
        if operands is not None:
            operands.record(row, 'exported-ranges', reason)
    print(f'exported-range recheck: {len(rows):,} checked; {sum(not r for r in results.values()):,} passed', flush=True)
    return results


def callee_twins(ledger):
    """Only `same` permits identity; minor/diff/lib/layout/stub do not."""
    return twin_operands.callee_twins(ledger)


def inspect(rows, images, ranges, instructions, paths, ledger, *, root=None, legacy_results=None,
            operands=None):
    verify_delete_wrappers(images)
    flows = (operands.flows if operands is not None else
             [pe_flow.Flow(path, pe, rs, ins) for path, pe, rs, ins in zip(paths, images, ranges, instructions)])
    if root is not None:
        verify_nonreturn_controls(root, flows, ranges)
    twins = callee_twins(ledger)
    security = compiler_variants.protection(images[1])
    operands = operands or twin_operands.Operands(images, ranges, instructions, flows, ledger, security)
    results = []
    for row in rows:
        if len(results) % 1000 == 0:
            print(f'twin routes: {len(results):,}/{len(rows):,}', flush=True)
        operands.begin()
        address, server = int(row['address'], 16), int(row['server'], 16)
        key = row['address'], row['server'], row['size']
        legacy = (legacy_results[key] if legacy_results is not None and key in legacy_results else
                  server_twins.compare(row, *images, *ranges, *instructions))
        record = dict(address=row['address'], server=row['server'], size=row['size'],
                      legacy=legacy, route='', basis='', reason=legacy,
                      client_ranges=[], dedicated_ranges=[], client_tables=[], dedicated_tables=[],
                      slots=[], residual_kind='')
        if not legacy and row['kind'] == 'same':
            operands.begin()
            try:
                spans = [ranges[0][address], ranges[1][server]]
                operands.references(operands.export_items(0, spans[0]), operands.export_items(1, spans[1]),
                                    'exported-ranges', ranges=spans)
                operands.commit()
                record.update(route='server-twin', basis='exported-ranges', reason='')
            except ValueError as error:
                record.update(reason=str(error), residual_kind='masked operand proof refused')
        elif address in IRREGULAR:
            record['reason'] = 'individual irregular extent'
            record['residual_kind'] = 'irregular: individual inspection pending'
        elif int(row['size']) > 0:
            try:
                a, b = [flow.body(entry, int(row['size']))
                        for flow, entry in zip(flows, (address, server))]
                record.update(client_ranges=a.ranges, dedicated_ranges=b.ranges,
                              client_tables=a.tables, dedicated_tables=b.tables)
                if a.size != int(row['size']):
                    raise ValueError('reachable size differs from imported ledger')
                reason = server_twins.compare(row, *images, {address: a.ranges}, {server: b.ranges},
                    {x: v[0] for x, v in a.instructions.items()},
                    {x: v[0] for x, v in b.instructions.items()})
                if not reason and not matching_switches(a, b):
                    reason = 'different ordered switch destinations'
                if not reason:
                    operands.begin()
                    try:
                        operands.references(operands.items(a), operands.items(b), 'flow',
                                            ranges=(a.ranges, b.ranges))
                        operands.commit()
                        record.update(route='server-twin', basis='flow', reason='')
                    except ValueError as error:
                        reason = str(error)
                        record.update(reason=reason, residual_kind='masked operand proof refused')
                if reason:
                    operands.begin()
                    try:
                        slots = operands.variant(a, b)
                        reason = ''
                        operands.commit()
                    except ValueError as error:
                        reason, slots = str(error), ()
                    record.update(reason=reason, slots=slots)
                    if not reason:
                        record.update(route='compiler-variant-twin', basis='compiler-variant-twin')
                    else:
                        record['residual_kind'] = diagnostic_kind(a, b, images, security, reason)
            except ValueError as error:
                record['reason'] = str(error)
                record['residual_kind'] = 'extent: individual inspection pending'
        results.append(record)
        if record['route']:
            record['dependencies'] = list(operands.events)
        else:
            record['dependencies'] = []
        operands.record(row, record['basis'] or 'refused', record['reason'])
    return results


def verify_holdouts(root, records, tightened=False):
    """A reviewed seeded sample gates each rule; stale or wrong judgments stop it."""
    import random
    path = root / 'tools/tracks/fixtures/twin-route-holdout.csv'
    if not path.exists():
        raise ValueError('missing twin-route holdout')
    with path.open(newline='') as stream:
        reviews = list(csv.DictReader(stream))
    for basis, seed in HOLDOUT_SEEDS.items():
        population = sorted(r['address'] for r in records if r['basis'] == basis)
        if len(population) < 30 and not tightened:
            raise ValueError('incomplete twin-route holdout population: ' + basis)
        sample = [r for r in reviews if r['basis'] == basis]
        if tightened:
            # Keep the historical judgments without judging a new population.
            # A stronger operand check may refuse a previously reviewed pair.
            with (root / 'tools/tracks/fixtures/twin-operand-scope.csv').open(newline='') as stream:
                original = sorted(r['address'] for r in csv.DictReader(stream) if r['basis'] == basis)
            original_digest = hashlib.sha256('\n'.join(original).encode()).hexdigest()
            original_selected = sorted(random.Random(seed).sample(original, 30))
            if (sorted(r['address'] for r in sample) != original_selected or
                    any(r['judgment'] != 'right' or int(r['seed']) != seed or
                        r.get('population_sha256') != original_digest or not r['detail'] for r in sample)):
                raise ValueError('invalid historical twin-route holdout: ' + basis)
            continue
        digest = hashlib.sha256('\n'.join(population).encode()).hexdigest()
        selected = sorted(random.Random(seed).sample(population, 30))
        if (sorted(r['address'] for r in sample) != selected or
                any(r['judgment'] != 'right' or int(r['seed']) != seed or
                    r.get('population_sha256') != digest or not r['detail'] for r in sample)):
            raise ValueError(f'wrong or stale twin-route holdout: {basis}; '
                             f'population={len(population)}, sha256={digest}, selected={selected}')
    controls_path = root / 'tools/tracks/fixtures/twin-route-controls.csv'
    if not controls_path.exists():
        raise ValueError('missing compiler-variant negative controls')
    with controls_path.open(newline='') as stream:
        controls = list(csv.DictReader(stream))
    by_address = {r['address']: r for r in records}
    if len(controls) < 10 or len({r['address'] for r in controls}) != len(controls):
        raise ValueError('incomplete compiler-variant negative controls')
    for control in controls:
        record = by_address.get(control['address'])
        if record is None or record['route'] or not record['reason']:
            raise ValueError('compiler-variant negative control accepted or missing: ' + control['address'])


def verify_nonreturn_controls(root, flows, ranges):
    path = root / 'tools/tracks/fixtures/twin-nonreturn-controls.csv'
    if not path.exists():
        raise ValueError('missing non-return extent controls')
    with path.open(newline='') as stream:
        controls = list(csv.DictReader(stream))
    for side in (0, 1):
        selected = [r for r in controls if int(r['side']) == side]
        if len(selected) < 10:
            raise ValueError('incomplete non-return extent controls')
        for row in selected:
            entry = int(row['address'], 16)
            before = [tuple(r) for r in json.loads(row['before'])]
            body = flows[side].body(entry, int(row['size']))
            if ranges[side].get(entry) != before or body.ranges != before:
                raise ValueError('non-return extent changed: ' + row['address'])
            pc = int(row['terminal'], 16)
            raw, text = body.instructions[pc]
            target = pe_flow.relative(raw, pc)
            if not text.startswith('call ') or not (
                    pe_flow.import_slot(raw) in flows[side].nonreturn_slots or
                    (target is not None and flows[side].nonreturn(target))):
                raise ValueError('unproved non-return control: ' + row['address'])


def publish(root, records, console_rows=()):
    import console_bindings
    owners = collections.defaultdict(list)
    for row in console_rows:
        if row['image'] != console_bindings.CLIENT:
            continue
        for field in ('initializer', 'constructor'):
            owners[row[field]].append((row, field))
        for address, slot in zip(row['slots'].split(';'), console_bindings.SLOTS):
            owners[address].append((row, slot))
    for record in records:
        record['console_evidence'] = ''
        if not record['route'] and record['address'] in owners:
            record['residual_kind'] = 'console hook/static registration: source proof pending'
            reasons = collections.defaultdict(set)
            for r, slot in owners[record['address']]:
                reason = r['source_reason'] or (
                    'initializer is outside console-source member rules' if slot == 'initializer' else
                    'all folded owners and declared source members must be tied')
                reasons[slot, reason].add(r['console_name'])
            # A folded base hook can have thousands of owners. Retain exact
            # reason counts and representative names without an oversized cell.
            record['console_evidence'] = '; '.join(
                f"{slot}: {reason} ({len(names)} owners; " + ', '.join(sorted(names)[:3]) + ')'
                for (slot, reason), names in sorted(reasons.items()))
    directory = root / 'docs/tracks/client'
    path = directory / 'twin-routes.csv'
    fields = ('address', 'server', 'size', 'legacy', 'route', 'basis', 'reason',
              'client_ranges', 'dedicated_ranges', 'client_tables', 'dedicated_tables',
              'slots', 'residual_kind', 'console_evidence')
    with path.open('w', newline='') as stream:
        writer = csv.DictWriter(stream, fields, lineterminator='\n')
        writer.writeheader()
        for record in records:
            record = dict(record)
            record.pop('dependencies', None)
            for key in ('client_ranges', 'dedicated_ranges', 'client_tables', 'dedicated_tables', 'slots'):
                record[key] = json.dumps(record[key], separators=(',', ':'))
            writer.writerow(record)
    return collections.Counter(r['basis'] or r['reason'] for r in records)
