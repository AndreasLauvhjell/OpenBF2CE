#!/usr/bin/env python3
"""[CHOSEN, not recovered] Re-prove table publishers without changing admissions."""
import argparse
import collections
import csv
import json
from pathlib import Path

import client_classify
import compiler_variants
from input_paths import input_path
from pe_ledger import Image
import pe_flow
import server_twins
from publisher_tables import PublisherTables
from twin_roots import csv_text

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def complete_publisher(events, pair):
    return any(kind == 'callee-body' and (a, b) == pair for kind, _, a, b, _ in events)


def canonical_pair(key, image):
    pair = tuple(int(x, 16) for x in key.split('->'))
    if image == 'bf2_w32ded.exe':
        pair = tuple(reversed(pair))
    elif image != 'BF2.exe':
        raise ValueError('unknown publisher image')
    return '->'.join(f'0x{x:08X}' for x in pair)


def table_complete(publishers, bound, slots):
    return bool(publishers) and all(publishers) and bound and slots


def dependency_order(keys, dependencies):
    """Order dependency components, including base cycles before dependants."""
    keys = set(keys)
    edges = {key: set(dependencies.get(key, ())) & keys for key in keys}
    visited, finish = set(), []
    def visit(key):
        if key in visited:
            return
        visited.add(key)
        for child in sorted(edges[key]):
            visit(child)
        finish.append(key)
    for key in sorted(keys):
        visit(key)
    reverse = {key: set() for key in keys}
    for key in keys:
        for child in edges[key]:
            reverse[child].add(key)
    components, owners = [], {}
    for key in reversed(finish):
        if key in owners:
            continue
        group, queue = set(), [key]
        while queue:
            node = queue.pop()
            if node in owners:
                continue
            owners[node] = len(components)
            group.add(node)
            queue.extend(reverse[node])
        components.append(group)
    pending, ordered, cycles = set(range(len(components))), [], []
    while pending:
        ready = sorted((i for i in pending if not {
            owners[child] for key in components[i] for child in edges[key]
            if owners[child] != i} & pending), key=lambda i: sorted(components[i]))
        for i in ready:
            ordered.extend(sorted(components[i]))
            if len(components[i]) > 1 or any(key in edges[key] for key in components[i]):
                cycles.extend(components[i])
        pending.difference_update(ready)
    return ordered, sorted(cycles)


def generate(root, game, *, assume_memory_certificate=False):
    directory = root / 'docs/tracks/client'
    ledger = read(directory / 'ledger.csv')
    images, ranges, instructions, flows = [], [], [], []
    for name, sub in (('BF2.exe', 'BF2exe'), ('bf2_w32ded.exe', 'Bf2_w32ded')):
        path, export = game / name, root / 'out/name-map/exports' / sub
        client_classify.verify_image(path, export, name)
        pe = Image(path)
        pe.relocations.sort()
        rs = client_classify.body_ranges(export / 'effects-ranges.tsv')
        ins = server_twins.disassembly(path)
        images.append(pe)
        ranges.append(rs)
        instructions.append(ins)
    ranges[0] = server_twins.supplement_client_ranges(images[0], ranges[0])
    ranges[1] = server_twins.supplement_dedicated_ranges(images[1], ranges[1])
    import twin_routes
    facts = twin_routes.delete_cleanup_facts(game, images)
    for name, pe, rs, ins, cleanup in zip(('BF2.exe', 'bf2_w32ded.exe'), images, ranges, instructions, facts):
        flows.append(pe_flow.Flow(game / name, pe, rs, ins, cleanup_facts=cleanup))
    ops = PublisherTables(images, ranges, instructions, flows, ledger, compiler_variants.protection(images[1]))
    if assume_memory_certificate:
        from memory_library_pair import Candidate
        # This report measures the remaining publisher obligations under the
        # live provider certificate, separately from program admissions.
        ops.memory_library_candidate = Candidate.live(root, game, images)
    ops.establish_constants((root / 'Code/BF2/External/zlib-1.2.3/crc32.h').read_text())
    ops.correspondence.load_sources(root, read(directory / 'bodies.csv'))
    ops.census.prepare([(int(r['address'], 16), int(r['server'], 16)) for r in ledger if r['server']])
    ops.correspondence.seed(ops)
    bounds = ops.settle_publisher_tables()
    original = read(directory / 'twin-table-publishers.csv')
    results = {}
    for row in original:
        for imported_key in json.loads(row['candidate_owner_pairs']):
            key = canonical_pair(imported_key, row['image'])
            if key in results:
                continue
            pair = tuple(int(x, 16) for x in key.split('->'))
            ops.begin()
            result = dict(pair=key, proved=False, reason='', witness=None, dependencies=[])
            try:
                ops.target(*pair, 'flow', 0)
                ops.commit()
                result['proved'] = complete_publisher(ops.events, pair)
                result['dependencies'] = ops.events
                if not result['proved']:
                    result['reason'] = 'counterpart identity without complete publisher body'
            except ValueError as error:
                result['reason'] = str(error)
                result['witness'] = ops.refusal_witness
            results[key] = result
    tables = read(directory / 'twin-table-evidence.csv')
    for table in tables:
        ops.begin()
        try:
            ops.prove(('object', 'flow', int(table['address'], 16), int(table['server'], 16)), 0)
        except ValueError:
            pass
    decisions = [dict(route='flow' if r['proved'] else '', basis='flow', reason=r['reason'],
                      dependencies=r['dependencies']) for r in results.values()]
    ops.settle_conflicts(decisions)
    for result, decision in zip(results.values(), decisions):
        if result['proved'] and not decision['route']:
            result.update(proved=False, reason=decision['reason'], dependencies=[])
    for record in bounds:
        if record['result'] == 'equal':
            key = ('object', 'flow', int(record['address'], 16), int(record['server'], 16))
            reason, dependencies = ops.cache[key]
            if reason:
                record.update(result='not established', judgment='', reason=reason, dependencies=[])
            else:
                record['dependencies'] = dependencies
    rows, summary = [], []
    for row in original:
        candidates = [results[canonical_pair(key, row['image'])] for key in json.loads(row['candidate_owner_pairs'])]
        rows.append(dict(row, completed_publisher_pair=any(r['proved'] for r in candidates),
            attempted_pairs=json.dumps(candidates, sort_keys=True, separators=(',', ':')),
            missing='' if any(r['proved'] for r in candidates) else
                    '; '.join(sorted({r['reason'] for r in candidates})) or 'no paired exported owner'))
    for table in tables:
        selected = [r for r in rows if r['address'] == table['address'] and r['server'] == table['server']]
        object_reason = ops.cache.get(('object', 'flow', int(table['address'], 16), int(table['server'], 16)),
                                      ('missing complete table proof', ()))[0]
        descriptions = [json.loads(table[k]) for k in ('client_evidence', 'dedicated_evidence')]
        record = dict(address=table['address'], server=table['server'])
        for name in ('BF2.exe', 'bf2_w32ded.exe'):
            side = [r for r in selected if r['image'] == name]
            label = 'client' if name == 'BF2.exe' else 'dedicated'
            record[label+'_publishers'] = len(side)
            record[label+'_proved'] = sum(r['completed_publisher_pair'] for r in side)
        record['slot_counts'] = ';'.join(str(d['candidate_slot_count']) for d in descriptions)
        record['boundary_evidence'] = ';'.join(d['boundary_basis'] for d in descriptions)
        record['object_proof_refusal'] = object_reason
        # An address publication is not a settled adjacent table. The ordinary
        # object proof must independently establish the complete bound/slots.
        record['settled'] = table_complete([r['completed_publisher_pair'] for r in selected],
                                          not object_reason, not object_reason)
        record['publisher_stops'] = json.dumps(dict(collections.Counter(r['missing'] for r in selected
                                                 if not r['completed_publisher_pair'])), sort_keys=True)
        summary.append(record)
    holdout = [dict(address=r['address'], server=r['server'], image=r['image'], site=r['site'],
                    judgment='pending', evidence=r['attempted_pairs']) for r in rows if r['completed_publisher_pair']]
    bounds = [dict(r, evidence=json.dumps(r['evidence'], sort_keys=True, separators=(',', ':')),
                   dependencies=json.dumps(r['dependencies'], separators=(',', ':'))) for r in bounds]
    dependencies = {}
    pairs = {(int(r['address'], 16), int(r['server'], 16)): r['address'] for r in summary}
    for pair, address in pairs.items():
        roots = [('object', 'flow', *pair)]
        roots += [('callee', 'flow', *tuple(int(x, 16) for x in key.split('->')))
                  for row in rows if row['address'] == address
                  for key in (canonical_pair(k, row['image']) for k in json.loads(row['candidate_owner_pairs']))]
        seen, queue, targets = set(), list(roots), set()
        while queue:
            node = queue.pop()
            if node in seen:
                continue
            seen.add(node)
            if node[0] == 'object' and node[2:4] in pairs and node[2:4] != pair:
                targets.add(pairs[node[2:4]])
            queue.extend(ops.graph.get(node, {}).get('edges', ()))
        dependencies[address] = sorted(targets)
    order, cycles = dependency_order(pairs.values(), dependencies)
    ranks = {address: i for i, address in enumerate(order)}
    summary.sort(key=lambda r: ranks[r['address']])
    for row in summary:
        row.update(table_dependencies=';'.join(dependencies[row['address']]),
                   dependency_order='cyclic or incomplete' if row['address'] in cycles else 'dependencies first')
    outputs = {'table-publisher-pair-audit.csv': csv_text(rows, tuple(rows[0])),
            'table-publisher-pair-summary.csv': csv_text(summary, tuple(summary[0])),
            'table-publisher-bounds.csv': csv_text(bounds, tuple(bounds[0])),
            'table-publisher-bounds-holdout.csv': csv_text([r for r in bounds if r['result'] == 'equal'], tuple(bounds[0])),
            'table-publisher-pair-holdout.csv': csv_text(holdout,
                ('address', 'server', 'image', 'site', 'judgment', 'evidence'))}
    counts = dict(provider_equality_assumed=assume_memory_certificate, admission_policy_enabled=False,
                  publisher_stores=len(rows), proved_stores=sum(r['completed_publisher_pair'] for r in rows),
                  publisher_pairs=len(results), proved_pairs=sum(r['proved'] for r in results.values()),
                  tables=len(summary), settled_tables=sum(r['settled'] for r in summary),
                  adjacent_tables=len(bounds), settled_adjacent_tables=sum(r['result'] == 'equal' for r in bounds),
                  first_failures=dict(sorted(collections.Counter(r['missing'] for r in rows
                      if not r['completed_publisher_pair']).items())), dependency_cycles=cycles)
    outputs['table-publisher-pair-counts.json'] = json.dumps(counts, indent=2)+'\n'
    if assume_memory_certificate:
        outputs = {name.replace('table-publisher-', 'table-publisher-memory-assumed-'): content
                   for name, content in outputs.items()}
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--assume-memory-certificate', action='store_true',
                        help='separate counterfactual report; never publishes admissions or certifies the providers')
    args = parser.parse_args()
    valid = True
    for name, content in generate(ROOT, input_path(None, 'BF2_RETAIL_GAME_DIR'),
                                  assume_memory_certificate=args.assume_memory_certificate).items():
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
