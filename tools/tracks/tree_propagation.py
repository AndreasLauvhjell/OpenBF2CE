#!/usr/bin/env python3
"""[CHOSEN, not recovered] Propose source ties with an independently built tree witness.

Never changes a ledger. Native direct-call occurrences (not distinct callees) must
agree with the original PE and ELF sequences. Native vtables supply the current
tree's virtual order. Compiler/STL differences abstain rather than deleting calls
until counts match. Candidate rows are not accepted identities or body recovery.
"""
import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path
import random
import re
import struct
import subprocess

import client_classify as effects
import console_bindings as console
from input_paths import input_path
import name_map

SEED = 15014


def read(path, delimiter=','):
    with Path(path).open(newline='') as stream:
        return list(csv.DictReader(stream, delimiter=delimiter))


def write(path, rows, fields):
    with Path(path).open('w', newline='') as stream:
        writer = csv.DictWriter(stream, fields, lineterminator='\n')
        writer.writeheader()
        writer.writerows(rows)


def canonical_name(name):
    """Normalize the libc++ inline namespace and spelled string aliases only.

    Parameter widths, constness, pointer/reference types, scopes and overloads
    remain significant. This identifies a source spelling, never library behavior.
    """
    name = re.sub(r'\[abi:[^\]]+\]', '', name).replace('std::__1::', 'std::')
    for char, alias in [('char', 'string'), ('wchar_t', 'wstring')]:
        expanded = f'std::basic_string<{char}, std::char_traits<{char}>, std::allocator<{char}> >'
        name = name.replace(expanded, 'std::' + alias)
        name = name.replace(expanded.replace('> >', '>>'), 'std::' + alias)
    return name


class Native:
    """Read x86-64 Mach-O symbols and file-backed pointer words without loading code."""
    def __init__(self, path):
        self.path = Path(path)
        self.data = self.path.read_bytes()
        if self.data[:4] != b'\xcf\xfa\xed\xfe' or struct.unpack_from('<I', self.data, 4)[0] != 0x1000007:
            raise ValueError('expected thin x86-64 Mach-O')
        self.segments, self.symbols, self.code = [], {}, collections.defaultdict(set)
        offset, sections = 32, []
        for _ in range(struct.unpack_from('<I', self.data, 16)[0]):
            command, size = struct.unpack_from('<II', self.data, offset)
            if command == 0x19:
                _, _, _, address, length, fileoff, filesize, _, _, count, _ = struct.unpack_from('<II16sQQQQIIII', self.data, offset)
                self.segments.append((address, filesize, fileoff))
                for i in range(count):
                    section = offset + 72 + 80 * i
                    name = self.data[section:section + 16].split(b'\0')[0]
                    sections.append(name)
            elif command == 2:
                symoff, count, stroff, strsize = struct.unpack_from('<IIII', self.data, offset + 8)
                symtab = symoff, count, stroff
            offset += size
        symoff, count, stroff = symtab
        for i in range(count):
            index, kind, section, _, address = struct.unpack_from('<IBBHQ', self.data, symoff + i * 16)
            if kind & 0xe0 or kind & 0x0e != 0x0e or not section:
                continue
            start = stroff + index
            name = self.data[start:self.data.index(b'\0', start)].decode()
            name = name[1:] if name.startswith('_') else name
            self.symbols[name] = address
            if sections[section - 1] == b'__text':
                self.code[address].add(name)

    def word(self, address):
        for start, size, offset in self.segments:
            if start <= address and address + 8 <= start + size:
                return struct.unpack_from('<Q', self.data, offset + address - start)[0]
        return None


HEADER = re.compile(r'^([0-9a-fA-F]+) <([^>]+)>:$')
INSTRUCTION = re.compile(r'^\s*([0-9a-fA-F]+):\s+(\S+)\s*(.*)$')
DIRECT = re.compile(r'^(0x[0-9a-fA-F]+)(?:\s|$)')


def sequences(lines):
    """Retain every direct CALL occurrence, in instruction order; exclude tail jumps."""
    result, current = {}, None
    for line in lines:
        header = HEADER.match(line.strip())
        if header:
            current = int(header[1], 16)
            result[current] = []
        match = INSTRUCTION.match(line)
        if current is not None and match and match[2].lower() in ('call', 'callq'):
            direct = DIRECT.match(match[3])
            if direct:
                result[current].append((int(match[1], 16), int(direct[1], 16)))
    return result


def listing(path, scratch):
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    prefix = 'native-' if path.read_bytes()[:4] == b'\xcf\xfa\xed\xfe' else 'retail-'
    target = scratch / (prefix + path.name + '-calls.disassembly')
    stamp = target.with_suffix('.sha256')
    if not target.exists() or not stamp.exists() or stamp.read_text() != digest:
        with target.open('w') as stream:
            subprocess.run(['objdump', '-d', '--no-show-raw-insn', '--x86-asm-syntax=intel', str(path)],
                           stdout=stream, check=True)
        stamp.write_text(digest)
    with target.open() as stream:
        return sequences(stream)


def direct_call_target(pe, address):
    offset = pe.off(address)
    if offset is None or pe.data[offset:offset + 1] != b'\xe8' or offset + 5 > len(pe.data):
        raise ValueError(f'exported direct call is not an original near CALL at {address:#x}')
    return (address + 5 + int.from_bytes(pe.data[offset + 1:offset + 5], 'little', signed=True)) & 0xffffffff


def export_sequences(path, pe):
    calls = collections.defaultdict(list)
    for row in read(path / 'console-instructions.tsv', '\t'):
        if row['function'] and row['mnemonic'] == 'CALL' and DIRECT.fullmatch(row['operands']):
            address, target = int(row['address'], 16), int(row['operands'], 16)
            if direct_call_target(pe, address) != target:
                raise ValueError(f'stale direct-call export at {address:#x}')
            calls[int(row['function'], 16)].append((address, target))
    return {a: sorted(values) for a, values in calls.items()}


def align(pe, native, elf, known, native_for_elf):
    if len(pe) != len(native) or len(pe) != len(elf):
        return 'call sequences disagree'
    for (_, p), (_, n), (_, e) in zip(pe, native, elf):
        if p in known and known[p] != e:
            return 'already-tied PE/ELF callee disagrees'
        if e in native_for_elf and n not in native_for_elf[e]:
            return 'tree/ELF callee disagrees'
    return ''


def sample(rows, count=40):
    ordered = sorted(rows, key=lambda r: (r['address'], r['native'], r['witness']))
    return random.Random(SEED).sample(ordered, min(count, len(ordered)))


def attach_reviews(rows, reviews):
    for row in rows:
        matches = [r for r in reviews if r['address'] == row['address'] and
                   (not r['match'] or r['match'] in row['symbol'])]
        if len(matches) > 1:
            raise ValueError('ambiguous hand review: ' + row['address'])
        review = matches[0] if matches else {}
        row.update(source_file=review.get('source_file', ''), verdict=review.get('verdict', ''),
                   review_evidence=review.get('evidence', ''))
    return rows


def publish_table(path, image, rows, fields):
    existing = read(path) if path.exists() else []
    merged = [r for r in existing if r['image'] != image] + rows
    merged.sort(key=lambda r: (r['image'], r.get('rule', ''), int(r.get('sample_rank', 0)),
                               r['address'], r.get('symbol', '')))
    write(path, [{k: r.get(k, '') for k in fields} for r in merged], fields)


def native_order(slots, code, labels):
    """Match the original PE's destructor collapse and contiguous-overload order."""
    collapsed = []
    for address in slots:
        symbols = code[address]
        if any(n.startswith(('_ZTh', '_ZTv')) for n in symbols):
            return []
        destructor = any(re.search(r'D[012]Ev$', n) for n in symbols)
        if destructor and collapsed and collapsed[-1][1]:
            continue
        collapsed.append((address, destructor))
    groups = []
    for slot in collapsed:
        methods = {name_map.method_name(labels[s]) for s in code[slot[0]]}
        key = next(iter(methods)) if len(methods) == 1 and not slot[1] else None
        if key and groups and groups[-1][0] == key:
            groups[-1][1].append(slot)
        else:
            groups.append((key, [slot]))
    return [slot for _, group in groups for slot in reversed(group)]


def generate(root, native_path, scratch, image):
    evidence = json.loads((root / 'out/name-map/class-evidence.json').read_text())
    native = Native(native_path)
    elf_path = input_path(None, 'BF2_LINUX_SERVER_DIR', 'bin/ia-32/bf2')
    elf = name_map.Elf(elf_path)
    names = collections.defaultdict(set)
    table_names = {}
    for name, address, size, info, section in elf.symbols:
        if section and info & 15 == 2:
            names[address].add(name)
        if section and name.startswith('_ZTV'):
            table_names[address] = name
    all_names = sorted(set(native.symbols) | {n for ns in names.values() for n in ns})
    # Demangling unrelated deeply nested STL implementation symbols can be very
    # expensive. Exact mangled identities need no normalization; only the game
    # namespace needs the STL spelling bridge and overload normalization here.
    labels = {n: n for n in all_names}
    game_names = [n for n in all_names if n.startswith('_Z') and not n.startswith(('_ZNSt', '_ZNKSt', '_ZZNSt'))]
    labels.update(zip(game_names, map(canonical_name, name_map.demangle(game_names))))
    native_by_label = collections.defaultdict(set)
    for name, address in native.symbols.items():
        if address in native.code:
            native_by_label[labels[name]].add(address)
    native_for_elf = {a: {n for name in ns for n in native_by_label[labels[name]]}
                      for a, ns in names.items()}
    native_for_elf = {a: ns for a, ns in native_for_elf.items() if ns}
    elf_calls = listing(elf_path, scratch)
    tree_calls = listing(native_path, scratch)
    exports = root / 'out/name-map/exports'
    game = input_path(None, 'BF2_RETAIL_GAME_DIR')
    for im in (console.CLIENT, console.DED):
        effects.verify_image(game / im, exports / console.SUBDIRS[im], im)
    calls = {im: export_sequences(exports / console.SUBDIRS[im], effects.Image(game / im))
             for im in (console.CLIENT, console.DED)}
    known = {im: {r['address']: r['elf'] for r in evidence['known'] if r['image'] == im}
             for im in calls}
    ledger = read(root / 'docs/tracks/client/ledger.csv')
    # Same, minor and diff use the dedicated peer only as a route to a candidate.
    # No client/dedicated byte equality is inferred here.
    targets = collections.defaultdict(list)
    body = {r['address']: r['body'] for r in read(root / 'docs/tracks/client/bodies.csv')}
    for row in ledger:
        if row['server'] and not body[row['address']] and row['kind'] in ('same', 'minor', 'diff'):
            targets[console.CLIENT, int(row['address'], 16)].append(row)
            targets[console.DED, int(row['server'], 16)].append(row)
    anchors = {}
    for p, e in known[image].items():
        if len(native_for_elf.get(e, ())) == 1:
            anchors[p] = (next(iter(native_for_elf[e])), e, 'accepted ELF/source identity')
    # Accepted body/name ties without an ELF identity are also eligible callers.
    # Require one exact qualified method spelling in this image's rebuilt code;
    # ambiguous overloads or namespaces abstain. Do not use adjacent addresses.
    accepted_callers = set(known[image])
    source_bodies = read(root / 'docs/tracks/client/bodies.csv')
    accepted_client = {int(r['address'], 16) for r in source_bodies
                       if r['body'] in ('done', 'chosen', 'stop')}
    if image == console.CLIENT:
        accepted_callers.update(accepted_client)
        source_names = collections.defaultdict(set)
        for name, address in native.symbols.items():
            if address not in native.code: continue
            method = name_map.method_name(labels[name])
            source_names[method].add(address)
            source_names['::'.join(method.split('::')[-2:])].add(address)
        for row in source_bodies:
            if row['body'] not in ('done', 'chosen', 'stop') or not row['file'] or not row['symbol']:
                continue
            p = int(row['address'], 16)
            method = name_map.method_name(row['symbol'])
            candidates = source_names.get(method, set())
            if p not in anchors and len(candidates) == 1:
                anchors[p] = (next(iter(candidates)), None, row['file'] + ':' + row['symbol'])
    else:
        accepted_callers.update(int(r['server'], 16) for r in ledger if r['server'] and
                                r['kind'] == 'same' and int(r['address'], 16) in accepted_client)
    proposals, rejections = [], collections.defaultdict(set)
    called = set()
    for im in [image]:
        for p in sorted(accepted_callers | set(anchors)):
            pc = calls[im].get(p, [])
            touched = [row for _, q in pc for row in targets.get((im, q), ())]
            called.update(row['address'] for row in touched)
            if p not in anchors:
                for row in touched:
                    rejections[row['address']].add('no exact tree caller witness')
                continue
            f, e, source = anchors[p]
            fc = tree_calls.get(f, [])
            ec = elf_calls.get(e, []) if e is not None else None
            reason = (align(pc, fc, ec, known[im], native_for_elf) if ec is not None else
                      '' if len(pc) == len(fc) else 'call sequences disagree')
            if not reason and any(q in anchors and anchors[q][0] != n for (_, q), (_, n) in zip(pc, fc)):
                reason = 'already-tied source callee disagrees'
            for index, (_, q) in enumerate(pc):
                if (im, q) not in targets:
                    continue
                if reason:
                    for row in targets[im, q]: rejections[row['address']].add(reason)
                    continue
                n, g = fc[index][1], ec[index][1] if ec is not None else 0
                if n not in native.code:
                    continue
                for row in targets[im, q]:
                    proposals.append(dict(address=row['address'], kind=row['kind'], image=im,
                        pe=f'0x{q:08X}', elf=f'0x{g:08X}', native=f'0x{n:X}', rule='calls',
                        symbol=';'.join(sorted({labels[s] for s in native.code[n]})),
                        witness=f'{im}:{p:#010x}/tree:{f:#x}/ELF:{e or 0:#010x};call[{index}]={pc[index][0]:#010x};source={source}',
                        status='shape and all-caller consensus pending'))
    # The recorded class fitter supplies only admitted, whole-table identities.
    # Verify the rebuilt table's exact order against every established slot anew.
    windows = {(im, a): ps for im, a, ps in evidence['windows']}
    grouped = collections.defaultdict(list)
    for row in evidence['slot_audit']:
        if row.get('admitted_layout'):
            grouped[row['image'], row['table'], row['elf_table']].append(row)
    table_refusals = collections.Counter()
    for (im, table, etable), slots in sorted(grouped.items()):
        if im != image: continue
        touched = [row for slot in slots for row in targets.get((im, slot['address']), ())]
        if not touched:
            continue
        tsymbol = table_names.get(etable)
        nt = native.symbols.get(tsymbol)
        ps = windows.get((im, table), [])
        if not nt or not ps:
            table_refusals['no exact source table symbol'] += 1
            continue
        # Keep exact slots from the existing reconciler, including inherited methods.
        # Destructor pairs/overloads were reconciled against this whole original table.
        raw_slots = []
        offset = nt + 16
        while native.word(offset) in native.code or native.word(offset) == 0:
            value = native.word(offset)
            if not value: break # Unresolved loader bindings cannot prove a pure slot.
            raw_slots.append(value)
            offset += 8
            if len(raw_slots) > len(ps) + 1: break
        native_slots = native_order(raw_slots, native.code, labels)
        if len(native_slots) != len(ps):
            table_refusals['table slot counts disagree or unresolved slot'] += 1
            continue
        if any((q in anchors and anchors[q][0] != n) or
               (q in known[im] and n not in native_for_elf.get(known[im][q], ()))
               for q, (n, _) in zip(ps, native_slots)):
            table_refusals['established slot disagrees or lacks source witness'] += 1
            continue
        for slot in slots:
            q, index = slot['address'], slot['slot']
            if (im, q) not in targets or index >= len(native_slots): continue
            n = native_slots[index][0]
            for row in targets[im, q]:
                proposals.append(dict(address=row['address'], kind=row['kind'], image=im,
                    pe=f'0x{q:08X}', elf=f"0x{slot['elf']:08X}", native=f'0x{n:X}', rule='table',
                    symbol=';'.join(sorted({labels[s] for s in native.code[n]})), witness=f'{im}:{table:#010x};slot[{index}];tree:{nt:#x}',
                    status='shape and folded-body validation pending'))
    # One candidate per physical PE/source-function pair; retain every witness.
    unique = {}
    for row in proposals:
        key = row['rule'], row['address'], row['image'], row['native']
        if key in unique:
            unique[key]['witness'] += ' | ' + row['witness']
        else:
            unique[key] = row
    proposals = list(unique.values())
    occupied = collections.defaultdict(set)
    for im, elf_anchors in known.items():
        for p, e in elf_anchors.items():
            for n in native_for_elf.get(e, ()):
                occupied[im, n].add(p)
    for p, (n, _, _) in anchors.items(): occupied[image, n].add(p)
    choices = collections.defaultdict(set)
    for row in proposals:
        choices[row['image'], row['pe']].add(row['native'])
    for row in proposals:
        q, n, e, im = int(row['pe'], 16), int(row['native'], 16), int(row['elf'], 16), row['image']
        reasons = set(rejections[row['address']])
        if occupied[im, n] - {q}:
            reasons.add('conflict: source function already tied in this image')
        if len(choices[im, row['pe']]) > 1:
            reasons.add('conflict: different proposed functions; PE folding not established')
        qc, nc = calls[im].get(q, []), tree_calls.get(n, [])
        own = (align(qc, nc, elf_calls.get(e, []), known[im], native_for_elf) if e else
               '' if len(qc) == len(nc) else 'call sequences disagree')
        if own:
            reasons.add('shape mismatch: own ' + own)
        # A candidate is never promoted without the separate ABI/parameter and
        # source-body review, even if the mechanical sequence checks pass.
        reasons.add('parameter/member shape requires instruction and source review')
        row['status'] = ';'.join(sorted(reasons))
        rejections[row['address']].update(reasons)
    for row in ledger:
        if not body[row['address']] and row['kind'] in ('same', 'minor', 'diff'):
            if row['address'] not in called:
                rejections[row['address']].add('no tied caller')
            if not rejections[row['address']]:
                rejections[row['address']].add('no complete call or class-table witness')
    return proposals, rejections, table_refusals


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--image', choices=[console.CLIENT, console.DED], required=True,
                        help='PE matching the native build image (client or dedicated)')
    parser.add_argument('--scratch', type=Path, required=True)
    parser.add_argument('--publish', action='store_true',
                        help='save diagnostic/review tables under docs/tracks/client; never apply ties')
    args = parser.parse_args()
    rows, refusals, table_refusals = generate(args.root, args.native, args.scratch, args.image)
    rows = attach_reviews(rows, read(args.root / 'tools/tracks/fixtures/tree-reviews.csv'))
    prefix = console.SUBDIRS[args.image] + '-'
    fields = ['address', 'kind', 'image', 'pe', 'elf', 'native', 'rule', 'symbol', 'witness', 'status',
              'source_file', 'verdict', 'review_evidence']
    write(args.scratch / (prefix + 'tree-proposals.csv'), rows, fields)
    holdouts = []
    for rule in ('calls', 'table'):
        selected = [r for r in rows if r['rule'] == rule and r['kind'] == 'same']
        held = [dict(r, sample_seed=SEED, requested_holdout=40, available=len(selected), sample_rank=i)
                for i, r in enumerate(sample(selected), 1)]
        holdout_fields = fields + ['sample_seed', 'requested_holdout', 'available', 'sample_rank']
        write(args.scratch / (prefix + rule + '-holdout.csv'), held, holdout_fields)
        holdouts.extend(held)
        print(rule, 'same proposals', len(selected), 'holdout', len(held), 'accepted 0 (review gate closed)')
    ledger = {r['address']: r for r in read(args.root / 'docs/tracks/client/ledger.csv')}
    refusal_rows = [dict(image=args.image, address=a, kind=ledger[a]['kind'], reason=';'.join(sorted(rs)))
                    for a, rs in sorted(refusals.items())]
    refusal_fields = ['image', 'address', 'kind', 'reason']
    write(args.scratch / (prefix + 'tree-refusals.csv'), refusal_rows, refusal_fields)
    print('table refusals', json.dumps(table_refusals, sort_keys=True))
    if args.publish:
        folder = args.root / 'docs/tracks/client'
        publish_table(folder / 'tree-proposals.csv', args.image, rows, fields)
        publish_table(folder / 'tree-propagation-holdout.csv', args.image, holdouts, holdout_fields)
        publish_table(folder / 'tree-refusals.csv', args.image, refusal_rows, refusal_fields)
        path = folder / 'tree-propagation-inputs.json'
        metadata = json.loads(path.read_text()) if path.exists() else {'images': {}}
        def digest(path): return hashlib.sha256(path.read_bytes()).hexdigest()
        metadata.update(phase='candidate preflight; bulk propagation not enabled', sample_seed=SEED,
                        requested_holdout_per_rule=40, applied_ties=0)
        metadata['images'][args.image] = dict(native=str(args.native), native_sha256=digest(args.native),
            bodies_sha256=digest(folder / 'bodies.csv'),
            ledger_sha256=digest(folder / 'ledger.csv'),
            class_evidence_sha256=digest(args.root / 'out/name-map/class-evidence.json'),
            review_sha256=digest(args.root / 'tools/tracks/fixtures/tree-reviews.csv'),
            elf_sha256=digest(input_path(None, 'BF2_LINUX_SERVER_DIR', 'bin/ia-32/bf2')),
            pe_sha256=digest(input_path(None, 'BF2_RETAIL_GAME_DIR', args.image)),
            raw_proposals=dict(collections.Counter(r['rule'] for r in rows)),
            same_proposals=dict(collections.Counter(r['rule'] for r in rows if r['kind'] == 'same')),
            same_mechanical_survivors=sum(r['kind'] == 'same' and r['status'] ==
                'parameter/member shape requires instruction and source review' for r in rows),
            table_refusals=table_refusals)
        path.write_text(json.dumps(metadata, indent=2, sort_keys=True) + '\n')


if __name__ == '__main__':
    main()
