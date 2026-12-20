#!/usr/bin/env python3
"""[CHOSEN, not recovered] Explain refused twins; never establish a source tie.

The graph is a graph of recorded refusal certificates, not a complete call graph.
The verifier stops at the first failing obligation. Successful counterpart proofs
are not dependencies on the counterpart's own open body row.
"""
import argparse
import collections
import csv
import io
import json
import re
from pathlib import Path

import twin_proof_report as proof

ROOT = Path(__file__).resolve().parents[2]
# Closed vocabulary. Unknown diagnostics stop report generation rather than
# silently assigning a misleading explanation to a newly introduced refusal.
CAUSES = {
    'body-instructions': ('Instruction comparison differs; semantic equivalence is unproved.',
        'Establish the client source individually, or prove a specific compiler transformation with adversarial controls.',
        'Per-function instruction/source inspection; no automatic equivalence claim.'),
    'body-extent': ('Decoded client/dedicated extents differ.',
        'Inspect complete reachable bodies and distinguish real extra code from extent/decoder artifacts.',
        'Control-flow inspection per pair before ordinary source establishment.'),
    'flow-proof': ('The conservative flow decoder cannot establish a complete body.',
        'Prove the named branch, switch, tail, instruction boundary or non-alignment gap.',
        'Decoder extension plus malformed, overlapping and wrong-target controls; then recheck all consumers.'),
    'stack-address': ('Stack/frame pointer escapes supported slot addressing.',
        'Track the escaping pointer through every use, alias and call without losing stack-cell identity.',
        'Data-flow extension; controls for alias writes, escapes, joins and changed displacements.'),
    'stack-cleanup': ('A call has no proved stack-cleanup contract.',
        'Inspect every reachable return or exact import ABI and propagate the verified cleanup.',
        'Per-callee return proof; mixed RET widths, unknown tails and unknown imports must refuse.'),
    'frame-proof': ('The frame or security-cookie normalization is unproved.',
        'Prove frame establishment and all epilogues/cookie uses.',
        'Normalizer extension with changed saved cells, cookie loads and branch joins as controls.'),
    'vtable-bound': ('A complete independent vtable bound is unavailable.',
        'Supply complete RTTI or another independent table extent in each image.',
        'Per-table binary evidence; truncated, adjacent, unequal and swapped-slot controls stay refusing.'),
    'object-bound': ('An independent complete read-only/indexed object extent is unavailable.',
        'Establish both complete object bounds and every referenced element.',
        'Per-object reference/relocation inspection; prefix-only and unequal-tail controls stay refusing.'),
    'global-size': ('Writable object width is unproved.',
        'Establish allocation/initialization bounds independently of the comparison.',
        'Per-global evidence; adjacent objects and partial writes cannot establish a width.'),
    'global-identity': ('Writable reference identity or independent anchor is unproved.',
        'Establish every reference owner and an independent initializer/neighbour anchor as required.',
        'Per-global and per-owner source work; preserve single-user and circular-identity refusals.'),
    'global-conflict': ('Reference proposals disagree on writable identity.',
        'Resolve the conflicting source/global mappings; do not choose a convenient mapping.',
        'Inspect all proposing owners and their instructions.'),
    'import-difference': ('Import module or decorated symbol differs.',
        'Establish the client-specific operation and its import ABI individually.',
        'Per-import source/instruction inspection; no module-name erasure.'),
    'object-content': ('Read-only object bytes or relocation masks differ.',
        'Establish the client data and its users individually.',
        'Per-object data/source work; changed constant and pointer-tail controls stay refusing.'),
    'not-candidate': ('The callee pair has no scoped twin candidate.',
        'Establish the client function by the ordinary source route or independent counterpart evidence.',
        'Per-function identity and body work; a ledger name alone is insufficient.'),
    'no-counterpart': ('There is no dedicated counterpart.',
        'Establish client source by the ordinary route.', 'Client-only reconstruction.'),
    'unestablished-cycle': ('A terminal refusal cycle has no local proof or established exit.',
        'Establish an independent source identity or finish every local and outgoing obligation.',
        'Inspect every component member; one bad member must continue to refuse the group.'),
    'certificate-missing': ('A recorded dependency has no complete refusal certificate.',
        'Re-run the diagnostic comparison and retain its local witness.',
        'Diagnostic recheck only; never treat an absent record as a pass.'),
    'irregular-extent': ('The entry is an explicitly excluded irregular extent.',
        'Inspect the individual entry and its ownership boundary.', 'Individual binary/source inspection.'),
}


def cause(reason):
    reason = re.sub(r'^unproven callee counterpart 0x[0-9a-f]+->0x[0-9a-f]+: ', '', reason)
    reason = reason.removeprefix('callee fallback: ')
    for prefix in ('different C++ exception context code: ', 'different SEH owning context: '):
        if reason.startswith(prefix):
            return cause(reason.removeprefix(prefix))
    if reason == 'unproved C++ exception metadata role or bound':
        return 'object-bound'
    if reason in (
            'unreadable SEH certificate', 'SEH runtime import identity', 'SEH runtime import relocation',
            'ambiguous SEH scope ownership', 'unrelocated SEH scope entries',
            'SEH sibling belongs to another parent', 'SEH scope does not have one owning parent',
            'SEH parent, filter or shared continuation differs', 'SEH parent frame installation not established',
            'SEH parent frame restoration not established', 'SEH frame relocation differs',
            'incomplete SEH context instructions', 'SEH scope missing in one image',
            'different SEH role or runtime imports', 'exception control census does not match current code',
            'exception control census disassembly failed', 'exception continuation shared by different parents',
            'unproved C++ frame owner', 'unproved C++ frame installation', 'unproved C++ FuncInfo publisher',
            'C++ metadata outside readonly section', 'unproved C++ metadata pointer',
            'unsupported C++ FuncInfo fields', 'invalid C++ unwind state', 'C++ unwind actions require body proofs',
            'invalid C++ try state range', 'typed C++ catch requires type certificate',
            'C++ handler has ambiguous parent ownership', 'C++ catch handler has ambiguous parent ownership',
            'different consumed C++ exception fields', 'incomplete C++ context instructions',
            'invalid C++ context instruction', 'C++ context escaped search budget',
            'overlapping C++ context instructions', 'unproved C++ context tail', 'unbounded C++ context jump',
            'unproved C++ context conditional target', 'C++ context falls into another function',
            'C++ catch lies outside owning normal body', 'unproved C++ catch return continuation',
            'C++ catch continuation is not an owning normal block', 'unproved C++ continuation prefix',
            'C++ continuation prefix has no normal join', 'overlapping C++ normal and catch instructions',
            'unowned C++ context code gap', 'different C++ exception context role',
            'ambiguous C++ exception metadata bound', 'C++ handler shared by different parents'):
        return 'flow-proof'
    if reason.startswith('writable global mapping conflict'):
        return 'global-conflict'
    if reason.startswith('unknown vtable extent') or reason == 'different vtable slot count':
        return 'vtable-bound'
    if reason.startswith('unknown read-only object extent') or reason in (
            'unknown indexed object extent', 'different read-only object length'):
        return 'object-bound'
    if reason == 'unknown writable global size':
        return 'global-size'
    if reason in ('unproved writable global reference identity', 'unanchored single-user writable global',
                  'unestablished writable global reference identities'):
        return 'global-identity'
    if reason in ('different normalized instruction count', 'different normalized instruction or operand',
                  'masked bytes or masks differ', 'different operand instruction count',
                  'different ordered switch destinations', 'callee fallback switch destinations'):
        return 'body-instructions'
    if reason == 'different function extents':
        return 'body-extent'
    if reason in ('stack pointer escapes proved slot addressing', 'frame pointer escapes stack addressing'):
        return 'stack-address'
    if reason == 'stack slot after unknown call cleanup':
        return 'stack-cleanup'
    if reason in ('unestablished frame pointer', 'unproved cookie check load'):
        return 'frame-proof'
    if reason == 'different import module or name':
        return 'import-difference'
    if reason in ('different read-only object bytes', 'different read-only object relocation masks'):
        return 'object-content'
    if reason == 'individual irregular extent':
        return 'irregular-extent'
    if reason in ('non-alignment flow hole', 'unproved switch bound', 'invalid flow instruction',
                  'unproved conditional target', 'overlapping flow instructions', 'invalid switch targets',
                  'unproved external tail target', 'fallthrough into another function',
                  'normalizer did not visit complete flow', 'flow escaped search budget',
                  'reachable size differs from imported ledger', 'incomplete disassembly'):
        return 'flow-proof'
    raise ValueError('unclassified refusal: ' + reason)


def csv_text(rows, fields):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def node(item):
    return item['kind'], item['route'], int(item['address'], 16), int(item['server'], 16)


def terminal_identity(key, reason):
    """Use explicit conflicting data addresses rather than duplicate owner roots."""
    conflict = re.search(r'writable global mapping conflict (0x[\da-fA-F]+)->(0x[\da-fA-F]+)',reason)
    if conflict:
        return 'global',key[1],int(conflict[1],16),int(conflict[2],16)
    return key


def refusal_graph(live, audit, graph, sites=()):
    """Join first-failure witnesses without attributing a callee's body to its caller."""
    facts = {node(r): r for r in graph}
    edges, local = collections.defaultdict(set), {}
    for key, row in facts.items():
        if not row['reason']:
            continue
        if row['local_reason']:
            local[key] = row['local_reason']
        else:
            edges[key].update(tuple(d) for d in json.loads(row['dependencies'])
                              if facts.get(tuple(d), {}).get('reason'))
            witness = json.loads(row['witness'])
            if witness and tuple(witness) != key:
                edges[key].add(tuple(witness))
    decisions = {(r['address'], r['server'], r['route']): r for r in audit}
    starts = {}
    candidates = {}
    for row in live:
        if row['route']:
            continue
        start = ('candidate', 'refused', int(row['address'], 16), int(row['server'], 16))
        starts[start] = row
        candidates[start[2:4]] = start
        decision = decisions[row['address'], row['server'], 'refused']
        witness = json.loads(decision['witness'])
        match = re.match(r'unproven callee counterpart (0x[0-9a-f]+)->(0x[0-9a-f]+): (.*)', row['reason'])
        if match:
            route = witness[1] if witness else 'compiler-variant-twin'
            target = ('callee', route, int(match[1], 16), int(match[2], 16))
            edges[start].add(target)
            if witness and tuple(witness) != target:
                edges[target].add(tuple(witness))
                local.setdefault(tuple(witness), match[3])
            elif target not in local and not edges[target]:
                local[target] = match[3]
        elif witness:
            edges[start].add(tuple(witness))
            local.setdefault(tuple(witness), row['reason'])
        else:
            local[start] = row['reason']
    # Include every recorded unproven aligned call on a refused caller's
    # attempted route, not just its first exception. Passing callers never
    # acquire a dependency on an independently open callee body row.
    for site in sites:
        if site['evidence'] != 'unproven':
            continue
        a,b = int(site['address'],16),int(site['server'],16)
        caller = candidates.get((a,b))
        route = site['route']
        graph_caller = ('callee',route,a,b)
        if caller:
            decision = decisions[site['address'],site['server'],'refused']
            witness = json.loads(decision['witness'])
            if not starts[caller]['reason'].startswith('unproven callee counterpart ') or (witness and witness[1] != route):
                continue
        elif graph_caller in facts and facts[graph_caller]['reason'] and graph_caller not in local:
            caller = graph_caller
        else:
            continue
        target = ('callee',route,int(site['client_target'],16),int(site['dedicated_target'],16))
        edges[caller].add(target)
        if target in local or edges[target]:
            continue
        match = re.match(r'unproven callee counterpart (0x[0-9a-f]+)->(0x[0-9a-f]+): (.*)',site['reason'])
        terminal = ('callee',route,int(match[1],16),int(match[2],16)) if match else target
        if target != terminal:
            edges[target].add(terminal)
        if terminal not in local and not edges[terminal]:
            local[terminal] = match[3] if match else site['reason']
    for key, reason in list(local.items()):
        terminal = terminal_identity(key,reason)
        if terminal != key:
            del local[key]
            edges[key] = {terminal}
            local[terminal] = reason
    # Local failures terminate their certificate even if other, unexamined
    # dependencies were discovered before the failing operand.
    for key in local:
        edges[key].clear()
    return starts, edges, local


def reachable_roots(starts, edges, local):
    """Count unique candidate rows; shared diamonds never multiply a waiter."""
    waits, direct = collections.defaultdict(set), collections.defaultdict(set)
    cycles = {}
    for start in starts:
        seen, todo, reached = set(), [start], set()
        while todo:
            key = todo.pop()
            if key in seen:
                continue
            seen.add(key)
            if key in local:
                reached.add(key)
            else:
                todo.extend(edges[key])
        # Find terminal strongly connected components in the non-local part.
        # A branch ending in an unexplained cycle must not disappear merely
        # because a different branch reaches an ordinary local failure.
        rest = seen - local.keys()
        visited, order = set(), []
        for first in sorted(rest):
            if first in visited:
                continue
            visited.add(first)
            stack = [(first, iter(sorted(edges[first] & rest)))]
            while stack:
                key, children = stack[-1]
                child = next(children, None)
                if child is None:
                    order.append(key)
                    stack.pop()
                elif child not in visited:
                    visited.add(child)
                    stack.append((child, iter(sorted(edges[child] & rest))))
        reverse = collections.defaultdict(set)
        for key in rest:
            for child in edges[key] & rest:
                reverse[child].add(key)
        visited = set()
        for first in reversed(order):
            if first in visited:
                continue
            component, todo = set(), [first]
            visited.add(first)
            while todo:
                key = todo.pop()
                component.add(key)
                for parent in reverse[key] - visited:
                    visited.add(parent)
                    todo.append(parent)
            if any(edges[key] - component for key in component):
                continue
            key = min(component)
            cycle = len(component) > 1 or key in edges[key]
            cycles[key] = 'unestablished-cycle' if cycle else 'certificate-missing'
            reached.add(key)
        for key in reached:
            waits[key].add(start)
            if key in edges[start]:
                direct[key].add(start)
    return waits, direct, cycles


def locators(root):
    bodies = {int(r['address'], 16): r for r in proof.read(root / 'docs/tracks/client/bodies.csv')}
    ledger = {int(r['address'], 16): r for r in proof.read(root / 'docs/tracks/client/ledger.csv')}
    names = {int(r['address'], 16): r for r in proof.read(root / 'docs/tracks/client/names.csv') if r['image'] == 'BF2.exe'}
    dedicated = {int(r['address'], 16): r for r in proof.read(root / 'docs/tracks/bf2/ledger.csv')}
    peers = collections.defaultdict(set)
    for entry in json.loads((root / 'out/name-map/class-evidence.json').read_text())['known']:
        if entry['image'] == 'Bf2_w32ded.exe' and entry['elf'] in dedicated:
            d = dedicated[entry['elf']]
            if d['file']:
                peers[entry['address']].add((d['file'], d['symbol']))
    def locate(a, b):
        body, row, name = bodies.get(a, {}), ledger.get(a, {}), names.get(a, {})
        file = body.get('file') or row.get('file') or name.get('file', '')
        symbol = body.get('symbol') or row.get('symbol') or name.get('symbol', '')
        origin = 'client locator (not a new proof)' if file or symbol else 'not attributed'
        if not file and len(peers[b]) == 1:
            file, peer_symbol = next(iter(peers[b]))
            symbol = symbol or peer_symbol
            origin = 'dedicated source candidate; client placement unproved'
        return file, symbol, origin
    return locate, ledger, bodies


def generate(root):
    directory = root / 'docs/tracks/client'
    live, audit, graph = [proof.read(directory / (name + '.csv')) for name in
                          ('twin-routes', 'twin-operand-recheck', 'twin-proof-graph')]
    sites = proof.read(directory/'callee-correspondence.csv')
    starts, edges, local = refusal_graph(live, audit, graph, sites)
    waits, direct, cycles = reachable_roots(starts, edges, local)
    locate, ledger, bodies = locators(root)
    # Collapse routes of the same terminal obligation; count waiter sets, not
    # the sum of per-route totals.
    groups = {}
    for key, consumers in waits.items():
        reason = local.get(key, cycles.get(key, ''))
        kind, route, a, b = terminal_identity(key,reason)
        classification = cycles[key] if key in cycles else cause(reason)
        group = groups.setdefault((kind if kind != 'candidate' else 'callee', a, b, classification),
                                  dict(waiters=set(), direct=set(), routes=set(), reasons=set()))
        group['waiters'].update(consumers)
        group['direct'].update(direct[key])
        group['routes'].add(route)
        group['reasons'].add(reason)
    roots = []
    cause_waiters = collections.defaultdict(set)
    cause_other_waiters = collections.defaultdict(set)
    scoped = {(int(r['address'],16),int(r['server'],16)) for r in live}
    for (kind, a, b, classification), data in groups.items():
        file, symbol, origin = locate(a, b) if kind == 'callee' else ('', '', 'data operand; see waiting owners')
        source_body = bodies.get(a,{})
        independent = source_body.get('body') and source_body.get('file') and source_body.get('evidence') not in (
            'server-twin','compiler-variant-twin','console-registration','kind-lib')
        source_state = ('upstream source: establish identity/compare the existing implementation' if '/External/' in file else
                        'console source tie: independent counterpart proof pending' if source_body.get('evidence') == 'console-registration' else
                        'existing source tie: inspect the pairing and client behavior' if independent else
                        'source establishment needed') if kind == 'callee' else 'data identity/bounds proof needed'
        others = {s for s in data['waiters'] if s[2:4] != (a, b)}
        immediate = {s for s in data['direct'] if s[2:4] != (a, b)}
        cause_waiters[classification].update(data['waiters'])
        cause_other_waiters[classification].update(others)
        roots.append(dict(address=f'0x{a:08X}', server=f'0x{b:08X}', kind=kind,
            cause=classification, refusal='; '.join(sorted(data['reasons'])),
            direct_waiting=len(immediate), transitive_waiting=len(others),
            affected_rows=len(data['waiters']), own_candidate=int(any(s[2:4] == (a,b) for s in data['waiters'])),
            candidate_pair=int((a,b) in scoped), ledger_pair=int(int(ledger.get(a,{}).get('server','0') or '0',16)==b),
            routes=';'.join(sorted(data['routes'])), file=file, symbol=symbol, locator_basis=origin,
            source_state=source_state,
            waiting_rows=';'.join(f'0x{s[2]:08X}' for s in sorted(data['waiters']))))
    roots.sort(key=lambda r: (-r['affected_rows'], r['address'], r['server'], r['cause']))
    fields = ('address', 'server', 'kind', 'cause', 'refusal', 'direct_waiting', 'transitive_waiting',
              'affected_rows', 'own_candidate', 'candidate_pair', 'ledger_pair', 'routes', 'file', 'symbol', 'locator_basis',
              'source_state', 'waiting_rows')
    outputs = {'twin-roots.csv': csv_text(roots, fields)}
    dependencies = []
    for parent, children in sorted(edges.items()):
        for child in sorted(children):
            dependencies.append(dict(kind=parent[0],route=parent[1],address=f'0x{parent[2]:08X}',server=f'0x{parent[3]:08X}',
                dependency_kind=child[0],dependency_route=child[1],client_dependency=f'0x{child[2]:08X}',dedicated_dependency=f'0x{child[3]:08X}'))
    outputs['twin-root-dependencies.csv'] = csv_text(dependencies,
        ('kind','route','address','server','dependency_kind','dependency_route','client_dependency','dedicated_dependency'))
    work = [r for r in roots if r['kind'] == 'callee' and r['cause'] in ('body-instructions', 'body-extent',
                                                                   'import-difference', 'not-candidate', 'no-counterpart')]
    outputs['twin-source-work.csv'] = csv_text(work, fields)
    exact = collections.defaultdict(list)
    for row in roots:
        for reason in row['refusal'].split('; '):
            exact[row['cause'],reason].append(row)
    exact_rows = []
    for (classification,reason), selected in sorted(exact.items()):
        affected, waiting = set(), set()
        for row in selected:
            addresses = set(row['waiting_rows'].split(';'))
            affected.update(addresses)
            waiting.update(addresses-{row['address']})
        exact_rows.append(dict(cause=classification,refusal=reason,roots=len(selected),
            waiting_rows=len(waiting),affected_rows=len(affected),next_proof=CAUSES[classification][1],
            cost_and_controls=CAUSES[classification][2],
            examples=';'.join(r['address']+'/'+r['server'] for r in selected[:3])))
    outputs['twin-root-causes.csv'] = csv_text(exact_rows,
        ('cause','refusal','roots','waiting_rows','affected_rows','next_proof','cost_and_controls','examples'))
    lines = ['# Twin refusal roots', '',
        'Generated by `python3 tools/tracks/twin_roots.py`. Diagnostic only; no admission rule changes.', '',
        f'{len(live):,} candidates; {len(starts):,} refusals; {len(roots):,} terminal obligations. '
        'This joins recorded first-failure certificates with every recorded unproven aligned call '
        'on the refused caller route. It is not an exhaustive call graph. '
        'The verifier may discover another failure after a root is settled. Successful counterpart '
        'evidence does not depend on proving the callee body equal.', '',
        '`direct_waiting` counts distinct refused candidate rows immediately depending on the root; '
        '`transitive_waiting` counts distinct rows reaching it, including direct waiters. Both exclude '
        'the root function itself. `affected_rows` includes its own refused candidate when present. '
        'Route duplicates and graph diamonds are deduplicated. Data roots retain data addresses; '
        '`waiting_rows` names their function owners. Source locators are suggestions, not source ties. '
        '[Recorded dependencies](twin-root-dependencies.csv) retain intermediate nodes. '
        '`candidate_pair` identifies roots inside the scoped twin population; `ledger_pair` identifies '
        'the imported address pairing without treating that pairing as proof.', '',
        '| Cause | Roots | Distinct waiting rows | Distinct affected rows | Sum of root waiting rows |',
        '| --- | ---: | ---: | ---: | ---: |']
    for classification in CAUSES:
        selected = [r for r in roots if r['cause'] == classification]
        lines.append(f'| {classification} | {len(selected)} | {len(cause_other_waiters[classification])} | '
                     f'{len(cause_waiters[classification])} | {sum(r["transitive_waiting"] for r in selected)} |')
    lines += ['', 'Counts across causes may overlap because a certificate can contain multiple failed dependencies.', '',
              f'{sum(r["kind"] == "callee" and not r["candidate_pair"] for r in roots)} function roots are outside '
              'the scoped twin candidate population. They retain their actual local refusal cause; being '
              'outside the population does not prevent independent counterpart evidence. No scoped '
              'candidate lacks a dedicated peer, by construction.', '',
              '## Cause vocabulary and remaining proof', '']
    for classification, (meaning, settlement, cost) in CAUSES.items():
        examples = [r['address'] + '/' + r['server'] + ' (' + r['refusal'] + ')' for r in roots if r['cause'] == classification][:3]
        lines += [f'### {classification}', '', meaning + ' ' + settlement + ' Cost: ' + cost, '',
                  'Examples: ' + ('; '.join(examples) if examples else 'none in the recorded refusal graph') + '.', '']
    lines += ['## Exact refusal diagnostics', '',
        '[Every exact diagnostic, settlement, cost and controls](twin-root-causes.csv) is retained. '
        'Examples list three roots, or all roots when fewer than three exist. Missing independent '
        'evidence is settled by evidence, not by weakening its identity/bounds rule.', '',
        '| Diagnostic | Category | Roots | Waiting rows | Examples |', '| --- | --- | ---: | ---: | --- |']
    lines += [f'| {r["refusal"]} | {r["cause"]} | {r["roots"]} | {r["waiting_rows"]} | {r["examples"]} |'
              for r in exact_rows]
    lines += ['## Largest blockers', '', '| Client | Dedicated | Kind / cause | Direct | Transitive | File / symbol |',
              '| --- | --- | --- | ---: | ---: | --- |']
    lines += [f'| {r["address"]} | {r["server"]} | {r["kind"]} / {r["cause"]} | {r["direct_waiting"]} | '
              f'{r["transitive_waiting"]} | {r["file"]} {r["symbol"].replace("|", "&#124;")} |' for r in roots[:50]]
    lines += ['', '## Ordinary source establishment work', '',
              '[Every body/extent/import root](twin-source-work.csv) needs individual inspection. '
              'A normalized or extent difference alone does not prove a client/dedicated source switch. '
              'No function is declared semantically different merely because the verifier refuses it. '
              'Dedicated-only locators retain their unproved-client-placement label. '
              '`source_state` separates missing source establishment, an existing source tie needing '
              'pairing/behavior inspection, and third-party source identity work. Use the available '
              'upstream source for third-party code; do not reconstruct another library body.', '',
              '| Source locator | Root obligations |', '| --- | ---: |']
    lines += [f'| {file or "not attributed"} | {count} |' for file, count in
              sorted(collections.Counter(r['file'] for r in work).items(), key=lambda x: (-x[1], x[0]))]
    lines += ['', 'No twin admission extension is implemented. The proposals above need complete evidence '
              'and negative controls before implementation; existing string, table, global, initialization '
              'and counterpart rules stay unchanged.', '']
    outputs['twin-roots.md'] = '\n'.join(lines)
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    valid = True
    for name, text in generate(args.root).items():
        path = args.root / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != text:
                print('stale: ' + str(path))
                valid = False
        else:
            path.write_text(text)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
