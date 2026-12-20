#!/usr/bin/env python3
"""[CHOSEN, not recovered] Explain order-candidate identity and comparison gaps.

Completed callers, independently sourced identities and bounded runs supply
diagnostic choices. Shape-only searches never change the pairing ledger or body
admissions. Every unresolved row retains its complete local candidate set.
"""
import argparse
from bisect import bisect_left
import collections
import csv
import hashlib
import json
from pathlib import Path

from callee_correspondence import Correspondence
import compiler_variants
from input_paths import input_path
import server_twins
from twin_differences import changed_classes, context
from twin_roots import csv_text
from seh_scope import read as image_bytes

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def select(candidates, constraints):
    """Intersect nonempty evidence sets; contradicting evidence never wins."""
    allowed = set(candidates)
    for constraint in constraints:
        allowed &= set(constraint)
    return next(iter(allowed)) if constraints and len(allowed) == 1 else None


def run_choice(left_index, right_index, client_index, candidate_indices, steps):
    """Require two anchors, equal run lengths and every intervening body shape."""
    if (not left_index or not right_index or left_index[0] >= client_index or
            right_index[0] <= client_index or right_index[0]-left_index[0] != right_index[1]-left_index[1] or
            len(steps) != right_index[0]-left_index[0]+1 or not all(steps)):
        return None
    predicted = left_index[1]+client_index-left_index[0]
    return predicted if predicted in candidate_indices else None


def cstring(pe, address):
    if pe.section(address) != '.rdata':
        return None
    offset = pe.off(address)
    if offset is None:
        return None
    start, size, *_ = pe.extents['.rdata']
    end = pe.data.find(b'\0', offset, offset+min(4096, start+size-address))
    if end <= offset or not all(32 <= v < 127 or v in (9, 10, 13) for v in pe.data[offset:end]):
        return None
    return bytes(pe.data[offset:end+1])


def inspected_pairings(images):
    """Require complete constructor/table/deleting-wrapper observations."""
    evidence = []
    for side, (constructor, table, slots, destructor, base, free, caller, call_bytes) in enumerate((
            (0x67cbf0, 0x908b38, (0x5a59f0, 0x5ab2a0, 0x455400, 0x67cbc0),
             0x67cbc0, 0x908ad8, 0x402d10, 0x5c4754, '8b4c24188b54241451528bc8e88b840b00'),
            (0x621200, 0x7eb590, (0x6211c0, 0x6211d0, 0x6211e0, 0x620750),
             0x620750, 0x7eb520, 0x402390, 0x563416, '8b4d0c8b550851528bc8e8dbdd0b00'))):
        pe = images[side]
        expected = b'\x8b\xc1\xc7\x00'+table.to_bytes(4, 'little')+bytes.fromhex('c20800')
        if image_bytes(pe, constructor, len(expected)) != expected or constructor+4 not in pe.relocations:
            raise ValueError('Molotov constructor table publication changed')
        if (tuple(pe.dword(table+i*4) for i in range(4)) != slots or
                any(table+i*4 not in pe.relocations for i in range(4)) or
                pe.dword(table+16) != 0x34000000 or table+16 in pe.relocations):
            raise ValueError('Molotov full table or non-code bound changed')
        for address, code in zip(slots[:3], ('c20800', 'c20400', '32c0c20400')):
            if image_bytes(pe, address, len(bytes.fromhex(code))) != bytes.fromhex(code):
                raise ValueError('Molotov method slot body changed')
        expected = (bytes.fromhex('558becf6450801568bf1c706')+base.to_bytes(4, 'little')+
                    bytes.fromhex('740956e8')+(free-destructor-24).to_bytes(4, 'little', signed=True)+
                    bytes.fromhex('83c4048bc65e5dc20400'))
        if image_bytes(pe, destructor, len(expected)) != expected:
            raise ValueError('Molotov complete deleting wrapper changed')
        if image_bytes(pe, caller, len(bytes.fromhex(call_bytes))) != bytes.fromhex(call_bytes):
            raise ValueError('Molotov aligned constructor caller changed')
        evidence.append(dict(image=side, constructor=hex(constructor), table=hex(table),
                             slots=list(map(hex, slots)), non_code_end=hex(table+16),
                             destructor=hex(destructor), base_table=hex(base),
                             constructor_caller=hex(caller), caller_bytes=call_bytes))
    # The rejected target calls the FlashBang destructor before its delete arm.
    if image_bytes(images[1], 0x621120, 11) != bytes.fromhex('558bec568bf1e8e5f6ffff'):
        raise ValueError('rejected FlashBang deleting wrapper changed')
    return {'0x0067CBC0': dict(server=0x620750,
        reason='wrong recorded FlashBang destructor; paired Molotov table slot selects base-only deleting wrapper',
        folding=dict(dedicated='0x00620750', client_entries=['0x0067C170', '0x0067CBC0'],
                     evidence='dedicated table slot is shared; existing ledger pairs the frameless base deleting wrapper with the same function; proposed framed wrapper remains pending'),
        evidence=evidence)}


def literal_constraints(images, bodies):
    """Retain all differing named imports and printable literal operands."""
    refs = []
    for pe, body in zip(images, bodies):
        refs.append([pe.dword(slot) for start, size in body.ranges for slot in pe.relocations
                     if start <= slot <= start+size-4])
    if len(refs[0]) != len(refs[1]):
        return [], 'different relocated operand count'
    records = []
    for a, b in zip(*refs):
        identities = [pe.imports.get(x) for pe, x in zip(images, (a, b))]
        if all(identities):
            equal = [(v.partition('!')[0].lower(), v.partition('!')[2]) for v in identities][0] == [
                (v.partition('!')[0].lower(), v.partition('!')[2]) for v in identities][1]
            records.append(dict(kind='named import', client=hex(a), dedicated=hex(b),
                                equal=equal, values=identities))
        else:
            values = [cstring(pe, x) for pe, x in zip(images, (a, b))]
            if all(v is not None for v in values):
                equal = values[0] == values[1]
                records.append(dict(kind='terminated printable literal', client=hex(a), dedicated=hex(b),
                                    equal=equal, values=[v.decode('ascii') for v in values]))
    return records, ''


def generate(root, game):
    directory = root / 'docs/tracks/client'
    audit = read(directory / 'order-pair-audit.csv')
    ledger = read(directory / 'ledger.csv')
    images, flows = context(root, game)
    ranges = [flow.exported_ranges for flow in flows]
    instructions = [{pc: item[0] for pc, item in flow.decoded.items()} for flow in flows]
    entries = [sorted(rs) for rs in ranges]
    indices = [{entry: i for i, entry in enumerate(es)} for es in entries]
    security = compiler_variants.protection(images[1])
    correspondence = Correspondence(ledger)
    correspondence.load_sources(root, read(directory / 'bodies.csv'))
    inspected = inspected_pairings(images)
    console_keys = [collections.defaultdict(set), collections.defaultdict(set)]
    console_path = root / 'out/name-map/console-pairs.csv'
    if console_path.exists():
        for item in read(console_path):
            side = {'BF2.exe': 0, 'Bf2_w32ded.exe': 1}.get(item['image'])
            if side is not None:
                console_keys[side][int(item['address'], 16)].add((
                    item['elf_address'], item['console_name'], item['member']))
    passing = {r['address'] for r in read(directory / 'twin-routes.csv') if r['route']}
    callers = collections.defaultdict(list)
    for site in read(directory / 'callee-correspondence.csv'):
        if site['address'] in passing and site['address'] != site['client_target'] and site['evidence'] != 'unproven':
            callers[int(site['client_target'], 16)].append(site)
    signatures = [{}, {}]
    def signature(side, entry):
        cache = signatures[side]
        if entry not in cache:
            try:
                cache[entry] = server_twins.signature(images[side], entry, ranges[side][entry], instructions[side])
            except (ValueError, KeyError):
                cache[entry] = None
        return cache[entry]
    def shape(a, b):
        left = signature(0, a)
        return left is not None and left == signature(1, b)
    def body(side, entry):
        return flows[side].body(entry, 32768)
    anchors = {}
    anchor_evidence = {}
    for row in audit:
        if row['frame_normalized_state'] == 'confirmed (unique body shape)':
            a, b = int(row['address'], 16), int(row['server'], 16)
            if a in indices[0] and b in indices[1]:
                anchors[indices[0][a]] = indices[1][b]
                anchor_evidence[indices[0][a]] = 'unique compared order-candidate body'
    for row in ledger:
        if not row['server']:
            continue
        a, b = int(row['address'], 16), int(row['server'], 16)
        if (a not in indices[0] or b not in indices[1] or correspondence.forward[a] != {b} or
                correspondence.reverse[b] != {a} or not shape(a, b)):
            continue
        ai, bi = indices[0][a], indices[1][b]
        if (any(shape(a, entries[1][j]) for j in (bi-1, bi+1) if 0 <= j < len(entries[1])) or
                any(shape(entries[0][j], b) for j in (ai-1, ai+1) if 0 <= j < len(entries[0]))):
            continue
        anchors[ai] = bi
        anchor_evidence[ai] = 'unique one-to-one body shape in both local neighbourhoods'
    anchor_indices = sorted(anchors)
    paired = {int(r['address'], 16): int(r['server'], 16) for r in ledger if r['server']}
    observations_path = root / 'tools/tracks/fixtures/twin-difference-observations.csv'
    observations = {r['address']: r for r in read(observations_path)}
    records = []
    for row in audit:
        a, b = int(row['address'], 16), int(row['server'], 16)
        candidates = {int(s, 16) for s in row['frame_normalized_matches'].split(';') if s}
        constraints, witnesses, mismatches = [], [], []
        sites = callers.get(a, [])
        if sites:
            choices = {int(site['dedicated_target'], 16) for site in sites}
            # Multiple independently completed callers must agree on the one
            # dedicated target. A disagreement is an obligation, never a vote.
            constraints.extend([{choice} for choice in choices])
            witnesses.append(dict(kind='completed callers', sites=sites))
        independent = {peer for peer in candidates if correspondence.sources[0].get(a) is not None and
                       correspondence.sources[0].get(a) == correspondence.sources[1].get(peer) and
                       (a, peer) not in correspondence.joint_citations}
        if independent:
            constraints.append(independent)
            witnesses.append(dict(kind='independent source identity', candidates=list(map(hex, sorted(independent)))))
        if row['state'] == 'ambiguous':
            data_allowed = set(candidates)
            for peer in sorted(candidates):
                try:
                    facts, error = literal_constraints(images, [body(0, a), body(1, peer)])
                    if error:
                        mismatches.append(dict(candidate=hex(peer), reason=error))
                    if facts:
                        witnesses.append(dict(kind='relocated literal operands', candidate=hex(peer), facts=facts))
                    if any(not fact['equal'] for fact in facts):
                        data_allowed.discard(peer)
                except ValueError as error:
                    mismatches.append(dict(candidate=hex(peer), reason=str(error)))
            if data_allowed != candidates:
                constraints.append(data_allowed)
        selected = select(candidates, constraints)
        position = None
        if selected is None and row['state'] == 'ambiguous' and a in indices[0]:
            index = indices[0][a]
            location = bisect_left(anchor_indices, index)
            if 0 < location < len(anchor_indices):
                lo, hi = anchor_indices[location-1:location+1]
                if hi-lo <= 64 and anchors[hi]-anchors[lo] == hi-lo:
                    steps = []
                    run = []
                    for i in range(lo, hi+1):
                        x, y = entries[0][i], entries[1][anchors[lo]+i-lo]
                        equal = shape(x, y)
                        # A recorded checked frame variant can anchor a run,
                        # but it cannot hide a mismatching interior body.
                        if i in (lo, hi) and anchors[i] == indices[1][y]:
                            equal = True
                        steps.append(equal)
                        run.append(dict(client=hex(x), dedicated=hex(y), body_shape_equal=equal))
                    predicted = run_choice((lo, anchors[lo]), (hi, anchors[hi]), index,
                        {indices[1][peer] for peer in candidates if peer in indices[1]}, steps)
                    if predicted is not None:
                        peer = entries[1][predicted]
                        position = dict(kind='position in fully compared bounded run', run=run,
                                        left_anchor=dict(run[0], basis=anchor_evidence[lo]),
                                        right_anchor=dict(run[-1], basis=anchor_evidence[hi]))
                        selected = select(candidates, constraints+[{peer}])
        classes, edits, stopped, searched = [], [], [], []
        if row['state'] == 'not established: no equal body':
            if row['frame_normalized_state'] == 'confirmed (unique body shape)':
                classes.append('checked cookie/frame normalization (operand identity pending)')
            try:
                bodies = [body(side, entry) for side, entry in enumerate((a, b))]
                normalized = [compiler_variants.normalized(pe, item, security if side else None,
                    flow.return_cleanup)[0] for side, (pe, item, flow) in enumerate(zip(images, bodies, flows))]
                def identity(side, token):
                    if isinstance(token, tuple) and len(token) == 3 and token[1] == 'direct':
                        target = paired.get(token[2]) if side == 0 else token[2]
                        return token[:2]+(('ledger-pair:'+hex(target)) if target else ('client:'+hex(token[2])),)
                    return token
                kinds, edits = changed_classes(*[[identity(side, token) for token in tokens]
                                                for side, tokens in enumerate(normalized)])
                classes.extend(kinds)
            except ValueError as error:
                classes.append('normalization not established')
                stopped.append(str(error))
            if row['address'] in observations:
                witnesses.append(dict(kind='inspected difference classification', observation=observations[row['address']]))
            if b in indices[1]:
                index = indices[1][b]
                searched = [entry for entry in entries[1][max(0, index-32):index+33] if entry != b and shape(a, entry)]
                if searched:
                    witnesses.append(dict(kind='neighbourhood shape search', radius=32,
                                          candidates=list(map(hex, searched)), identity='pending'))
        if row['state'] == 'not established: incomplete comparison':
            stopped = [dict(server=c['server'], reason=c['refusal'], route=c['route'])
                       for c in json.loads(row['comparisons']) if c['refusal']]
        if row['address'] in inspected:
            observation = inspected[row['address']]
            selected = observation['server']
            decision = 'wrong pairing: table and constructor evidence selects proposed counterpart'
            witnesses.append(dict(kind='inspected complete tables and deleting wrappers', **observation))
            classes.append('another function: recorded FlashBang destructor has additional cleanup')
        elif console_keys[0].get(a) and console_keys[0][a] & console_keys[1].get(b, set()) and searched:
            selected = b
            decision = 'recorded console identity retained; alternative shape belongs to another function'
            witnesses.append(dict(kind='independent console identity',
                recorded=sorted(console_keys[0][a] & console_keys[1][b]),
                alternatives={hex(peer): sorted(console_keys[1].get(peer, ())) for peer in searched}))
            classes.append('receiver materialization and scheduling variant (body proof pending)')
        elif row['state'].startswith('wrong:'):
            decision, selected = 'corrected pairing', b
            witnesses.append(dict(kind='complete dispatch and aligned caller', evidence=row['choice_evidence']))
        elif row['state'] == 'confirmed (unique body shape)':
            decision, selected = 'unique local body shape; operand proof remains separate', b
        elif selected is not None:
            decision = 'resolved by '+('bounded function run' if position else 'caller/source/data constraints')
        elif row['state'] == 'ambiguous':
            decision = 'ambiguous: identity constraints conflict' if constraints and not set.intersection(
                candidates, *(set(c) for c in constraints)) else 'ambiguous: insufficient independent evidence'
        elif searched:
            decision = 'alternative bodies found; counterpart identity pending'
        elif stopped:
            decision = 'comparison incomplete: explicit stopping conditions retained'
        else:
            decision = 'body differs in searched neighbourhood; another function or compiler variant remains open'
        if position:
            witnesses.append(position)
        records.append(dict(address=row['address'], server=row['server'], original_state=row['state'],
            decision=decision, selected_server=f'0x{selected:08X}' if selected is not None else '',
            candidates=';'.join(f'0x{x:08X}' for x in sorted(candidates)),
            neighbourhood_matches=';'.join(f'0x{x:08X}' for x in searched),
            classes=';'.join(sorted(set(classes))), stopped=json.dumps(stopped, separators=(',', ':')),
            evidence=json.dumps(witnesses, sort_keys=True, separators=(',', ':')),
            operand_comparison_gaps=json.dumps(mismatches, separators=(',', ':')),
            edits=json.dumps(edits, separators=(',', ':')), judgment='pending'))
    summary = dict(candidates=len(records), counts=dict(sorted(collections.Counter(r['decision'] for r in records).items())),
                   ambiguous_counts=dict(sorted(collections.Counter(r['decision'] for r in records
                       if r['original_state'] == 'ambiguous').items())),
                   difference_counts=dict(sorted(collections.Counter(kind for r in records for kind in
                       r['classes'].split(';') if kind).items())),
                   search_radius=32, admissions_changed=False,
                   image_sha256=[hashlib.sha256(pe.data).hexdigest() for pe in images])
    alternatives = [r for r in records if (r['selected_server'] and r['selected_server'] != r['server']) or
                    r['neighbourhood_matches'] or r['decision'] == 'corrected pairing']
    return {'order-pair-resolution.csv': csv_text(records, tuple(records[0])),
            'order-pair-alternatives.csv': csv_text(alternatives, tuple(records[0])),
            'order-pair-resolution.json': json.dumps(summary, indent=2)+'\n'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    valid = True
    for name, content in generate(ROOT, input_path(None, 'BF2_RETAIL_GAME_DIR')).items():
        path = ROOT / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != content:
                print('stale: '+name)
                valid = False
        else:
            path.write_text(content)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
