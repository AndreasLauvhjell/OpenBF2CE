#!/usr/bin/env python3
"""[CHOSEN, not recovered] Independently audit the residual PE member shapes.

The frozen residual scope, complete bytes from both images, member-specific
shapes and a separate hold-out are required before publishing library claims.
Unrecognized bodies remain on the hand list; caller areas never establish ties.
"""
import argparse
import collections
import csv
import json
from pathlib import Path
import random
import re

import client_classify as cc
import function_kinds as old
from input_paths import require_input

ROOT = old.ROOT
TABLE = 'docs/tracks/client/function-members.csv'
SCOPE = 'tools/tracks/fixtures/function-member-scope.csv'
REVIEWS = 'tools/tracks/fixtures/function-member-holdout.csv'
INPUTS = 'docs/tracks/client/function-member-inputs.json'
HAND = 'tools/tracks/fixtures/function-member-hand.csv'
SEED = 16016
FIELDS = (*old.FIELDS, 'callees', 'strings', 'area_evidence', 'member_kind')
REVIEW_FIELDS = (*old.REVIEW_FIELDS, 'tested_rule')


class MemberImage(old.AuditImage):
    def __init__(self, root, game, image, folder, scope, key, scratch):
        super().__init__(root, game, image, folder, scope, key, scratch)
        self.path = game / image
        self.sizes = {int(r['entry'], 16): int(r['size']) for r in
                      cc.rows(root / 'out/name-map/exports' / folder / 'functions.tsv')}

    def ensure(self, entry):
        """Decode an exported helper's own span, never the space to its neighbour."""
        if entry in self.records:
            return True
        size = self.sizes.get(entry)
        if not size or size > 8192 or not self.ranges.get(entry):
            return False
        end = max(entry + size, *(a + n for a, n in self.ranges[entry]))
        length = end - entry
        decoded = old.twin_account.focused_decode(self.path, entry, length)
        cursor, ins = entry, []
        while cursor < entry + length and cursor in decoded:
            raw, text = decoded[cursor]
            ins.append((cursor, raw, re.sub(r' <[^>]*>', '', text)))
            cursor += len(raw)
        off = self.pe.off(entry)
        if off is None or cursor != entry + length:
            return False
        if ins and ins[-1][2] == 'pop ebp':
            tail = self.pe.data[off + length:off + length + 3]
            if tail and tail[0] in (0xc2, 0xc3):
                n = 3 if tail[0] == 0xc2 else 1
                ins.append((cursor, tail[:n], 'ret ' + hex(int.from_bytes(tail[1:3], 'little')) if n == 3 else 'ret'))
                cursor += n
                length += n
        raw = self.pe.data[off:off + length]
        complete = b''.join(b for _, b, _ in ins) == raw
        self.records[entry] = dict(instructions=ins, complete=complete, end=cursor,
                                  sha256=old.digest(raw), literals=[], extension=0)
        return complete


def calls(image, entry):
    return [(p, image.target(t)) for p, _, t in image.records[entry]['instructions']
            if t.startswith('call ')]


def imported_free(target):
    return isinstance(target, str) and '?bf_free@memory@hfe@dice@@YAXPAX@Z' in target


def tree_range_erase(image, entry):
    if not image.ensure(entry):
        return ''
    shape = image.shape(entry)
    if (shape[-1:] != ('ret 0xc',) or
            sum(t.startswith('cmp byte ptr [') for t in shape) < 4):
        return ''
    for _, target in calls(image, entry):
        if isinstance(target, int) and image.ensure(target):
            kind, rule, evidence = old.classify(image, target)
            if rule == 'tree-destroy-v1':
                return evidence + '; ' + old.element_width(image, target, rule)
    return ''


# Complete instruction shapes, with only direct-call destinations and relocatable
# image addresses normalized by AuditImage.shape. Each seed's helpers are checked
# separately: matching a parent with an unidentified callee is insufficient.
SEEDS = {
    'tree-tidy-v1': 0x409b70,
    'vector-tidy-v1': 0x461000,
    'list-erase-plain-v1': 0x6a6a50,
    'list-erase-value-v1': 0x462300,
    'list-resize-plain-v1': 0x4d8230,
    'vector-resize-value-v1': 0x5ceb50,
    'vector-tidy-plain-v1': 0x4067f0,
    'list-clear-string-v1': 0x4072f0,
    'list-tidy-string-v1': 0x407e10,
    'deque-growmap-v1': 0x433750,
    'tree-destroy-value-v1': (0x4e9430, 0x6c7fa0, 0x6cb2e0),
    'destroy-range-refcount-v1': 0x5ce4b0,
    'destroy-range-vector-v1': 0x4794c0,
    'destroy-range-string-vector-v1': 0x47f700,
    'destroy-range-vector-vector-v1': 0x4f70c0,
    'copy-range-refcount-v1': 0x6faee0,
    'list-tidy-plain-v1': 0x444520,
}

# These complete bodies have only one positive each. Keep their byte-bound hand
# decisions instead of presenting their own examples as independently tested rules.
HAND_RULES = {'vector-tidy-plain-v1', 'list-clear-string-v1', 'list-tidy-string-v1',
              'deque-growmap-v1', 'list-tidy-plain-v1', 'destroy-range-vector-v1',
              'destroy-range-string-vector-v1', 'destroy-range-vector-vector-v1',
              'destroy-range-refcount-v1', 'list-erase-plain-v1', 'copy-range-refcount-v1'}

# Strides/cleanup observed in both original helper bodies, not native sizeofs.
VALUE_HELPERS = {
    0x45f8e0: '8-byte values; decrement [value]; at zero dispatch through [[value]+4]+0x18',
    0x42d8d0: '8-byte values; decrement [value]; at zero dispatch through [[value]+4]+0x18',
    0x4753d0: '108-byte values; strings +0x50/+0x24/+8',
    0x5d1550: '108-byte values; strings +0x50/+0x24/+8',
    0x47e6c0: '92-byte values; strings +0x3C/+0x20/+4',
    0x5ce680: '92-byte values; strings +0x3C/+0x20/+4',
    0x47f700: '44-byte values; nested vector +0x1C then string +0',
    0x5dbad0: '44-byte values; nested vector +0x1C then string +0',
    0x4917a0: '132-byte values; two strings stepping back 0x20 then strings +0x1C/+0',
    0x45b810: '132-byte values; two strings stepping back 0x20 then strings +0x1C/+0',
    0x4f70c0: '20-byte values; nested vector of 16-byte values',
    0x46f990: '20-byte values; nested vector of 16-byte values',
    0x4794c0: '16-byte values; trivial nested vector +4',
    0x65da10: '16-byte values; trivial nested vector +4',
    0x461e30: 'value tree +0x1C, reference-counted fields +0x18/+0x14/+0xC; full width unobservable',
    0x42f210: 'value tree +0x1C, reference-counted fields +0x18/+0x14/+0xC; full width unobservable',
    0x444520: 'value is a list with trivial payloads; full width unobservable',
    0x5f2a80: 'value is a list with trivial payloads; full width unobservable',
}


def length_error(image, entry, literal, depth=2, visited=None):
    visited = set() if visited is None else visited
    if entry in visited or not image.ensure(entry):
        return ''
    visited.add(entry)
    for _, _, text in image.records[entry]['instructions']:
        for word in re.findall(r'0x[0-9a-f]+', text):
            target = int(word, 16)
            throws = any(isinstance(t, str) and '_CxxThrowException' in t for _, t in calls(image, entry))
            if (image.pe.section(target) in ('.rdata', '.data') and image.pe.cstr(target, 128) == literal
                    and throws):
                return old.hx(entry) + ' references ' + literal
    for _, target in calls(image, entry):
        if isinstance(target, int):
            if literal in image.length_errors(target):
                return old.hx(target) + ' constructs ' + literal
            if depth:
                detail = length_error(image, target, literal, depth - 1, visited)
                if detail:
                    return detail
    return ''


def helper_evidence(image, entry, rule):
    operations = calls(image, entry)
    local = [(p, t) for p, t in operations if isinstance(t, int)]
    if rule.startswith(('destroy-range-', 'copy-range-')):
        if not any(imported_free(t) for _, t in operations):
            return ''
        descriptions = {
            'destroy-range-refcount-v1': '4-byte values; release reference, free at zero, advance 4 until end; destroy range',
            'destroy-range-vector-v1': '16-byte values; free nested vector storage +4, zero triple, advance 16 until end; destroy range',
            'destroy-range-vector-vector-v1': '20-byte values; nested vector of 16-byte values, free inner then outer storage; destroy range',
            'destroy-range-string-vector-v1': '44-byte values; destroy nested vector +0x1C then basic_string +0; destroy range',
            'copy-range-refcount-v1': '4-byte values; acquire source, release destination, assign, advance both by 4, return output end; copy range, not uninitialized construction',
        }
        if rule == 'destroy-range-string-vector-v1':
            if len(local) != 1 or local[0][1] not in VALUE_HELPERS or not image.ensure(local[0][1]):
                return ''
        return descriptions[rule]
    if rule == 'list-tidy-plain-v1':
        if not local and len(operations) == 2 and all(imported_free(t) for _, t in operations):
            return 'clear trivial nodes using saved successor and stable header; free header; zero header pointer; payload width unobservable'
        return ''
    if rule == 'tree-destroy-value-v1':
        # Self-recursion does not classify a payload destructor or any other
        # local helper. Every non-self callee needs its own image-bound decision.
        if any(t != entry and t not in image.destructors for _, t in local):
            return ''
        shape = image.shape(entry)
        guards = [t for t in shape if t.startswith('cmp byte ptr [')]
        nil_offsets = [int(m[1], 16) for t in guards
                       if (m := re.fullmatch(r'cmp byte ptr \[\w+ \+ (0x[0-9a-f]+)\], 0x0', t))]
        if (len(nil_offsets) == 2 and nil_offsets[0] == nil_offsets[1]
                and 'call self' in shape and 'mov ebx, dword ptr [ebx]' in shape
                and shape[-1:] == ('ret 0x4',) and any(imported_free(t) for _, t in operations)):
            return ('_Tree::_Erase; right recursion, left traversal, paired nil guards; payload cleanup then '
                    'node free; node value occupies %d bytes between links +0xC and colour +%s; type unresolved; calls %s' %
                    (nil_offsets[0] - 13, hex(nil_offsets[0] - 1),
                     ';'.join(old.hx(p) + '->' + (old.hx(t) if isinstance(t, int) else t) for p, t in operations)))
        return ''
    if rule == 'tree-tidy-v1':
        if len(local) != 1 or not any(imported_free(t) for _, t in operations):
            return ''
        detail = tree_range_erase(image, local[0][1])
        return 'range erase ' + old.hx(local[0][1]) + '; ' + detail if detail else ''
    if rule == 'vector-resize-value-v1':
        matches = []
        for _, t in local:
            if image.ensure(t) and old.classify(image, t)[1] == 'vector-insert-v1':
                matches.append(t)
        if len(matches) != 1:
            return ''
        return 'fill insert ' + old.hx(matches[0]) + '; ' + old.element_width(image, matches[0], 'vector-insert-v1')
    if rule in ('vector-tidy-v1', 'list-erase-value-v1'):
        if len(local) != 1 or not image.ensure(local[0][1]):
            return ''
        target = local[0][1]
        if target not in VALUE_HELPERS:
            return ''
        ins = image.records[target]['instructions']
        steps = [t for _, _, t in ins if re.fullmatch(r'add e(?:si|di), 0x[0-9a-f]+', t)]
        return ('value teardown ' + old.hx(target) + '; ' + VALUE_HELPERS[target] +
                '; helper SHA256 ' + image.records[target]['sha256'] +
                ('; ' + '; '.join(steps) if steps else ''))
    if rule == 'list-resize-plain-v1':
        if len(local) != 1 or not image.ensure(local[0][1]):
            return ''
        target = local[0][1]
        detail = length_error(image, target, 'list<T> too long')
        if not detail:
            return ''
        return 'list fill insert ' + old.hx(target) + '; ' + detail + '; count +8; sentinel +4; plain node unlink/free when shrinking; payload width unobservable in this resize body'
    if rule == 'list-erase-plain-v1' and len(operations) == 1 and imported_free(operations[0][1]):
        return 'plain value at node +8; width unobservable in this erase body; no value destructor'
    if rule == 'vector-tidy-plain-v1' and len(operations) == 1 and imported_free(operations[0][1]):
        return 'pointer triple +4/+8/+C; null guard; free storage; zero triple; trivial element destruction; element width unobservable'
    if rule == 'list-clear-string-v1':
        if (not local and len(operations) == 2 and any(imported_free(t) for _, t in operations)
                and any(isinstance(t, str) and '??1?$basic_string@D' in t for _, t in operations)):
            return 'reset sentinel links and count; traverse old chain; destroy basic_string at node +8 then free node; string width established by MSVCP71 value destruction, total node width unresolved'
    if rule == 'list-tidy-string-v1':
        if len(local) == 1 and image.ensure(local[0][1]) and any(imported_free(t) for _, t in operations):
            target = local[0][1]
            # Dedicated seed is resolved through the frozen peer map below.
            seed = image.seed_entries['list-clear-string-v1']
            if image.shape(target) == image.shape(seed) and helper_evidence(image, target, 'list-clear-string-v1'):
                return 'list clear ' + old.hx(target) + '; destroy string values, free header and zero header pointer; element width unresolved'
    if rule == 'deque-growmap-v1':
        detail = length_error(image, entry, 'deque<T> too long')
        if detail and any(imported_free(t) for _, t in operations):
            return 'deque _Growmap; +4 map/+8 map size/+C offset; 1.5x growth with minimum eight extra slots; wrap-copy two map arms; 4-byte map pointers; 28-byte data elements from max_size bound 0x9249249; ' + detail
    return ''


def classify(image, entry, seeds):
    if not image.records[entry]['complete']:
        return '', ''
    shape = image.shape(entry)
    for rule, variants in seeds.items():
        if shape not in variants:
            continue
        detail = helper_evidence(image, entry, rule)
        if detail:
            return rule, 'complete ' + rule + ' instruction shape; ' + detail
    return '', ''


def population(rows):
    return old.digest(json.dumps([[r[k] for k in ('address', 'server', 'rule',
        'client_sha256', 'dedicated_sha256')] for r in rows], separators=(',', ':')).encode())


def holdout(rows):
    result = []
    rules = sorted({r['rule'] for r in rows if r['rule'] and not r['rule'].startswith('hand:')})
    for index, rule in enumerate(rules):
        candidates = [r for r in rows if r['rule'] == rule]
        seed = SEED + (sorted(SEEDS).index(rule) if rule in SEEDS else index)
        rng = random.Random(seed)
        sample = rng.sample(candidates, min(40, len(candidates)))
        # Review small positive populations in full, then add independent
        # abstentions for this rule. Another rule is not an engine-code verdict.
        if len(sample) < 40:
            sample += rng.sample([r for r in rows if r['rule'] != rule],
                                 min(40 - len(sample), len(rows) - len(candidates)))
        result += [dict(population=population(rows), seed=str(seed), **{'class': '3'},
                        **{k: r[k] for k in ('address', 'server', 'rule')},
                        tested_rule=rule, verdict='', evidence='')
                   for r in sorted(sample, key=lambda r: r['address'])]
    return result


def reviewed(rows, reviews):
    keys = (*old.REVIEW_FIELDS[:6], 'tested_rule')
    return (bool(reviews) and
        [tuple(r[k] for k in keys) for r in reviews] == [tuple(r[k] for k in keys) for r in holdout(rows)] and
        all(r['verdict'] == 'right' and r['evidence'].strip() for r in reviews))


def source_area(path):
    path = path.replace('\\', '/')
    if 'Code/BF2/' in path:
        path = path.split('Code/BF2/', 1)[1]
    if path.startswith('Game/Objects/Game/PlayerControlObject'):
        return 'PlayerControlObject'
    for prefix, area in [('Game/GameLogic/', 'GameLogic'), ('Game/GameClient/', 'GameClient'),
                         ('Game/GameServer/', 'GameServer'),
                         ('AI/AIInterface/BFKnowledge/', 'BFKnowledge')]:
        if path.startswith(prefix):
            return area
    return str(Path(path).parent) if path and '/' in path else ''


def context(root, image, rows, bodies):
    """Attach reading hints only. No inferred area/name can publish a source tie."""
    callers = collections.defaultdict(set)
    for row in cc.rows(root / 'out/name-map/exports/BF2exe/calls.tsv'):
        for callee in row['callees'].split(','):
            if callee:
                callers[int(callee, 16)].add(int(row['entry'], 16))
    facts = json.loads((root / 'out/name-map/class-evidence.json').read_text())
    classes = {table: identity[0] for name, table, identity, _ in facts['classes'] if name == 'BF2.exe'}
    tables = {table for entries in image.tables.values() for table, _ in entries}
    by_address = {int(a, 16): b for a, b in bodies.items()}
    for row in rows:
        entry = int(row['address'], 16)
        record = image.records[entry]
        stored = []
        for _, _, text in record['instructions']:
            match = re.fullmatch(r'mov dword ptr \[e(?:cx|si|di)(?: \+ 0x[0-9a-f]+)?\], (0x[0-9a-f]+)', text)
            if match and int(match[1], 16) in tables:
                table = int(match[1], 16)
                stored.append((table, classes.get(table, 'class with vtable ' + old.hx(table))))
        row['this_class'] = '; '.join(dict.fromkeys(name for _, name in stored))
        if not row['this_class']:
            row['this_class'] = '; '.join(dict.fromkeys(classes.get(table, 'class with vtable ' + old.hx(table))
                                                      for table, _ in image.tables.get(entry, ())))
        labels = []
        for site, target in calls(image, entry):
            label = by_address.get(target, {}).get('symbol', '') if isinstance(target, int) else target
            labels.append(old.hx(site) + '->' + (old.hx(target) if isinstance(target, int) else str(target)) +
                          (':' + label if label and isinstance(target, int) else ''))
        row['callees'] = '; '.join(labels)
        row['strings'] = '; '.join(old.hx(site) + '->' + old.hx(target) + ':' + value
                                  for site, target, value in record['literals'])
        row['member_kind'] = ''
        # Only a reading hint: a helper may have a written body or an unresolved
        # base, so this never classifies/publishes a generated destructor.
        imports = [t for _, t in calls(image, entry) if isinstance(t, str)]
        if stored and any('??1?' in t or '??_D?' in t for t in imports):
            row['member_kind'] = 'destructor candidate; member/base cleanup still needs comparison'
        if stored and any('??0?' in t for t in imports):
            row['member_kind'] = ('special-member candidate; local string construction does not distinguish constructor/destructor'
                if row['member_kind'] else 'constructor candidate; member/base initialization still needs comparison')
        if entry == 0x444920 and record['sha256'] == '9ed45f2494532089f86930a8d5d5803b908211cbd008b820faa66950f2560a17':
            row['member_kind'] = 'implicit destructor of the class with vtable 0x0089A6C8; class identity unknown'
            row['description'] = ('Derived vtable 0x0089A6C8; list +0x7C, vector +0x68, strings +0x3C/+0x20/+4, '
                'then base vtable 0x008996F8; no other logic. Dedicated 0x00436070 stores '
                '0x0078EC08/0x0078DCC8 with the same reverse cleanup. Keep on hand list until class is identified.')
        if entry == 0x6b98a0:
            row['member_kind'] = 'implicit destructor body; NetServer member order compared with source'
        if entry == 0x6c4d50:
            row['member_kind'] = 'member-only destructor; PE scalar deleting form; ExcelLexicon member order compared with source'
        if entry == 0x6c4c80 and record['sha256'] == '787f471db58f0a2ac19a082fe4fb9b78c648edff44f0bf0e38e770e454016d22':
            row['this_class'] = 'Hash<std::string, std::wstring, StringHashFunc>'
            row['description'] = ('Clear each bucket chain, retaining next before destroying wide-string value '
                'then string key and freeing the node; zero bucket heads, retain capacity. '
                'Dedicated 0x00672190 agrees; ELF named Hash::clear 0x08465780 has the same order. Candidate only.')
            row['candidate_file'] = 'Code/BF2/Core/Hash.h'
            row['candidate_symbol'] = 'dice::hfe::Hash<std::string, std::wstring, StringHashFunc>::clear'
            row['area'] = 'Core'
            row['area_evidence'] = 'original PE bucket traversal and value/key destruction; named ELF counterpart and source member order'
        row.setdefault('area_evidence', '')
        # Original __FILE__ strings are stronger area evidence than callers.
        paths = [v for _, _, v in record['literals'] if 'Code\\BF2\\' in v or 'Code/BF2/' in v]
        areas = {source_area(path) for path in paths} - {''}
        if len(areas) == 1:
            row['area'] = areas.pop()
            row['area_evidence'] = 'attested source-path literal in this body'
        elif row['area'] == 'Unresolved area':
            own = by_address.get(entry, {})
            hint = own.get('file') or own.get('near')
            if hint:
                row['area'] = source_area(hint)
                row['area_evidence'] = '[INFERRED] existing source-file hint: ' + hint
            else:
                pending = [(a, (a,)) for a in callers[entry]]
                seen, witnesses = {entry}, []
                while pending:
                    address, chain = pending.pop()
                    if address in seen:
                        continue
                    seen.add(address)
                    body = by_address.get(address, {})
                    path = body.get('file') or body.get('near')
                    if path:
                        witnesses.append((source_area(path), chain, path))
                    elif len(chain) < 3:
                        pending.extend((a, (*chain, a)) for a in callers[address])
                areas = {a for a, _, _ in witnesses} - {''}
                if len(areas) == 1:
                    row['area'] = areas.pop()
                    row['area_evidence'] = '[INFERRED] unanimous caller context within three edges: ' + '; '.join(
                        '->'.join(old.hx(a) for a in chain) + ':' + path for _, chain, path in witnesses[:8])
        if (not row['candidate_file'] and stored and
                row['member_kind'].startswith(('destructor candidate', 'constructor candidate'))):
            names = [name for _, name in stored if not name.startswith('class with vtable ')]
            if names:
                row['candidate_symbol'] = names[0] + ('::~' if row['member_kind'].startswith('destructor') else '::') + names[0].rsplit('::', 1)[-1]
                row['description'] = row['member_kind'] + '; ' + row['this_class'] + '; ' + row['description']
        if row['area'].startswith('Code/BF2/'):
            row['area'] = source_area(row['area'] + '/context.cpp')
        for class_name in ('GameLogic', 'GameClient', 'GameServer', 'PlayerControlObject'):
            if row['area'] == 'dice::hfe::' + class_name or row['area'] == 'dice::hfe::world::' + class_name:
                row['area'] = class_name


def approved_claims(root, game):
    if not (root / TABLE).exists():
        return []
    inputs = json.loads((root / INPUTS).read_text())
    for name, sha in inputs['files'].items():
        if old.digest((root / name).read_bytes()) != sha:
            raise ValueError('stale function-member input: ' + name)
    rows = old.read(root / TABLE)
    scope = old.read(root / SCOPE)
    keys = ('address', 'server', 'kind', 'size')
    if ([tuple(r[k] for k in keys) for r in rows] != [tuple(r[k] for k in keys) for r in scope]
            or len({r['address'] for r in rows}) != len(rows)):
        raise ValueError('function-member scope mismatch')
    if not reviewed(rows, old.read(root / REVIEWS)):
        return []
    result = []
    for image, _, key in old.IMAGES:
        pe = cc.Image(game / image)
        if old.digest(pe.data) != inputs['images'][image]:
            raise ValueError('function-member image changed: ' + image)
        for row in rows:
            first = int(row[key], 16)
            end = int(row['client_end' if key == 'address' else 'dedicated_end'], 16)
            off = pe.off(first)
            sha = row['client_sha256' if key == 'address' else 'dedicated_sha256']
            if (off is None or end <= first or pe.off(end - 1) != off + end - first - 1
                    or old.digest(pe.data[off:off + end - first]) != sha):
                raise ValueError('function-member bytes changed: ' + row[key])
    for row in rows:
        if row['rule'] and row['review'] == 'right':
            result.append(dict(image='BF2.exe', address=row['address'], body='library',
                evidence='function-kind-library', library='stl', via=row['rule'] + '; dedicated ' + row['server'],
                reason=row['client_evidence'] + '; dedicated: ' + row['dedicated_evidence']))
    return result


def generate(root, game, scratch):
    scope = old.read(root / SCOPE)
    images = [MemberImage(root, game, image, folder, scope, key, scratch)
              for image, folder, key in old.IMAGES]
    # Resolve counterpart seeds from the frozen scope, rather than guessing an
    # adjacent dedicated symbol or transferring a client-only shape across images.
    peers = {int(r['address'], 16): int(r['server'], 16) for r in scope}
    seeds = [{}, {}]
    for index, image in enumerate(images):
        image.seed_entries = {rule: (client[0] if isinstance(client, tuple) else client)
                              for rule, client in SEEDS.items()}
        if index:
            image.seed_entries = {rule: peers[client] for rule, client in image.seed_entries.items()}
    for rule, clients in SEEDS.items():
        if rule in HAND_RULES:
            continue
        for client in clients if isinstance(clients, tuple) else (clients,):
            for index, entry in enumerate((client, peers[client])):
                image = images[index]
                if image.ensure(entry) and helper_evidence(image, entry, rule):
                    seeds[index].setdefault(rule, []).append(image.shape(entry))
    bodies = {r['address']: r for r in old.read(root / 'docs/tracks/client/bodies.csv')}
    origins = {r['address']: r for r in old.read(root / old.TABLE)}
    hand = {r['address']: r for r in old.read(root / HAND)}
    rows, packet = [], []
    for item in scope:
        a, d = int(item['address'], 16), int(item['server'], 16)
        pair = [classify(im, e, seed) for im, e, seed in zip(images, (a, d), seeds)]
        rule = pair[0][0] if pair[0][0] == pair[1][0] else ''
        decision = hand.get(item['address'])
        if decision:
            original_rule = decision['rule']
            valid = (original_rule in HAND_RULES and decision['server'] == item['server'])
            details = []
            for im, e, prefix in zip(images, (a, d), ('client', 'dedicated')):
                rec = im.records[e]
                valid &= (rec['sha256'] == decision[prefix + '_sha256'] and
                          old.hx(rec['end']) == decision[prefix + '_end'])
                details.append(helper_evidence(im, e, original_rule))
            if not valid or not all(details):
                raise ValueError('hand member classification no longer established: ' + item['address'])
            rule = 'hand:' + original_rule
            pair = [(rule, 'hand classification of complete original body; ' + detail) for detail in details]
        row = dict(origins[item['address']])
        row.update(rule=rule, **{'class': '3' if rule else '5'},
            review='pending' if rule else 'unresolved',
            client_evidence=pair[0][1], dedicated_evidence=pair[1][1])
        if rule:
            row['description'] = pair[0][1]
        for im, e, prefix in zip(images, (a, d), ('client', 'dedicated')):
            row[prefix + '_end'] = old.hx(im.records[e]['end'])
            row[prefix + '_sha256'] = im.records[e]['sha256']
        body = bodies.get(item['address'], {})
        if body.get('body') in ('done', 'chosen', 'stop'):
            row.update(review='source-tied', candidate_file=body['file'], candidate_symbol=body['symbol'])
        rows.append(row)
    reviews = old.read(root / REVIEWS) if (root / REVIEWS).exists() else []
    if reviewed(rows, reviews):
        for row in rows:
            if row['rule'] and row['review'] != 'source-tied':
                row['review'] = 'right'
    elif reviews:
        print('Function-member population/sample changed: prior rule approval invalidated')
    for row in rows:
        if row['rule'].startswith('hand:') and row['review'] != 'source-tied':
            row['review'] = 'right'
    context(root, images[0], rows, bodies)
    seen = set()
    for sample in holdout(rows):
        if sample['address'] in seen:
            continue
        seen.add(sample['address'])
        packet.append(json.dumps(next(r for r in rows if r['address'] == sample['address']), indent=2))
        for im, key in zip(images, ('address', 'server')):
            packet.append(im.image + ' ' + sample[key])
            packet += ['%s %s %s' % (old.hx(p), b.hex(), t)
                       for p, b, t in im.records[int(sample[key], 16)]['instructions']]
    (scratch / 'function-member-holdout.txt').write_text('\n'.join(packet))
    return rows


def summary(rows):
    lines = ['# Residual function members', '',
        'The frozen scope is the 621 rows left by the first function-kind audit. '
        'Member shapes use independently '
        'decoded original bytes in both PEs. A caller context is a reading hint, never a tie. '
        'Constructor/destructor candidates remain on the hand list until member order and '
        'base cleanup have been checked against source. Unobservable widths remain explicit.', '',
        '| Rule | Candidates | Approved | Hold-out positive / abstain |', '| --- | ---: | ---: | --- |']
    for rule, count in sorted(collections.Counter(r['rule'] for r in rows if r['rule']).items()):
        sample = [r for r in holdout(rows) if r['tested_rule'] == rule]
        positives = sum(r['rule'] == rule for r in sample)
        lines.append('| %s | %d | %d | %d / %d |' % (rule, count,
            sum(r['rule'] == rule and r['review'] == 'right' for r in rows), positives, len(sample) - positives))
    lines += ['', f'Each general rule has a separate 40-row hold-out, with seeds starting at {SEED}. '
              'A positive population smaller than 40 is reviewed in full and supplemented with '
              'abstentions for that rule to reach 40 distinct rows. An abstention supplies no '
              'classification; a row can be a positive for a different rule. '
              '[Individual decisions](../../../tools/tracks/fixtures/function-member-holdout.csv). '
              'The single-positive shapes are byte-bound hand classifications, labelled `hand:`; '
              'their own seeds are not presented as independently validated rules. '
              '[Hand decisions](../../../tools/tracks/fixtures/function-member-hand.csv).', '']
    counts = collections.Counter('standard-library' if r['review'] == 'right' else
        'source-tied' if r['review'] == 'source-tied' else 'hand list' for r in rows)
    lines += ['| Frozen 621-row scope | Before | After |', '| --- | ---: | ---: |',
              '| New standard-library classifications | 0 | %d |' % counts['standard-library'],
              '| Direct source ties | 0 | %d |' % counts['source-tied'],
              '| Residual hand list, including unidentified special members | 621 | %d |' % counts['hand list'], '',
              'An original-byte SafeSEH scan checked 863 EH3 dispatchers. Their unwind-action entries '
              'are all zero; none of the 1,008 exported catch targets is in this scope. The other '
              'SafeSEH entry, 0x0083D492, imports MSVCR71!_except_handler3. No exception-fragment '
              'classification was added. This does not infer an unknown class or member type.', '']
    lines += ['| Remaining area | Rows | Entries |', '| --- | ---: | --- |']
    groups = collections.defaultdict(list)
    for row in rows:
        if row['review'] not in ('right', 'source-tied'):
            groups[row['area']].append(row['address'])
    for area, addresses in sorted(groups.items(), key=lambda p: (-len(p[1]), p[0])):
        lines.append('| %s | %d | %s |' % (area.replace('|', '\\|'), len(addresses), ', '.join(addresses)))
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--game', type=Path)
    parser.add_argument('--scratch', type=Path, required=True)
    parser.add_argument('--prepare-holdout', action='store_true')
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    require_input(parser, args, '--game', 'BF2_RETAIL_GAME_DIR')
    if not args.scratch.is_dir():
        parser.error('--scratch must exist')
    rows = generate(args.root, args.game, args.scratch)
    if args.prepare_holdout:
        (args.scratch / 'function-member-holdout.csv').write_text(old.csv_text(holdout(rows), REVIEW_FIELDS))
        (args.scratch / 'function-member-candidates.csv').write_text(old.csv_text(rows, FIELDS))
        print(collections.Counter(r['rule'] for r in rows))
        return
    content = old.csv_text(rows, FIELDS)
    if args.check:
        return 0 if all((cc.client.check_text(args.root / TABLE, content),
            cc.client.check_text(args.root / 'docs/tracks/client/function-members-summary.md', summary(rows)))) else 1
    (args.root / TABLE).write_text(content)
    (args.root / 'docs/tracks/client/function-members-summary.md').write_text(summary(rows))
    inputs = dict(images={name: old.digest((args.game / name).read_bytes()) for name, _, _ in old.IMAGES},
                  files={name: old.digest((args.root / name).read_bytes()) for name in
                         (TABLE, SCOPE, REVIEWS, HAND, old.DESTRUCTORS, 'tools/tracks/function_members.py',
                          old.TABLE, 'tools/tracks/function_kinds.py')})
    (args.root / INPUTS).write_text(json.dumps(inputs, sort_keys=True, indent=2) + '\n')
    print(collections.Counter(r['rule'] for r in rows))


if __name__ == '__main__':
    raise SystemExit(main())
