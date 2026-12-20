#!/usr/bin/env python3
"""[CHOSEN, not recovered] Report twin proof results without admitting any ties.

The baseline freezes cause counts for the original export/flow/compiler-route
populations. Population hashes prevent comparing changing sets. Refusals report
the first failed obligation, not a claim that every other obligation was checked.
Observed differences and unavailable proofs have separate complete row lists.
Object extent artifacts remain missing proofs in both populations. Callee flow
extent differences describe observed comparisons under the named route.
"""
import argparse
import collections
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ROUTES = ('exported-ranges', 'flow', 'compiler-variant-twin')


def read(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def classification(reason):
    if not reason:
        return 'pass'
    cause = reason.removeprefix('callee fallback: ')
    if cause in ('different vtable slot count', 'different read-only object length'):
        return 'missing proof'
    if (cause.startswith(('different ', 'masked bytes or masks differ', 'writable global mapping conflict'))
            or cause == 'callee fallback switch destinations'):
        return 'observed difference'
    return 'missing proof'


def open_callee_callers(sites, passing, bodies):
    """Count existing open function rows; import slots are not body rows."""
    source = {r['address']: r for r in bodies}
    return {r['address'] for r in sites if r['address'] in passing and
            r['evidence'] != 'unproven' and r['client_target'] in source and
            not source[r['client_target']]['body']}


def counterpart_holdout(live, audit, sites):
    """Retain passing root rows and transitive b/c/d witnesses, without judgment."""
    decisions = {(r['address'], r['server'], r['route']): r for r in audit}
    by_owner, details = collections.defaultdict(list), {}
    for site in sites:
        by_owner[site['address'], site['server']].append(site)
        details[site['client_target'], site['dedicated_target'], site['evidence']] = site['detail']
    result = []
    for row in live:
        if not row['route']:
            continue
        decision = decisions[row['address'], row['server'], row['basis']]
        events = json.loads(decision['dependencies'])
        pairs = {(row['address'], row['server'])}
        dependencies = set()
        for kind, _, a, b, _ in events:
            if kind == 'callee-body':
                pairs.add((f'0x{a:08X}', f'0x{b:08X}'))
            if kind.startswith('counterpart-'):
                dependencies.add((kind[-1], f'0x{a:08X}', f'0x{b:08X}'))
        for pair in pairs:
            for site in by_owner[pair]:
                if site['evidence'] in ('b', 'c', 'd'):
                    dependencies.add((site['evidence'], site['client_target'], site['dedicated_target']))
        for rule, a, b in sorted(dependencies):
            result.append(dict(address=row['address'], server=row['server'], route=row['basis'],
                evidence=rule, client_target=a, dedicated_target=b,
                detail=details.get((a, b, rule), ''), judgment='pending'))
    return result


def frozen(root):
    rows = read(root / 'tools/tracks/fixtures/twin-operand-scope.csv')
    rows += [dict(r, basis='exported-ranges') for r in
             read(root / 'tools/tracks/fixtures/twin-export-pass-scope.csv')]
    return {(r['address'], r['server'], r['basis']) for r in rows}


def scoped_candidates(root, live):
    """Keep the frozen address population comparable as source attribution changes."""
    scope = read(root / 'tools/tracks/fixtures/twin-candidate-scope.csv')
    addresses = {r['address'] for r in scope}
    current = {r['address'] for r in live}
    if len(addresses) != len(scope) or len(current) != len(live) or not addresses <= current:
        raise ValueError('incomplete fixed candidate comparison')
    return ([r for r in live if r['address'] in addresses],
            [r for r in live if r['address'] not in addresses])


def generate(root):
    keys = frozen(root)
    audit = read(root / 'docs/tracks/client/twin-operand-recheck.csv')
    current = {(r['address'], r['server'], r['route']): r for r in audit}
    if not keys <= current.keys():
        raise ValueError('incomplete fixed route comparison')
    baseline = read(root / 'tools/tracks/fixtures/twin-proof-baseline.csv')
    causes, rows, totals = [], [], []
    for route in ROUTES:
        selected = [current[k] for k in sorted(keys) if k[2] == route]
        digest = hashlib.sha256('\n'.join(sorted(r['address'] for r in selected)).encode()).hexdigest()
        before = [r for r in baseline if r['route'] == route]
        if (not before or any(r['population_sha256'] != digest for r in before) or
                sum(int(r['count']) for r in before) != len(selected)):
            raise ValueError('stale twin proof baseline: ' + route)
        for stage, counts in (
                ('before', {r['cause']: int(r['count']) for r in before}),
                ('after', collections.Counter(r['reason'] for r in selected))):
            split = collections.Counter()
            for reason, count in sorted(counts.items()):
                status = classification(reason)
                split[status] += count
                causes.append(dict(route=route, stage=stage, status=status,
                                   cause=reason, count=count, population_sha256=digest))
            totals.append((route, stage, len(selected), split['pass'],
                           split['observed difference'], split['missing proof']))
        rows += [dict(scope='fixed route', address=r['address'], server=r['server'], route=route,
                      cause=r['reason'], status=classification(r['reason']), witness=r.get('witness', ''))
                 for r in selected if r['reason']]
    live = read(root / 'docs/tracks/client/twin-routes.csv')
    scoped, additional = scoped_candidates(root, live)
    digest = hashlib.sha256('\n'.join(sorted(r['address'] for r in scoped)).encode()).hexdigest()
    before = [r for r in baseline if r['route'] == 'all live candidates']
    if (not before or any(r['population_sha256'] != digest for r in before) or
            sum(int(r['count']) for r in before) != len(scoped)):
        raise ValueError('stale twin proof baseline: all live candidates')
    previous = collections.Counter()
    for row in before:
        status = classification(row['cause'])
        previous[status] += int(row['count'])
        causes.append(dict(route='all live candidates', stage='before', status=status,
                           cause=row['cause'], count=row['count'], population_sha256=digest))
    totals.append(('all live candidates', 'before', len(scoped), previous['pass'],
                   previous['observed difference'], previous['missing proof']))
    rows += [dict(scope='live candidate', address=r['address'], server=r['server'],
                  route=r['basis'] or 'final refusal', cause=r['reason'], status=classification(r['reason']),
                  witness=current.get((r['address'], r['server'], 'refused'), {}).get('witness', ''))
             for r in live if not r['route']]
    split = collections.Counter(classification(r['reason']) if not r['route'] else 'pass' for r in scoped)
    for reason, count in sorted(collections.Counter(r['reason'] if not r['route'] else '' for r in scoped).items()):
        causes.append(dict(route='all live candidates', stage='after', status=classification(reason),
                           cause=reason, count=count, population_sha256=digest))
    totals.append(('all live candidates', 'after', len(scoped), split['pass'],
                   split['observed difference'], split['missing proof']))
    if additional:
        digest = hashlib.sha256('\n'.join(sorted(r['address'] for r in additional)).encode()).hexdigest()
        split = collections.Counter(classification(r['reason']) if not r['route'] else 'pass' for r in additional)
        for reason, count in sorted(collections.Counter(r['reason'] if not r['route'] else '' for r in additional).items()):
            causes.append(dict(route='additional live candidates', stage='after', status=classification(reason),
                               cause=reason, count=count, population_sha256=digest))
        totals.append(('additional live candidates', 'after', len(additional), split['pass'],
                       split['observed difference'], split['missing proof']))
    body = read(root / 'docs/tracks/client/bodies.csv')
    untied = [r for r in body if not r['body']]
    candidate_keys = {r['address'] for r in live}
    outside = [r for r in untied if r['address'] not in candidate_keys]
    untied_addresses = {r['address'] for r in untied}
    untied_split = collections.Counter(classification(r['reason']) for r in live
                                       if r['address'] in untied_addresses)
    ledger = {r['address']: r for r in read(root / 'docs/tracks/client/ledger.csv')}
    lines = ['# Twin proof accounting', '',
             'Generated by `python3 tools/tracks/twin_proof_report.py`. Diagnostic only; '
             'neither this report nor the pending dependency hold-out admits a source tie.', '',
             'The three before/after populations are fixed original accepted candidates. '
             'The complete candidate scope also retains source-tied rows and original refusals. '
             'Additional candidates are reported separately without changing the frozen baseline. Refusals identify '
             'the first failed obligation; an unavailable proof is not an observed difference. '
             'An observed comparison difference under a named route is not a semantic '
             'non-equivalence judgment. '
             'Object extent artifacts remain missing proof in both states. Callee extents come '
             'from decoded flow; differences under a named route remain observed comparisons.', '',
             '| Route | State | Candidates | Pass | Observed difference | Missing proof |',
             '| --- | --- | --- | --- | --- | --- |']
    lines += ['| ' + ' | '.join('all scoped candidates' if v == 'all live candidates' else str(v)
                               for v in row) + ' |' for row in totals]
    baseline_hashes = {r.get('comparison_sha256', '') for r in baseline}
    if len(baseline_hashes) != 1 or any(len(h) != 64 for h in baseline_hashes):
        raise ValueError('missing baseline comparison provenance')
    lines += ['', 'Baseline comparison input SHA-256: `' + next(iter(baseline_hashes)) + '`.']
    counterpart_path = root / 'tools/tracks/fixtures/counterpart-baseline.csv'
    if counterpart_path.exists():
        prior = read(counterpart_path)
        lines += ['', '## Counterpart rule comparison', '',
                  'The before state required equal callee bodies. The after state requires '
                  'callee correspondence; a callee\'s own body row is independent.', '',
                  '| Route | State | Candidates | Pass | Observed difference | Missing proof |',
                  '| --- | --- | --- | --- | --- | --- |']
        for route in (*ROUTES, 'all live candidates'):
            before = [r for r in prior if r['route'] == route]
            after = [t for t in totals if t[0] == route and t[1] == 'after'][0]
            population = sorted(r['address'] for r in scoped) if route == 'all live candidates' else sorted(k[0] for k in keys if k[2] == route)
            digest = hashlib.sha256('\n'.join(population).encode()).hexdigest()
            if not before or any(r['population_sha256'] != digest for r in before):
                raise ValueError('stale counterpart baseline: ' + route)
            counts = collections.Counter()
            for r in before:
                counts[classification(r['cause'])] += int(r['count'])
            first = (route, 'before', sum(counts.values()), counts['pass'], counts['observed difference'], counts['missing proof'])
            lines += ['| ' + ' | '.join(map(str, t)) + ' |' for t in (first, after)]
        sites = read(root / 'docs/tracks/client/callee-correspondence.csv')
        unique = {}
        order = {r: n for n, r in enumerate(('a', 'b', 'c', 'd', 'unproven'))}
        for r in sites:
            key = tuple(r[k] for k in ('client_site', 'dedicated_site', 'client_target', 'dedicated_target'))
            if key not in unique or order[r['evidence']] < order[unique[key]['evidence']]:
                unique[key] = r
        distribution = collections.Counter(r['evidence'] for r in unique.values())
        passing = {r['address'] for r in live if r['route']}
        open_callees = open_callee_callers(unique.values(), passing, body)
        lines += ['', '| Pairing evidence | Unique aligned sites |', '| --- | --- |',
                  *[f'| {rule} | {distribution[rule]} |' for rule in order], '',
                  f'{len(open_callees)} passing callers have at least one callee whose own row is open. '
                  'This is information, not a refusal.', '',
                  '[Per-site evidence](callee-correspondence.csv) retains route/site addresses, '
                  'the applied rule and exact source/table/caller witnesses. '
                  '[Unjudged root-row hold-out](callee-correspondence-rows-holdout.csv) retains passing '
                  'rows depending on b/c/d, including transitive callee and import witnesses. '
                  '[Site hold-out](callee-correspondence-holdout.csv) retains all b/c/d site pairs.', '',
                  'Rule b joins client `bodies.csv` address to its non-twin body/evidence/file/symbol, '
                  'and dedicated PE address to `class-evidence.json` known(image,address,elf), then '
                  'ELF address to dedicated `ledger.csv` address/status/file/symbol. Each side '
                  'must select one current source definition with identical file, namespace-qualified '
                  'name, complete parameter types and const qualification. Ambiguous overloads '
                  'and namespace-qualified type disagreements abstain. Twin-derived ties, `server-symbol` '
                  'and dedicated-only citations cannot seed client identities. A comment citing both PEs '
                  'is one assertion and cannot rescue a failed body comparison; such a pair must pass '
                  'the complete body proof under a. '
                  'Of the 26 rule-b target pairs, 18 use the `string` heuristic on both sides '
                  '(unique referrers of the same two strings); these are heuristic identities, '
                  'not independent source citations. `name-map` identities from the imported '
                  '`ledger` class cannot seed b. The citation provenance includes the source '
                  'and the header named by `via`, regardless of comment token spelling. '
                  'Rule c uses equal slot counts and tables established by completed caller body '
                  'proofs, or exactly the same import module/name. An import-thunk fallback must be '
                  'a complete terminal jump, optionally after PUSH EBP/MOV EBP,ESP/POP EBP; a CALL '
                  'prefix and differing continuation never suffice. Its table-witness dependencies '
                  'remain part of the cached proof. '
                  'Rule d rests on two distinct source-established callers whose complete body and '
                  'operand proofs have already passed without d. Their aligned external positions '
                  'alone must give a one-to-one target mapping; imported ledger target pairs do not '
                  'supply evidence or uniqueness. The current root and target are excluded as '
                  'witnesses; repeated calls and duplicate source callers count once. Caller '
                  'certificates remain dependencies of a d proof. The current bootstrap requires '
                  'a `callee-body` event, whose completed operand proof already proves every aligned '
                  'callee pair, so d currently supplies no independent admissions.', '']
        lines += ['Rule a compares complete bodies and all outgoing obligations for each pair. '
                  'It does not require a one-to-one address mapping: client folding may share '
                  'one body between identical dedicated copies. Client `0x006D88D0` and dedicated '
                  '`0x00689770`/`0x00689AC0` each contain the same 11-byte zero-three-members body '
                  '(`33c08941048941088901c3`), without relocations or callees.', '',
                  'The console executor result in EAX is unused by `execute()` in both images. '
                  'Client `0x004C456A` and dedicated `0x0045332A` call slot `+0x5C`; the following '
                  'instructions load ESI from `[EBP+8]`, load EDX from `[EDI]`, push ESI, load ECX '
                  'from EDI and call slot `+0x60`. None reads EAX before that call clobbers it. '
                  'The caller then explicitly loads EAX from ESI for its own string result. '
                  'The source void declaration therefore preserves the consumed effects.', '']
    source_recheck = None
    source_path = root / 'tools/tracks/fixtures/callee-source-baseline.csv'
    source_fields = ('address', 'server', 'route', 'client_site', 'dedicated_site',
                     'client_target', 'dedicated_target')
    if source_path.exists():
        site_index = {tuple(r[k] for k in source_fields): r for r in
                      read(root / 'docs/tracks/client/callee-correspondence.csv')}
        live_index = {r['address']: r for r in live}
        body_index = {r['address']: r for r in body}
        source_recheck = []
        for prior in read(source_path):
            site = site_index.get(tuple(prior[k] for k in source_fields), {})
            caller = live_index.get(prior['address'], {})
            source_recheck.append(dict(
                **{k: prior[k] for k in source_fields}, identity_assertion=prior['detail'],
                evidence=site.get('evidence', 'not visited'),
                reason=site.get('reason', ''),
                caller_route=(caller['basis'] or 'refused') if caller else 'outside candidate scope',
                caller_reason=caller.get('reason', ''),
                caller_body=(body_index[prior['address']]['body'] or 'untied')
                            if prior['address'] in body_index else 'unlisted'))
        counts = collections.Counter(r['evidence'] for r in source_recheck)
        lines += ['', '## Source identity recheck', '',
                  f'The {len(source_recheck)} source-identity records identify their exact '
                  'caller, route, instruction and target pair. '
                  '[Every site](callee-source-recheck.csv) retains its asserted identity, '
                  'current evidence and caller disposition. A site not visited by the current proof '
                  'is not a refusal of its target. A refused twin route does not revoke an independent '
                  'source body; the caller body classification is retained separately.', '',
                  '| Current site evidence | Records |', '| --- | ---: |',
                  *[f'| {kind} | {count} |' for kind, count in sorted(counts.items())], '']
    memory_path = root / 'docs/tracks/client/memory-library-pair.csv'
    if memory_path.exists():
        memory = read(memory_path)
        states = collections.Counter(r['result'] for r in memory)
        common = sum(bool(r['client_address']) and bool(r['dedicated_address']) for r in memory)
        lines += ['## Memory providers', '',
                  f'The memory-provider comparison has {common} common named exports: '
                  f'{states["equal"]} equal, {states["differs"]} differing, and '
                  f'{states["not established"]} not established. Export names select comparisons; '
                  'they never certify their bodies or referenced state. '
                  '[Export proofs](memory-library-pair.csv), [complete export inventories](memory-library-exports.csv) '
                  'and [program import-directory records](memory-library-program-imports.csv) retain the evidence. '
                  'With the saved switch off, normal verification requires the same provider module '
                  'and symbol. Enabling the switch builds a live certificate-bound policy; an explicitly '
                  'injected diagnostic candidate cannot publish admission tables.', '']
        if (root / 'docs/tracks/client/memory-library-objects.csv').exists():
            lines += ['The [library object census](memory-library-objects.csv) records every writable '
                      'address, complete local instruction positions, initial bytes and user-proof obligations. '
                      'Interior references participate in object identity. An adjacent object used as a bound '
                      'retains its complete user and initialization proof as an outgoing dependency. '
                      'String widths require a known '
                      'imported C-string argument contract; the fixed debug-string copy consumes exactly '
                      '31 bytes. Returned pointers alone supply no accessed width. Sentinel tables require '
                      'the complete initializer, every count writer and both complete consumer guard '
                      'sequences; all count-user proofs remain outgoing obligations. '
                      '[New export proofs](memory-library-holdout.csv) retain pending judgments.', '']
        certificate_path = root / 'docs/tracks/client/memory-library-certificate.json'
        if certificate_path.exists():
            certificate = json.loads(certificate_path.read_text())
            lines += [f'The [whole-image certificate](memory-library-certificate.json) is '
                      f'**{certificate["result"]}**. It pairs '
                      f'{certificate["relocation_pairs"]} of '
                      f'{sum(certificate["relocation_counts"][0].values())} relocation sites; '
                      'code and writable sites retain section offsets, while read-only sites require '
                      'equal bounded objects and consistent interior mappings. Every unproved extent '
                      'and unpaired site remains explicit. The per-export result is retained as a '
                      'second witness; a partial image certificate grants no additional permission.', '']
            if certificate.get('loader_headers'):
                lines += ['Loader headers, section addresses and sizes, and every directory presence '
                          'are compared. The exact read-only size pair is explicit: the client also retains '
                          'about 330 bytes of unreferenced diagnostic strings and duplicate short literals; '
                          'the dedicated retains a debug record and a longer export module name. '
                          'The debug exception requires no relocated or absolute reference into either '
                          'its directory or record. The certificate records both timestamps and debug-record hashes. '
                          'Indexed pool-size bases share a contiguous 72-byte extent through the sentinel. '
                          'The import rule requires a live equal certificate, equal certificate results '
                          'for its named exports, and all four image hashes matching the saved evidence '
                          'and the loaded images. Per-export witnesses cannot admit names after a failed '
                          'whole-image certificate. '
                          + ('The saved switch is on.' if json.loads((root / 'docs/tracks/client/memory-library-inputs.json').read_text()).get('candidate_enabled') is True
                             else 'The saved switch is off.'), '']
            controls_path = root / 'docs/tracks/client/memory-certificate-controls.csv'
            if controls_path.exists():
                controls = read(controls_path)
                lines += [f'The [provider mutation controls](memory-certificate-controls.csv) record '
                          f'{len(controls)} patched-image comparisons: '
                          f'{sum(r["result"] == "refuse" for r in controls)} refuse; the unused '
                          'type-info word and unreferenced debug bytes remain equal as intended. '
                          'The checked-in byte patches reconstruct each private copy from its attested '
                          'original; no control modifies an original image.', '']
            auxiliary = certificate.get('auxiliary_roots', [])
            if auxiliary:
                lines += [f'The map also checks {len(auxiliary)} detached immutable guard-marker pointer '
                          'initializers. They have no code reader: each pointer word and its complete marker '
                          'object are explicit auxiliary roots, rather than being omitted from the '
                          'relocation census. Loader-directory starts bound the preceding metadata; '
                          'scalar/copy/callback and type-info extents retain their instruction or ABI '
                          'observations in the certificate.', '']
        dry_path = root / 'docs/tracks/client/memory-library-dry-run.json'
        if dry_path.exists():
            dry = json.loads(dry_path.read_text())
            lines += [f'The [candidate dry run](memory-library-dry-run.csv) would release '
                      f'{dry["direct_releases"]} direct and {dry["cascade_releases"]} cascade rows, '
                      f'and changes {dry["changed_first_failures"]} first failures. Admission artifacts '
                      'remain unchanged; this is not an enabled admission rule. '
                      '[Pending release judgments](memory-library-dry-run-holdout.csv) retain every '
                      'newly passing row.', '']
            if dry.get('verification', '').startswith('reused'):
                lines += ['These totals reuse a committed complete program proof. All four image hashes, '
                          'comparison inputs, the candidate implementation and every decision on the complete '
                          'import-identity domain are unchanged. A newly allowed program import refuses reuse '
                          'and requires the full comparison. The result digest binds the reused row table.', '']
        assumed_path = root / 'docs/tracks/client/memory-library-assumed-dry-run.json'
        if assumed_path.exists():
            assumed = json.loads(assumed_path.read_text())
            lines += ['The separate [assumed-provider counterfactual](memory-library-assumed-dry-run.csv) '
                      f'releases {assumed["direct_releases"]} direct and {assumed["cascade_releases"]} '
                      f'cascade rows and changes {assumed["changed_first_failures"]} first failures. '
                      'The provider policy now requires a live equal certificate even for this separate '
                      'report. These counts supply no additional provider evidence and never change admissions.', '']
    if (root / 'docs/tracks/client/twin-flow-evidence.csv').exists():
        lines += ['## Exception and table certificates', '',
                  '[Exception contexts](twin-flow-evidence.csv) retain the SEH parent, sibling filter/handler, '
                  'frame installation/restoration and shared continuation. C++ contexts retain the complete '
                  'normal and catch code, consumed FuncInfo/unwind/try/catch records, and EAX continuation '
                  'through the normal join. [Runtime consumer instructions](twin-exception-runtime.csv) '
                  'document the record strides and catch-return convention. Certificates refuse foreign '
                  'handler ownership, continuations shared with another parent, and unequal unwind fields. '
                  'All outgoing operand obligations still apply; the allocation context refuses the '
                  'memory-provider mismatch, and the resumable trap still lacks a live-object/GS proof.', '',
                  '[Table candidates](twin-table-evidence.csv) retain both proposed bounds, the first word '
                  'after each table and its publisher/locator/relocation evidence. '
                  '[Every table-address publisher](twin-table-publishers.csv) retains its instruction, '
                  'exported owner, candidate peer and completed pair-proof status. A stored address can '
                  'also name a suffix; publication alone supplies neither an independent bound nor a '
                  'proved publisher. No incomplete table certificate admits a body.', '',
                  '[Exception-context hold-out](twin-context-holdout.csv) retains individual judgments.', '']
        if (root / 'docs/tracks/client/table-publisher-pair-summary.csv').exists():
            lines += ['The [publisher pair audit](table-publisher-pair-audit.csv) invokes the complete '
                      'operand proof for every available owner pair. Dedicated-owner input keys are reversed '
                      'to client/dedicated order before comparison. A source counterpart identity without a '
                      'completed publisher body is insufficient. [Per-table results](table-publisher-pair-summary.csv) '
                      'retain every remaining stop; no unsettled adjacent head supplies a table bound.', '']
            if (root / 'docs/tracks/client/table-publisher-bounds.csv').exists():
                lines += ['The [closed publisher certificates](table-publisher-bounds.csv) prove a '
                          'five-table chain from its non-code end. Every store position has a paired '
                          'complete publisher body, every slot has its ordinary proof, and each '
                          'predecessor retains the already settled successor as an outgoing dependency. '
                          '[Pending certificates](table-publisher-bounds-holdout.csv) remain diagnostic; '
                          'they do not change the main admission rules.', '']
        assumed_path = root / 'docs/tracks/client/table-publisher-memory-assumed-pair-counts.json'
        if assumed_path.exists():
            assumed = json.loads(assumed_path.read_text())
            lines += ['The [publisher counterfactual](table-publisher-memory-assumed-pair-summary.csv) '
                      f'assumes memory-provider equality: {assumed["proved_stores"]} of '
                      f'{assumed["publisher_stores"]} publisher stores and {assumed["settled_tables"]} '
                      f'of {assumed["tables"]} scoped tables settle. '
                      'Object dependencies order the tables; unresolved dependency cycles remain explicit. '
                      'The report uses the same live certificate-bound policy and remains separate from admissions.', '']
        if (root / 'docs/tracks/client/local-frame-audit.csv').exists():
            lines += ['The [local-frame audit](local-frame-audit.csv) and '
                      '[instruction census](local-frame-accesses.csv) retain the proposed object roles and '
                      'every explicit stack access for the trap root and fourteen placement differences. '
                      'The trap root includes the null write omitted by the exported ranges. Its mapped '
                      'tokens match, but indirect callback escapes, whole-object widths and lifetimes '
                      'remain unproved. No frame permutation is admitted by these observations.', '']
    order_path = root / 'docs/tracks/client/order-pair-audit.json'
    if order_path.exists():
        order = json.loads(order_path.read_text())
        lines += ['## Imported order candidates', '',
                  f'The [instruction audit](order-pair-audit.csv) compares all {order["candidates"]:,} '
                  'candidates against their recorded dedicated function and its immediate address neighbours. '
                  'Comparisons include boundary neighbours because imported run labels do not establish TU '
                  'boundaries. A unique body shape supplies no operand or source identity. Equal alternatives '
                  'retain their unresolved choice, and incomplete comparisons remain unavailable proof. '
                  'The primary counts use operands-only comparisons; frame-normalized matches are retained '
                  'in separate columns and counts.', '',
                  '| Audit disposition | Candidates |', '| --- | ---: |',
                  *[f'| {state} | {count} |' for state, count in order['counts'].items()], '']
        resolution_path = root / 'docs/tracks/client/order-pair-resolution.json'
        if resolution_path.exists():
            resolution = json.loads(resolution_path.read_text())
            lines += ['The [identity constraints](order-pair-resolution.csv) retain completed caller sites, '
                      'independent source identities, referenced literals and fully compared bounded runs. '
                      'Both unique anchors and every intervening body are required for a positional choice. '
                      '[Alternative candidates](order-pair-alternatives.csv) retain neighbourhood searches '
                      'and corrected pairings. Difference classes and every incomplete comparison stop remain '
                      'per row. All judgments are pending; this report changes no admission or ledger pairing.', '',
                      '| Identity disposition | Candidates |', '| --- | ---: |',
                      *[f'| {state} | {count} |' for state, count in resolution['counts'].items()], '']
    lines += ['', f'Untied: {len(untied):,} ({untied_split["observed difference"]:,} observed, '
              f'{untied_split["missing proof"]:,} missing proof, {len(outside):,} outside the candidate scope); '
              f'scoped refusals: {len(live)-split["pass"]:,} '
              f'({split["observed difference"]:,} observed, {split["missing proof"]:,} missing proof); '
              f'{len(outside):,} outside the twin candidate population.', '',
              '[Refusal roots, waiting rows and top blockers](twin-roots.md) and '
              '[the ordinary source work list](twin-source-work.csv) describe the remaining obligations. '
              '[Instruction/data difference classes](twin-body-differences.md) retain every observed row '
              'and the independent-caller gaps. '
              '[Console registration gaps](console-registration-gaps.md) retain each refused registration '
              'record, supported macro forms and source locators.', '',
              '[Cause counts before and after](twin-proof-causes.csv). '
              '[Every observed-difference row](twin-proof-differences.csv). '
              '[Every row still missing a proof](twin-proof-missing.csv). '
              'Rows can occur once per fixed route and once as a live final refusal. '
              '[Dependency graph and local failure witnesses](twin-proof-graph.csv) identify '
              'the callee/object pair responsible for a propagated refusal.', '',
              'The unjudged [dependency hold-out](twin-operand-holdout.csv) includes all accepted '
              'callee fallbacks, coinductive group members, object comparisons, global mappings '
              'and stack-cleanup dependencies. No new judgment is supplied here. '
              'Graph dependencies use zero in the legacy depth column; it does not claim '
              'a recursive call depth.', '',
              'Rules and executable controls are in `twin_operands.py` and `test_twin_operands.py`: '
              'a bad recursive member or outgoing dependency refuses the entire group; '
              'long acyclic chains memoise without a depth cutoff; missing or wrong exported '
              'callee ranges do not replace decoded flow; strings differing in the last narrow '
              'or wide character and pointer tables with swapped entries refuse; equal strings '
              'with different neighbours pass. Cached proofs recheck global requirements. '
             'Strings occupy the whole reference-bounded object, allowing only zero padding '
              'to the next four-byte alignment. Vtable scans ignore interior slot references '
              'and end at a proved next RTTI locator or a non-code word in both images. '
              'Unknown extents and unequal leading slot counts remain missing proof. Excluding an RTTI locator '
              'requires its relocated COL/TypeDescriptor chain and complete decorated name.', '']
    cascade = read(root / 'docs/tracks/client/twin-callee-cascade.csv')
    lines += ['## Re-proved identity dependencies', '',
              'The fixed [callee scope](../../../tools/tracks/fixtures/twin-callee-scope.csv) '
              'retains previously accepted callers that used a refused or unchecked ledger `same` callee. '
              'Every dependency now requires counterpart evidence; its own body row may remain open. '
              'The route column identifies the body-equality attempt preceding the identity alternatives. '
              'A caller may refuse for another earlier obligation. '
              '[Per-dependency results](twin-callee-cascade.csv) preserve both causes.', '',
              '| Prior callee population | Callers | Caller passes | Caller refusals | Callee route pairs | Proved pairs | Refused pairs |',
              '| --- | --- | --- | --- | --- | --- | --- |']
    for population in ('refused callee', 'outside candidates'):
        group = [r for r in cascade if r['population'] == population]
        roots = {r['address']: r for r in group}
        pairs = {(r['callee'], r['callee_server'], r['checked_route']): r for r in group}
        passes = sum(bool(r['root_route']) for r in roots.values())
        proven = sum(not r['callee_reason'] for r in pairs.values())
        lines += [f'| {population} | {len(roots)} | {passes} | {len(roots)-passes} | '
                  f'{len(pairs)} | {proven} | {len(pairs)-proven} |']
    by_address = {r['address']: r for r in live}
    body_by_address = {r['address']: r for r in body}
    extent_rows = []
    for r in read(root / 'tools/tracks/fixtures/twin-extent-scope.csv'):
        proof, source = by_address[r['address']], body_by_address[r['address']]
        extent_rows.append(dict(r, route=proof['basis'], reason=proof['reason'],
                                source_evidence=source['evidence'], file=source['file']))
    lines += ['', '## Object extent accounting', '',
              'The 52 prior vtable-count and five object-length refusals were extent artifacts. '
              'Those causes are missing proof. Existing direct source ties remain independent of '
              'the twin comparison. [Every extent row](twin-extent-recheck.csv) records which also '
              'passes the tightened comparison.', '',
              '| Prior cause | Functions | Twin passes | Existing source/review ties |', '| --- | --- | --- | --- |']
    for cause in ('different vtable slot count', 'different read-only object length'):
        group = [r for r in extent_rows if r['prior_reason'] == cause]
        lines += [f'| {cause} | {len(group)} | {sum(bool(r["route"]) for r in group)} | '
                  f'{sum(bool(r["source_evidence"]) and r["source_evidence"] not in ("server-twin", "compiler-variant-twin") for r in group)} |']
    strings = read(root / 'docs/tracks/client/twin-string-recheck.csv')
    lines += ['', f'Of the {len(strings)} inherited genuine-string pairs with different neighbours, '
              f'{sum(not r["reason"] for r in strings)} pass the whole-object rule. '
              f'{sum(bool(r["reason"]) for r in strings)} still lack an independent object bound; '
              '[the exact comparisons](twin-string-recheck.csv) retain these missing proofs.', '']
    lines += ['## Final scoped refusal causes', '', '| Cause | State | Functions |', '| --- | --- | --- |']
    lines += [f'| {reason} | {classification(reason)} | {count} |'
              for reason, count in sorted(collections.Counter(r['reason'] for r in live if not r['route']).items())]
    lines += ['', '## Untied rows outside the twin candidates', '',
              '| Address | Ledger kind | Dedicated peer |', '| --- | --- | --- |']
    lines += [f'| {r["address"]} | {ledger[r["address"]]["kind"]} | {ledger[r["address"]]["server"]} |'
              for r in outside]
    lines.append('')
    outputs = {'twin-proof-summary.md': '\n'.join(lines)}
    def csv_text(records, fields):
        import io
        stream = io.StringIO(newline='')
        writer = csv.DictWriter(stream, fields, lineterminator='\n')
        writer.writeheader()
        writer.writerows(records)
        return stream.getvalue()
    outputs['twin-proof-causes.csv'] = csv_text(causes, ('route', 'stage', 'status', 'cause', 'count', 'population_sha256'))
    if source_recheck is not None:
        outputs['callee-source-recheck.csv'] = csv_text(source_recheck, (*source_fields,
            'identity_assertion', 'evidence', 'reason',
            'caller_route', 'caller_reason', 'caller_body'))
    if counterpart_path.exists():
        outputs['callee-correspondence-rows-holdout.csv'] = csv_text(counterpart_holdout(live, audit, sites),
            ('address', 'server', 'route', 'evidence', 'client_target', 'dedicated_target', 'detail', 'judgment'))
    outputs['twin-extent-recheck.csv'] = csv_text(extent_rows,
        ('address', 'server', 'prior_reason', 'route', 'reason', 'source_evidence', 'file'))
    for name, status in (('differences', 'observed difference'), ('missing', 'missing proof')):
        outputs[f'twin-proof-{name}.csv'] = csv_text([r for r in rows if r['status'] == status],
            ('scope', 'address', 'server', 'route', 'cause', 'status', 'witness'))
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
        elif not path.exists() or path.read_text() != text:
            path.write_text(text)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
