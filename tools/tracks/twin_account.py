#!/usr/bin/env python3
"""[CHOSEN, not recovered] Account for frozen client twins and current diff candidates.

This is a diagnostic, never a tie rule. Imported sizes and Ghidra AddressSets are
reported separately. Instruction alignment is only a reading aid: no differing
operand, relocation, call target or missing continuation is accepted by it.
Original images are read-only; full objdump listings stay under --scratch.

Regenerate name_map.py first: its class-evidence.json supplies accepted dedicated
identities, which are joined by ELF address to the server ledger. An absent join
does not prove that the function is absent from source. Source address occurrences
are reported separately, including wrong-image and callee citations.

The scope fixture freezes original kind/address/size/peer keys, not verdicts.
`kind` keeps that original grouping; `ledger_kind` shows subsequent moves. A blank
focused_refusal means the existing masked-byte test passes after resetting the
decoder at each exported range start. It establishes neither the full original
body beyond those ranges nor source or referenced-object equivalence. Gap listings
are diagnostics within the imported client span / exported dedicated bounding
span; neither span supplies an additional function boundary.
Diff rows use the current untied ledger scope. Reviewed candidate columns are
reading hints only and never enter body generation, name-map seeds or acceptance.
"""
import argparse
from bisect import bisect_right
import collections
import csv
import difflib
import io
import json
from pathlib import Path
import re
import subprocess

import client_classify as effects
import client_pairings
import console_bindings as console
from input_paths import input_path
import server_twins

ROOT = Path(__file__).resolve().parents[2]
FIELDS = ('address', 'kind', 'size', 'server', 'refusal', 'focused_refusal',
          'extent_class', 'extent_edges', 'class',
          'client_ranges', 'dedicated_ranges', 'client_range_bytes',
          'dedicated_range_bytes', 'client_extent_gaps', 'dedicated_extent_gaps',
          'client_exported_owners', 'dedicated_exported_owners',
          'dedicated_elf', 'dedicated_status', 'dedicated_symbol', 'dedicated_file',
          'identity_evidence', 'source_address_candidates', 'instruction_differences',
          'client_gap_instructions', 'dedicated_gap_instructions', 'review',
          'body', 'evidence', 'file', 'symbol', 'ledger_kind', 'remaining')
CANDIDATE_FIELDS = ('candidate_file', 'candidate_symbol', 'candidate_rule',
                    'candidate_witness', 'candidate_status')
FIELDS += CANDIDATE_FIELDS
LINE = re.compile(r'^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)\s*(\S.*)$')


def read(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def csv_text(rows, fields):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def instructions(path, spans):
    """Read only selected spans; do not reinterpret linear spans as functions."""
    starts = sorted(spans)
    # Prefix maxima handle overlapping imported extents without losing a span.
    ends, last = [], 0
    for start in starts:
        last = max(last, spans[start])
        ends.append(last)
    out = {}
    with path.open() as stream:
        for line in stream:
            match = LINE.match(line)
            if not match:
                continue
            address = int(match[1], 16)
            index = bisect_right(starts, address) - 1
            if index >= 0 and address < ends[index]:
                out[address] = (bytes.fromhex(match[2]), ' '.join(match[3].split()))
    return out


def shape(text):
    """Only align similar instructions; equality here establishes no evidence."""
    text = re.sub(r'\s*<[^>]*>', '', text)
    return re.sub(r'0x[0-9a-f]+|\b[0-9]+\b', '#', text)


def complete_range(decoded, start, size):
    address = start
    while address < start + size:
        ins = decoded.get(address)
        if not ins or address + len(ins[0]) > start + size:
            return False
        address += len(ins[0])
    return True


def focused_decode(path, start, size):
    """Reset the decoder at an exported start; adjacent text may contain data."""
    result = subprocess.run(['objdump', '-d', '-M', 'intel',
                             f'--start-address={start}', f'--stop-address={start + size}',
                             str(path)], capture_output=True, text=True, check=True)
    return {int(m[1], 16): (bytes.fromhex(m[2]), ' '.join(m[3].split()))
            for line in result.stdout.splitlines() if (m := LINE.match(line))}


def differences(left, right):
    result = []
    matcher = difflib.SequenceMatcher(None, [shape(t) for _, _, t in left],
                                     [shape(t) for _, _, t in right], autojunk=False)
    def listing(items):
        return '; '.join(f'{a:#010x} {raw.hex()} {text}' for a, raw, text in items) or '(none)'
    for tag, a, b, c, d in matcher.get_opcodes():
        if tag == 'equal':
            for x, y in zip(left[a:b], right[c:d]):
                if (x[1], x[2]) != (y[1], y[2]):
                    result.append(listing([x]) + ' <> ' + listing([y]))
        else:
            result.append(listing(left[a:b]) + ' <> ' + listing(right[c:d]))
    return ' | '.join(result)


def extent_gaps(entry, size, ranges):
    """Subranges of the imported span absent from the exact exported body."""
    end, cursor, gaps = entry + size, entry, []
    for start, count in sorted(ranges):
        if start >= end:
            break
        if start > cursor:
            gaps.append((cursor, min(start, end) - cursor))
        cursor = max(cursor, start + count)
    if cursor < end:
        gaps.append((cursor, end - cursor))
    return gaps


def range_text(ranges):
    return ';'.join(f'{a:#010x}+{n}' for a, n in ranges)


def extent_facts(pe, entry, size, ranges, decoded):
    """Describe omitted bytes/edges without inferring a complete function."""
    if not ranges:
        return 'no-client-ranges', ''
    if any(start < entry for start, _ in ranges):
        return 'export-before-entry', ''
    if any(start + count > entry + size for start, count in ranges):
        return 'export-beyond-imported-span', ''
    gaps = extent_gaps(entry, size, ranges)
    if not gaps:
        return 'exact-client-range-size', ''
    raw_gaps = []
    for start, count in gaps:
        offset = pe.off(start)
        if offset is None or pe.off(start + count - 1) != offset + count - 1:
            return 'unmapped-imported-bytes', ''
        raw_gaps.append(pe.data[offset:offset + count])
    if all(len(raw) == count and all(byte in (0x90, 0xcc) for byte in raw)
           for raw, (_, count) in zip(raw_gaps, gaps)):
        return 'omitted-bytes-only-CC-or-90', ''
    edges = []
    for address, (raw, _) in sorted(decoded.items()):
        if not any(start <= address < start + count for start, count in ranges):
            continue
        operand = server_twins.relative_operand(raw)
        if operand and raw[0] != 0xe8:
            offset, _ = operand
            target = (address + len(raw) + int.from_bytes(raw[offset:], 'little', signed=True)) & 0xffffffff
            if any(start <= target < start + count for start, count in gaps):
                edges.append(f'{address:#010x}->{target:#010x}')
    if edges:
        return 'direct-branch-into-omitted-bytes', ';'.join(edges)
    calls = [f'{address:#010x}->{address + len(raw):#010x}'
             for address, (raw, text) in sorted(decoded.items())
             if text.startswith('call ') and any(address + len(raw) == start for start, _ in gaps)
             and any(start <= address < start + count for start, count in ranges)]
    if calls:
        return 'call-followed-by-unexported-bytes', ';'.join(calls)
    return 'other-imported-bytes-not-exported', ''


def source_candidates(root, addresses):
    """Report occurrences, including wrong-image/callee hits; never claim them."""
    result = collections.defaultdict(list)
    for path in sorted((root / 'Code').rglob('*')):
        if (path.suffix not in ('.cpp', '.h', '.inl') or
                {'Tests', 'Build', 'Archive'} & set(path.parts)):
            continue
        for line, text in enumerate(path.read_text(errors='replace').splitlines(), 1):
            for raw in re.findall(r'\b(?:0x)?([0-9a-fA-F]{6,8})\b', text):
                address = int(raw, 16)
                if address in addresses:
                    result[address].append(f'{path.relative_to(root)}:{line}')
    return result


def generate(root, scope, game, scratch, known_path):
    scope = [client_pairings.corrected(row) for row in scope]
    ledger = {r['address']: r for r in read(root / 'docs/tracks/client/ledger.csv')}
    bodies = {r['address']: r for r in read(root / 'docs/tracks/client/bodies.csv')}
    elf = {int(r['address'], 16): r for r in read(root / 'docs/tracks/bf2/ledger.csv')}
    known = {(r['image'], r['address']): r for r in json.loads(known_path.read_text())['known']}
    if len({r['address'] for r in scope}) != len(scope):
        raise ValueError('duplicate frozen scope address')
    candidates = source_candidates(root, {int(r[k], 16) for r in scope for k in ('address', 'server')})
    reviews = {r['address']: r for r in read(root / 'tools/tracks/fixtures/twin-reviews.csv')}
    candidate_path = root / 'docs/tracks/client/tree-proposals.csv'
    tree_candidates = collections.defaultdict(list)
    if candidate_path.exists():
        for candidate in read(candidate_path):
            if candidate['verdict'] == 'right':
                tree_candidates[candidate['address']].append(candidate)
    selected = []
    for key in scope:
        row = ledger[key['address']]
        if any(row[k] != key[k] for k in ('size', 'server')):
            raise ValueError('frozen scope identity changed: ' + key['address'])
        selected.append(row)
    images, ranges, decoded, focused = [], [], [], []
    for side, name in enumerate((console.CLIENT, console.DED)):
        path = game / name
        export = root / 'out/name-map/exports' / console.SUBDIRS[name]
        effects.verify_image(path, export, name)
        pe = server_twins.Image(path)
        pe.relocations.sort()
        rs = {a: sorted(r) for a, r in effects.body_ranges(export / 'effects-ranges.tsv').items()}
        rs = (server_twins.supplement_client_ranges if side == 0 else
              server_twins.supplement_dedicated_ranges)(pe, rs)
        listing = scratch / (('client' if side == 0 else 'dedicated') + '-original.disassembly')
        if not listing.exists():
            with listing.open('w') as stream:
                subprocess.run(['objdump', '-d', '-M', 'intel', str(path)], stdout=stream, check=True)
        spans = {}
        for row in selected:
            entry = int(row['address' if side == 0 else 'server'], 16)
            # Include the imported client span for diagnostics on both sides.
            # The dedicated span is explicitly NOT a claimed dedicated size.
            spans[entry] = max(spans.get(entry, 0), entry + int(row['size']))
            for start, count in rs.get(entry, []):
                spans[start] = max(spans.get(start, 0), start + count)
        images.append(pe)
        ranges.append(rs)
        ds = instructions(listing, spans)
        fixed = dict(ds)
        for row in selected:
            entry = int(row['address' if side == 0 else 'server'], 16)
            for start, size in rs.get(entry, []):
                if not complete_range(fixed, start, size):
                    fixed.update(focused_decode(path, start, size))
        for address, (raw, _) in fixed.items():
            offset = pe.off(address)
            if offset is None or pe.data[offset:offset + len(raw)] != raw:
                raise ValueError(f'stale disassembly bytes at {address:#010x}')
        decoded.append(ds)
        focused.append(fixed)
    raw_instructions = [{a: v[0] for a, v in ds.items()} for ds in decoded]
    focused_raw = [{a: v[0] for a, v in ds.items()} for ds in focused]
    ordered = [sorted(ds) for ds in focused]
    result = []
    for key, row in zip(scope, selected):
        a, b = int(row['address'], 16), int(row['server'], 16)
        left, right = ranges[0].get(a, []), ranges[1].get(b, [])
        reason = server_twins.compare(row, *images, *ranges, *raw_instructions)
        focused_reason = server_twins.compare(row, *images, *ranges, *focused_raw)
        pair = known.get((console.DED, b))
        er = elf.get(pair['elf']) if pair else None
        source = 'dedicated-tied' if er and er['status'] == 'done' else (
            'dedicated-' + er['status'] if er else 'no-accepted-dedicated-ELF-chain')
        def body(rs, side):
            addresses, ds = ordered[side], focused[side]
            return [(address, *ds[address]) for start, count in rs
                    for address in addresses[bisect_right(addresses, start - 1):
                                             bisect_right(addresses, start + count - 1)]]
        left_body, right_body = body(left, 0), body(right, 1)
        extent_class, extent_edges = extent_facts(
            images[0], a, int(row['size']), left, {a: (raw, text) for a, raw, text in left_body})
        group = (reason or 'byte-check-passes') + ';' + extent_class + ';' + source
        delta = differences(left_body, right_body)
        gaps = [extent_gaps(a, int(row['size']), left),
                extent_gaps(b, max((x+n-b for x,n in right), default=0), right)]
        owners = []
        for entry, rs in zip((a, b), ranges):
            # A shared tail or a bad flow model may be contained in a different
            # AddressSet. This records Ghidra ownership, not a non-entry verdict.
            owners.append(';'.join(f'{owner:#010x}' for owner, spans in sorted(rs.items())
                                   if owner != entry and any(start <= entry < start + count
                                                             for start, count in spans))
                          if entry not in rs else '')
        gap_text = ['; '.join(f'{address:#010x} {raw.hex()} {text}'
                              for address, raw, text in body(rs, side))
                    for side, rs in enumerate(gaps)]
        current = bodies[row['address']]
        remaining = (reason + '; ' if reason else '') + (
            'inspect complete source/body and all referenced operands' if er else
            'no accepted dedicated-to-ELF identity in current name-map; no server ledger chain')
        result.append(dict(zip(FIELDS, (
            row['address'], key['kind'], row['size'], row['server'], reason, focused_reason,
            extent_class, extent_edges, group,
            range_text(left), range_text(right), sum(n for _, n in left), sum(n for _, n in right),
            range_text(gaps[0]),
            # Dedicated gaps refer only to its exported bounding span.
            range_text(gaps[1]),
            *owners,
            f"0x{pair['elf']:08X}" if pair else '', er['status'] if er else '',
            er['symbol'] if er else '', er['file'] if er else '',
            (pair['evidence'] + ';' + pair['via']) if pair else '',
            ';'.join(f'{entry:#010x}=' + '|'.join(candidates[entry])
                     for entry in (a, b) if entry in candidates), delta,
            *gap_text, reviews.get(row['address'], {}).get('detail', ''),
            current['body'], current['evidence'], current['file'], current['symbol'], row['kind'],
            remaining if not current['body'] else ''))))
        matched = tree_candidates[row['address']]
        result[-1].update(dict(zip(CANDIDATE_FIELDS, (
            ';'.join(sorted({r['source_file'] for r in matched})),
            ';'.join(sorted({r['symbol'] for r in matched})),
            ';'.join(sorted({r['rule'] for r in matched})),
            ' | '.join(sorted({r['witness'] for r in matched})),
            ('candidate only; differing bodies require a separate hand pass' if key['kind'] in ('diff', 'minor')
             else 'candidate only; not tied; bulk hold-out gate remains closed') if matched else ''))))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--scope', type=Path, default=ROOT / 'tools/tracks/fixtures/twin-scope.csv')
    parser.add_argument('--scratch', type=Path, default=ROOT / 'out/build/retail-containers')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    scope = read(args.scope)
    # The same/minor account keeps its frozen scope. Diff candidates are a
    # current hand-pass work list; their code is never accepted by a twin rule.
    ledger = read(args.root / 'docs/tracks/client/ledger.csv')
    bodies = {r['address']: r['body'] for r in read(args.root / 'docs/tracks/client/bodies.csv')}
    included = {r['address'] for r in scope}
    scope += [{k: row[k] for k in ('address', 'kind', 'size', 'server')}
              for row in ledger if row['kind'] == 'diff' and row['server'] and
              not bodies[row['address']] and row['address'] not in included]
    rows = generate(args.root, scope, input_path(None, 'BF2_RETAIL_GAME_DIR'),
                    args.scratch, args.root / 'out/name-map/class-evidence.json')
    failed = False
    for kind in ('same', 'minor', 'diff'):
        # A frozen same/minor row can subsequently move to diff. Keep its old
        # account and also include it in the complete current diff work list.
        selected = ([dict(r, kind='diff') for r in rows
                     if r['ledger_kind'] == 'diff' and not r['body']]
                    if kind == 'diff' else [r for r in rows if r['kind'] == kind])
        path = args.root / 'docs/tracks/client' / (kind + '-twin-account.csv')
        text = csv_text(selected, FIELDS)
        if args.check:
            if not path.exists() or path.read_text() != text:
                print('stale: ' + str(path))
                failed = True
        else:
            path.write_text(text)
        groups = collections.defaultdict(list)
        for row in selected:
            groups[row['class']].append(row)
        print(kind, len(selected), 'current untied rows' if kind == 'diff' else 'frozen originally untied rows')
        for group, members in sorted(groups.items()):
            print(len(members), sum(not r['body'] for r in members), group,
                  ','.join(r['address'] for r in members[:3]))
    return int(failed)


if __name__ == '__main__':
    raise SystemExit(main())
