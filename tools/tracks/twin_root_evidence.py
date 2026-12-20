#!/usr/bin/env python3
"""[CHOSEN, not recovered] Inspect refusal roots without changing admissions.

The program images and their exception runtime are inspected read-only. Fresh
objdump instructions, import descriptors, relocation words and existing proof
results are reported separately.
Published vptrs and exported owners are observations, never table bounds or
constructor equivalence. The report deliberately retains incomplete certificates.
"""
import argparse
from bisect import bisect_left, bisect_right
import collections
import hashlib
import json
from pathlib import Path
import re
import subprocess
from types import SimpleNamespace

import client_classify
import compiler_variants
from input_paths import input_path
from pe_data import Evidence
import pe_flow
from pe_ledger import Image
import server_twins
import seh_scope
import cpp_eh_context
from twin_imports import Directory, terminal_pair
from twin_operands import Operands
import twin_proof_report as report
from twin_roots import csv_text

ROOT = Path(__file__).resolve().parents[2]
IMPORTS = ((0x402cd0, 0x402350), (0x402d10, 0x402390),
           (0x402d20, 0x4023a0), (0x402cf0, 0x402370))
FLOWS = ((0x83da7d, 0x756c0e), (0x83daa1, 0x756c32), (0x455000, 0x438ea0),
         (0x402530, 0x401f50), (0x45b570, 0x45b1f0))
TABLES = ((0x87fc60, 0x7837d8), (0x87fc68, 0x7837e0), (0x8ac144, 0x7f6b50),
          (0x8fc7cc, 0x7d6408), (0x91f1c8, 0x801b70), (0x8fc6b0, 0x7e18f8),
          (0x8c333c, 0x7cf330), (0x898790, 0x78cd5c), (0x9490b4, 0x81573c),
          (0x907488, 0x7ef610))
OBJECTS = ((0x9a7428, 0x85d090), (0x8800dc, 0x783b00), (0x99ef80, 0x83bf50),
           (0xa08f60, 0x89ae50), (0x99e348, 0x83b1b0), (0x9ff960, 0x892d58),
           (0x9c2da4, 0x881ee4), (0xa08f58, 0x89ae48), (0xa3a344, 0x8b80a4),
           (0x924638, 0x806af8))
DIFFERENCE_CLASSES = {
    'typed local placement and lifetime': (0x691744, 0x44b950, 0x6b5a20, 0x7396d0, 0x45ae80,
        0x4754b0, 0x475ee0, 0x476910, 0x54ce20, 0x448e20, 0x4491c0, 0x4497c0, 0x44b430, 0x44f440),
    'argument and scratch scheduling': (0x548430, 0x5b6f30, 0x660810, 0x6b7c30, 0x71a2e6,
        0x730cf0, 0x4374b9, 0x43fa65),
    'different memory providers': (0x402cd0, 0x402d10, 0x402d20, 0x402cf0, 0x68ee70, 0x68ee80),
    'jump to successor and block layout': (0x473c60, 0x44ce40, 0x5bdc60, 0x44cf00, 0x44d060),
    'client security cookie': (0x59b340, 0x5a07c0),
    'image-specific gate': (0x403c00, 0x428d87),
    'INC versus ADD-one': (0x5a03a0,),
    'duplicated versus merged cleanup CFG': (0x40fe9c,),
}


def hexes(value):
    return f'0x{value:08X}'


def packed(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'))


def waiters(roots):
    result = collections.defaultdict(set)
    for row in roots:
        key = row['address'], row['server']
        result[key].update(filter(None, row['waiting_rows'].split(';')))
    return {key: values - {key[0]} for key, values in result.items()}


def selected_differences(rows, roots, count=40):
    waiting = waiters(roots)
    return sorted(rows, key=lambda r: (-len(waiting.get((r['address'], r['server']), ())),
                                      r['address'], r['server']))[:count]


def instructions(path):
    with subprocess.Popen(['objdump', '-d', '-M', 'intel', str(path)], stdout=subprocess.PIPE,
                          text=True) as process:
        for line in process.stdout:
            if match := pe_flow.LINE.match(line):
                yield int(match[1], 16), bytes.fromhex(match[2]), ' '.join(match[3].split())
        if process.wait():
            raise ValueError('objdump failed')


class Context:
    def __init__(self, path, ranges, focus, body_proofs):
        self.path, self.pe, self.ranges = path, Image(path), ranges
        self.pe.relocations.sort()
        self.relocations = set(self.pe.relocations)
        self.imports = Directory(self.pe)
        self.flow = pe_flow.Flow(path, self.pe, ranges)
        self.proofs = body_proofs
        spans = sorted((a, a + n, entry) for entry, rs in ranges.items() for a, n in rs)
        self.spans, self.starts = spans, [a for a, _, _ in spans]
        self.prefix_ends = []
        for _, end, _ in spans:
            self.prefix_ends.append(max(end, self.prefix_ends[-1] if self.prefix_ends else 0))
        self.publications, self.references = collections.defaultdict(list), collections.defaultdict(list)
        self.decoded_address_relocations = collections.defaultdict(set)
        self.entries = set(ranges)
        self.direct_entries = set()
        for pc, raw, text in instructions(path):
            if raw[:1] == b'\xe8':
                target = pe_flow.relative(raw, pc)
                self.entries.add(target)
                self.direct_entries.add(target)
            start = bisect_left(self.pe.relocations, pc)
            values = []
            while start < len(self.pe.relocations) and self.pe.relocations[start] + 4 <= pc + len(raw):
                offset = self.pe.relocations[start] - pc
                values.append(int.from_bytes(raw[offset:offset + 4], 'little'))
                start += 1
            literals = {int(value, 16) for value in re.findall(r'\b0x([0-9a-f]+)\b', text)}
            for value in (set(values) | literals) & focus:
                self.references[value].append((pc, text))
            for slot in self.pe.relocations[bisect_left(self.pe.relocations, pc):start]:
                value = self.pe.dword(slot)
                if value in focus:
                    self.decoded_address_relocations[value].add(slot)
            if (raw[:1] == b'\xc7' and pc + len(raw) - 4 in self.relocations and
                    re.fullmatch(r'mov dword ptr \[[^]]+\], 0x[0-9a-f]+', text)):
                value = int.from_bytes(raw[-4:], 'little')
                if self.pe.section(value) == '.rdata' and self.pe.section(self.pe.dword(value)) == '.text':
                    self.publications[value].append((pc, text))
        self.flow.entries.update(self.entries)
        # Relocated references from data can expose address escapes that a
        # scalar instruction census alone would miss.
        self.data_references, self.code_relocations = collections.defaultdict(list), collections.defaultdict(set)
        for slot in self.pe.relocations:
            value = self.pe.dword(slot)
            if value in focus and self.pe.section(slot) == '.text':
                self.code_relocations[value].add(slot)
            if self.pe.section(slot) in ('.rdata', '.data'):
                if value in focus:
                    self.data_references[value].append(hexes(slot))
        ops = SimpleNamespace(images=[self.pe])
        ops.read = lambda side, a, n: Operands.read(ops, side, a, n)
        self.data = Evidence(ops, 0)
        self.data.rtti_tables()

    def owners(self, pc):
        index = bisect_right(self.starts, pc) - 1
        result = set()
        while index >= 0 and self.prefix_ends[index] > pc:
            if pc < self.spans[index][1]:
                result.add(self.spans[index][2])
            index -= 1
        return sorted(result)

    def sites(self, sites):
        result = []
        for pc, text in sites:
            owners = self.owners(pc)
            item = dict(site=hexes(pc), instruction=text,
                        exported_owner=hexes(owners[0]) if len(owners) == 1 else '',
                        exported_owner_candidates=';'.join(map(hexes, owners)))
            item['body_proof_routes'] = sorted({route for owner in owners for route in self.proofs.get(owner, ())})
            result.append(item)
        return result

    def body(self, entry):
        return self.flow.body(entry, 32768)

    def exported_bytes(self, entry):
        spans = self.ranges.get(entry)
        if not spans:
            raise ValueError('no exported body ranges')
        data = b''.join(self.data.read(a, n) for a, n in spans)
        return dict(ranges=[(hexes(a), n) for a, n in spans], size=len(data),
                    sha256=hashlib.sha256(data).hexdigest())

    def import_body(self, entry):
        body = self.body(entry)
        calls = []
        for pc, (raw, text) in sorted(body.instructions.items()):
            slot = pe_flow.import_slot(raw)
            if slot is None:
                continue
            identity = self.imports.identity(slot)
            record = self.imports.slots[slot]
            calls.append(dict(site=hexes(pc), slot=hexes(slot), module=record['module'],
                symbol=identity[1], descriptor=hexes(record['descriptor']),
                lookup_slot=hexes(record['lookup_slot']), delay=record['delay']))
        return body, dict(kind='terminal import thunk' if pe_flow.import_thunk(body) else 'import call wrapper',
            ranges=[(hexes(a), n) for a, n in body.ranges],
            instructions=[(hexes(a), raw.hex(), text) for a, (raw, text) in sorted(body.instructions.items())],
            imports=calls, bound_directory=self.imports.directory(11),
            delay_directory=self.imports.directory(13), iat_directory=self.imports.directory(12))

    def table(self, head):
        try:
            locator, failure = self.data.locator(head), ''
        except ValueError as error:
            locator, failure = None, str(error)
        slots, pc = [], head
        start, size, _, _ = self.pe.extents['.rdata']
        while pc + 4 <= start + size and len(slots) < 2048:
            target = self.data.word(pc)
            if self.pe.section(target) != '.text':
                break
            basis = []
            if target in self.ranges:
                basis.append('exported function entry')
            if target in self.direct_entries:
                basis.append('direct call target')
            if target in self.pe.exports:
                basis.append('PE export')
            if target in self.pe.safe_seh:
                basis.append('SafeSEH handler')
            slots.append(dict(slot=hexes(pc), target=hexes(target), relocated=pc in self.relocations,
                              known_entry=target in self.entries, entry_basis=basis))
            pc += 4
        successors = sorted(a for a in self.publications if head < a < pc)
        candidate_end = successors[0] if successors else pc
        prefix = self.data.word(head - 4)
        boundary = self.data.word(candidate_end)
        inside = [s for s in slots if int(s['slot'], 16) < candidate_end]
        return dict(locator_word=hexes(head - 4), locator_word_relocated=head - 4 in self.relocations,
            locator_word_value=hexes(prefix), locator_word_target_section=self.pe.section(prefix),
            locator=locator, locator_failure=failure, publications=self.sites(self.publications[head]),
            leading_code_run_end=hexes(pc), leading_slots=slots,
            published_heads_inside_run=[hexes(a) for a in successors],
            candidate_end=hexes(candidate_end),
            candidate_slots=inside,
            candidate_slots_are_relocated_entries=all(s['relocated'] and s['known_entry'] for s in inside),
            boundary_word_value=hexes(boundary), boundary_word_relocated=candidate_end in self.relocations,
            boundary_word_target_section=self.pe.section(boundary),
            successor_publications=self.sites(self.publications[candidate_end]),
            boundary_basis=('address stored by adjacent head publishers' if self.publications[candidate_end] else
                            'non-code relocation' if candidate_end in self.relocations else 'non-code word'),
            address_uses=self.sites(self.references[head]),
            code_address_relocations=list(map(hexes, sorted(self.code_relocations[head]))),
            undecoded_code_address_relocations=list(map(hexes, sorted(
                self.code_relocations[head] - self.decoded_address_relocations[head]))),
            data_address_references=self.data_references[head],
            candidate_slot_count=(candidate_end-head)//4,
            missing='independent end separating a full table from a published suffix; complete publisher and slot proofs',
            state='pending: publication is not an independent table-bound certificate')

    def object(self, address):
        code = self.sites(self.references[address])
        for item in code:
            item['scalar_width'] = Operands.memory_width(item['instruction'], address)
        section = self.pe.section(address)
        start, size, _, _ = self.pe.extents[section]
        raw = self.data.read(address, min(32, start + size - address))
        return dict(section=section, prefix_size=len(raw), prefix_sha256=hashlib.sha256(raw).hexdigest(),
            code_references=code, data_references=self.data_references[address],
            address_escapes=[s['site'] for s in code if s['scalar_width'] is None],
            state='pending: typed accesses and initial bytes do not establish a complete object identity and extent')


def generate(root, game):
    directory = root / 'docs/tracks/client'
    roots = report.read(directory / 'twin-roots.csv')
    waiting = waiters(roots)
    tables = [dict(address=hexes(a), server=hexes(b)) for a, b in TABLES]
    proofs = [collections.defaultdict(set), collections.defaultdict(set)]
    paired_proofs = collections.defaultdict(set)
    for row in report.read(directory / 'twin-routes.csv'):
        if row['route']:
            a, b = (int(row[k], 16) for k in ('address', 'server'))
            paired_proofs[a, b].add(row['basis'])
            proofs[0][a].add(row['basis'])
            proofs[1][b].add(row['basis'])
    for row in report.read(directory / 'twin-operand-recheck.csv'):
        if row['reason']:
            continue
        for kind, route, a, b, _ in json.loads(row['dependencies']):
            if kind == 'callee-body':
                paired_proofs[a, b].add(route)
                proofs[0][a].add(route)
                proofs[1][b].add(route)
    contexts = []
    for side, (name, sub) in enumerate((('BF2.exe', 'BF2exe'), ('bf2_w32ded.exe', 'Bf2_w32ded'))):
        path, export = game / name, root / 'out/name-map/exports' / sub
        client_classify.verify_image(path, export, name)
        ranges = client_classify.body_ranges(export / 'effects-ranges.tsv')
        focus = {pair[side] for pair in OBJECTS} | {int(row[('address', 'server')[side]], 16) for row in tables}
        contexts.append(Context(path, ranges, focus, proofs[side]))
    outputs = {}
    rows = []
    for a, b in IMPORTS:
        bodies, descriptions = zip(*(c.import_body(x) for c, x in zip(contexts, (a, b))))
        try:
            terminal_pair([c.imports for c in contexts], bodies)
            refusal = ''
        except ValueError as error:
            refusal = str(error)
        rows.append(dict(address=hexes(a), server=hexes(b), waiting=len(waiting.get((hexes(a), hexes(b)), ())),
            client_evidence=packed(descriptions[0]), dedicated_evidence=packed(descriptions[1]),
            thunk_rule_refusal=refusal,
            current_refusal='different import module or name',
            missing='proved exported implementation including referenced state; memory-library-pair.csv retains the DLL results; owner decision on the disabled provider policy',
            state='refused: provider modules differ; candidate policy disabled'))
    outputs['twin-import-evidence.csv'] = csv_text(rows, tuple(rows[0]))
    rows = []
    flow_notes = report.read(root / 'tools/tracks/fixtures/twin-flow-observations.csv')
    notes = {(r['address'], r['server']): r for r in flow_notes}
    for a, b in FLOWS:
        row = dict(address=hexes(a), server=hexes(b))
        note = notes[row['address'], row['server']]
        row.update({k: v for k, v in note.items() if k not in row})
        for side, (c, entry) in enumerate(zip(contexts, (a, b))):
            try:
                c.body(entry)
                failure = ''
            except ValueError as error:
                failure = str(error)
            row[('client_refusal', 'dedicated_refusal')[side]] = failure
            row[('client_body', 'dedicated_body')[side]] = packed(c.exported_bytes(entry))
            evidence = []
            for start, size in json.loads(note[('client_spans', 'dedicated_spans')[side]]):
                address = int(start, 16)
                span = dict(address=hexes(address), size=size,
                            sha256=hashlib.sha256(c.data.read(address, size)).hexdigest())
                if c.pe.section(address) == '.text':
                    span['instructions'] = [(hexes(pc), raw.hex(), text) for pc, (raw, text) in
                        sorted(pe_flow.decode(c.path, address, size).items())]
                else:
                    span['words'] = [dict(address=hexes(pc), value=hexes(c.data.word(pc)),
                                          relocated=pc in c.relocations)
                                     for pc in range(address, address + size - 3, 4)]
                evidence.append(span)
            row[('client_span_evidence', 'dedicated_span_evidence')[side]] = packed(evidence)
        if a in (0x83da7d, 0x83daa1):
            certificates = seh_scope.paired([c.flow for c in contexts], (a, b))
            for label, certificate in zip(('client', 'dedicated'), certificates):
                row[label + '_context_certificate'] = packed(dict(parent=hexes(certificate.parent.entry),
                    scope=hexes(certificate.scope), filter=hexes(certificate.filter), handler=hexes(certificate.handler),
                    continuation=hexes(certificate.continuation), parent_bytes=certificate.parent.size,
                    owned_ranges=[(hexes(x), n) for x, n in certificate.body.ranges], imports=certificate.imports))
            row['missing_proof'] = ''
            row['certificate_state'] = 'certified: complete owned SEH3 context accepted by operand proof'
        elif a in (0x402530, 0x45b570):
            certificates = cpp_eh_context.paired([c.pe for c in contexts], (a, b))
            owned = [cpp_eh_context.owned_body(c.flow, record)
                     for c, record in zip(contexts, certificates)]
            left, right = [body for body, _ in owned]
            reason = server_twins.compare(dict(address=hex(a), server=hex(b), size=str(left.size)),
                *(c.pe for c in contexts), {a: left.ranges}, {b: right.ranges},
                {pc: raw for pc, (raw, _) in left.instructions.items()},
                {pc: raw for pc, (raw, _) in right.instructions.items()})
            if reason:
                raise ValueError('C++ context certificate differs: ' + reason)
            for label, certificate, (body, continuations) in zip(('client', 'dedicated'), certificates, owned):
                row[label + '_context_certificate'] = packed(dict(certificate,
                    owned_ranges=[(hexes(x), n) for x, n in body.ranges],
                    owned_bytes=body.size, continuations=list(map(hexes, continuations))))
            if a == 0x402530:
                row['certificate_state'] = 'certified: complete 509-byte C++ context accepted by operand proof'
                row['missing_proof'] = ''
            else:
                row['kind'] = 'C++ catch-all allocation cleanup'
                row['certificate_state'] = 'complete 551-byte local C++ context; external operand proof refused'
                row['missing_proof'] = ('Client Memory.dll and dedicated Memory_w32ded.dll: bf_free/bf_malloc '
                    'referenced-state identities remain unproved. The complete paired code, all four null unwind '
                    'actions, two try-map catches, state transitions and shared rethrow suffix are retained. '
                    'A local context certificate does not authorize different provider modules.')
        else:
            row['client_context_certificate'] = row['dedicated_context_certificate'] = ''
            row['certificate_state'] = 'fault bytes equal; full live-local and continuation correspondence unproved'
            row['missing_proof'] = ('Both images: full-width bijection of the live stack objects across the dedicated '
                'GS frame and all paths after a resumable INT3. Observed address-escaped base candidates are '
                'client EBP-40/-24/-5C to dedicated EBP-3C/-20/-60; their full accessed widths, aliasing and '
                'lifetimes are not certified. The one-byte flag moves EBP-1 -> EBP-3D and the delimiter '
                'EBP-8 -> EBP-44. Dedicated alone allocates 60 bytes and stores/checks its cookie at EBP-4 '
                '(438EAF/439060/439066), versus client allocation 5C. Client 00455181 and dedicated 00439029 retain '
                'CC C7 05 00000000 6B300700; neither the null write nor its continuation may be discarded.')
        rows.append(row)
    outputs['twin-flow-evidence.csv'] = csv_text(rows, tuple(rows[0]))
    rows = []
    publishers = []
    ledger = report.read(directory / 'ledger.csv')
    peer_candidates = [collections.defaultdict(set), collections.defaultdict(set)]
    for item in ledger:
        if item['server']:
            a, b = (int(item[k], 16) for k in ('address', 'server'))
            peer_candidates[0][a].add(b)
            peer_candidates[1][b].add(a)
    for table in tables:
        a, b = (int(table[k], 16) for k in ('address', 'server'))
        descriptions = [c.table(x) for c, x in zip(contexts, (a, b))]
        for side, (c, head, description) in enumerate(zip(contexts, (a, b), descriptions)):
            proven = 0
            for site in description['publications']:
                owners = c.owners(int(site['site'], 16))
                paired = {hexes(owner)+'->'+hexes(peer): sorted(paired_proofs.get(
                    (owner, peer) if not side else (peer, owner), ()))
                    for owner in owners for peer in peer_candidates[side].get(owner, ())}
                proven += any(paired.values())
                publishers.append(dict(address=hexes(a), server=hexes(b),
                    image=('BF2.exe', 'bf2_w32ded.exe')[side], head=hexes(head),
                    site=site['site'], instruction=site['instruction'], exported_owner=site['exported_owner'],
                    exported_owner_candidates=site['exported_owner_candidates'],
                    candidate_owner_pairs=packed(paired), pair_proved=bool(any(paired.values()))))
            description['publisher_pair_proof_count'] = proven
            description['publisher_count'] = len(description['publications'])
            description['missing_publisher_pair_proofs'] = [p['site'] for p in publishers
                if p['head'] == hexes(head) and not p['pair_proved']]
        rows.append(dict(address=hexes(a), server=hexes(b), waiting=len(waiting.get((hexes(a), hexes(b)), ())),
            client_evidence=packed(descriptions[0]), dedicated_evidence=packed(descriptions[1]),
            state='pending: no complete paired table-bound certificate'))
    outputs['twin-table-evidence.csv'] = csv_text(rows, tuple(rows[0]))
    outputs['twin-table-publishers.csv'] = csv_text(publishers, tuple(publishers[0]))
    rows, references = [], []
    for a, b in OBJECTS:
        row = dict(address=hexes(a), server=hexes(b))
        for side, (context, address) in enumerate(zip(contexts, (a, b))):
            evidence = context.object(address)
            sites = evidence.pop('code_references')
            evidence['code_reference_count'] = len(sites)
            evidence['scalar_width_counts'] = dict(collections.Counter(str(s['scalar_width']) for s in sites))
            evidence['code_reference_examples'] = sites[:3]
            evidence['address_escape_count'] = len(evidence.pop('address_escapes'))
            for site in sites:
                references.append(dict(address=hexes(a), server=hexes(b),
                    image=('BF2.exe', 'bf2_w32ded.exe')[side], **dict(site,
                    body_proof_routes=';'.join(site['body_proof_routes']))))
            row[('client_evidence', 'dedicated_evidence')[side]] = packed(evidence)
        rows.append(row)
    outputs['twin-object-evidence.csv'] = csv_text(rows, tuple(rows[0]))
    outputs['twin-object-references.csv'] = csv_text(references, tuple(references[0]))
    notes = report.read(root / 'tools/tracks/fixtures/twin-difference-observations.csv')
    differences = {(r['address'], r['server']): r for r in report.read(directory / 'twin-body-differences.csv')}
    selected = [differences.get((r['address'], r['server']), dict(address=r['address'], server=r['server'],
                 classes='incorrect candidate pairing' if r['classification'] == 'c' else 'inspected instruction difference'))
                for r in notes]
    by_pair = {(r['address'], r['server']): r for r in notes}
    if set(by_pair) != {(r['address'], r['server']) for r in selected} or len(notes) != len(selected):
        raise ValueError('difference inspection does not cover exactly the selected population')
    rows = []
    for selected_row in selected:
        key = selected_row['address'], selected_row['server']
        note = by_pair[key]
        bodies = [packed(c.exported_bytes(int(a, 16))) for c, a in zip(contexts, key)]
        if bodies != [note['client_body'], note['dedicated_body']]:
            raise ValueError('difference observation body changed: ' + key[0])
        corrected = ''
        if note['classification'] == 'c':
            entry = int(note['corrected_server'], 16)
            bodies = [contexts[0].body(int(key[0], 16)), contexts[1].body(entry)]
            reason, _ = compiler_variants.compare(*(c.pe for c in contexts), *bodies, {}, None)
            if reason:
                raise ValueError('corrected counterpart code differs: ' + key[0] + ': ' + reason)
            corrected = packed(contexts[1].exported_bytes(entry))
        result = dict(note, corrected_body=corrected,
                      waiting=len(waiting.get(key, ())), classes=selected_row['classes'])
        if 'different providers' in result['state']:
            result['proposed_rule'] = ('Disabled candidate policy: the same decorated import from Memory.dll / '
                'Memory_w32ded.dll requires an equal export certificate in memory-library-pair.csv. '
                'The allocator/free certificates still lack referenced-state identities; wrapper category '
                'initialization is an additional independent obligation.')
            result['state'] = 'refused: different providers; candidate disabled; allocator/free referenced-state proof missing'
        rows.append(result)
    outputs['twin-difference-triage.csv'] = csv_text(rows, tuple(rows[0]))
    classes = {hexes(a): name for name, addresses in DIFFERENCE_CLASSES.items() for a in addresses}
    if set(classes) != {r['address'] for r in notes if r['classification'] == 'b'}:
        raise ValueError('difference class population does not cover all build-difference candidates')
    classified = [dict(address=r['address'], server=r['server'], difference_class=classes[r['address']],
                       observation=r['observation'], required_proof=r['proposed_rule'], must_refuse=r['must_refuse'])
                  for r in rows if r['classification'] == 'b']
    outputs['twin-difference-classes.csv'] = csv_text(classified, tuple(classified[0]))
    outputs['twin-difference-classes.md'] = '\n'.join([
        '# Instruction-difference classes', '',
        'Generated by `python3 tools/tracks/twin_root_evidence.py`. The 39 candidates are hypotheses, '
        'not equivalence admissions. Each row has one primary class; other differences can coexist '
        '(for example provider changes and INC/ADD-one). The incorrect dispatch pairing is excluded.', '',
        '| Primary class | Candidates |', '| --- | ---: |',
        *[f'| {name} | {len(addresses)} |' for name, addresses in DIFFERENCE_CLASSES.items()], '',
        'A typed-local rule would have to establish a bijection of whole objects, including interior '
        'access widths, incoming arguments, escaped pointers, aliases, overlapping lifetimes, normal '
        'and exceptional construction/destruction order, and observable call/return origins. It must '
        'refuse swapped roles, changed widths, partially overlapping objects, input reuse before the '
        'last read and reordered observable or throwing operations.', '',
        'A scheduling rule would have to prove register and flag liveness, the value and width of '
        'each memory access, alias independence, ESP-relative argument origins and every CFG successor. '
        'It must refuse a live scratch clobber, crossed alias write, changed call argument, changed '
        'predicate and INC/ADD-one when the carry flag is subsequently consumed. Equal token shapes '
        'or a small instruction count cannot supply either proof.', '',
        '[Every classified candidate, required proof and refusal control](twin-difference-classes.csv).', ''])
    live = report.read(directory / 'twin-routes.csv')
    baseline = {r['address']: r for r in report.read(root / 'tools/tracks/fixtures/twin-context-baseline.csv')}
    audit = {(r['address'], r['server'], r['route']): r for r in report.read(directory / 'twin-operand-recheck.csv')}
    holdout = []
    holdout_path = directory / 'twin-context-holdout.csv'
    judgments = {r['address']: r['judgment'] for r in report.read(holdout_path)} if holdout_path.exists() else {}
    for row in live:
        if row['route'] and baseline[row['address']]['passed'] != '1':
            decision = audit[row['address'], row['server'], row['basis']]
            kinds = {event[0] for event in json.loads(decision['dependencies'])}
            family = ';'.join(sorted(kinds & {'seh3-context', 'cpp-eh-context'})) or 'complete corrected candidate'
            holdout.append(dict(address=row['address'], server=row['server'], evidence_kind=family,
                                client_evidence=decision['dependencies'], dedicated_evidence=decision['witness'],
                                judgment=judgments.get(row['address'], 'pending')))
    outputs['twin-context-holdout.csv'] = csv_text(holdout, ('address', 'server', 'evidence_kind',
        'client_evidence', 'dedicated_evidence', 'judgment'))
    runtime_path = game / 'MSVCR71.dll'
    runtime = Image(runtime_path)
    runtime_rows = []
    for start, size, fact in (
        (0x7c359b77, 0x36, 'FuncInfo received in EAX and forwarded to exception dispatcher'),
        (0x7c3598b2, 0xc9, 'magic 19930520, maxState +4, nTryBlocks +C consumed'),
        (0x7c358dfe, 0x7b, 'unwind map +8; state entries stride 8; action pointer +4'),
        (0x7c3596af, 0x203, 'try entries stride 20; low/high +0/+4; count +C; handlers +10; handler stride 16'),
        (0x7c35958a, 0x67, 'catch code +C called; nonzero EAX is continuation passed to resume'),
        (0x7c359af3, 0x2b, 'FS chain, ESP and EBP restored before JMP EAX')):
        raw = seh_scope.read(runtime, start, size)
        decoded = pe_flow.decode(runtime_path, start, size)
        if sum(len(code) for code, _ in decoded.values()) != size:
            raise ValueError('incomplete C++ runtime evidence window')
        runtime_rows.append(dict(image='MSVCR71.dll', address=hexes(start), size=size,
            sha256=hashlib.sha256(raw).hexdigest(), fact=fact,
            instructions=packed([(hexes(pc), code.hex(), text) for pc, (code, text) in
                                 sorted(decoded.items())])))
    outputs['twin-exception-runtime.csv'] = csv_text(runtime_rows, tuple(runtime_rows[0]))
    outputs['twin-root-evidence-inputs.json'] = json.dumps(dict(
        image_sha256=[hashlib.sha256(c.pe.data).hexdigest() for c in contexts],
        exception_runtime_sha256=hashlib.sha256(runtime.data).hexdigest(),
        passing=sum(bool(r['route']) for r in live), refusals=sum(not r['route'] for r in live),
        admissions=len(holdout)), indent=2) + '\n'
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    valid = True
    for name, text in generate(args.root, input_path(None, 'BF2_RETAIL_GAME_DIR')).items():
        path = args.root / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != text:
                print('stale: ' + name)
                valid = False
        else:
            path.write_text(text)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
