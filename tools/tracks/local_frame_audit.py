#!/usr/bin/env python3
"""[CHOSEN, not recovered] Record stack roles without admitting frame permutations.

Matching local tokens is diagnostic. Unknown object widths, escaping pointers,
indirect consumers and lifetimes still prevent a whole-object equivalence proof.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re

import client_classify
import compiler_variants
from input_paths import input_path
from pe_ledger import Image
import pe_flow
from twin_root_evidence import DIFFERENCE_CLASSES
from twin_roots import csv_text

ROOT = Path(__file__).resolve().parents[2]
ROOT_PAIR = (0x455000, 0x438ea0)
# [INFERRED] EBP-relative proposed objects. String widths follow the 0x1C member stride
# and common imported basic_string contracts; an indirect escape is NOT proved
# safe by these bounds. This table never supplies an admission.
LAYOUTS = (
    ((-0x5c, 28, 'message string temporary'), (-0x40, 28, 'file name string'),
     (-0x24, 28, 'module name string'), (-8, 1, 'delimiter byte'), (-1, 1, 'force-abort flag')),
    ((-0x60, 28, 'message string temporary'), (-0x44, 1, 'delimiter byte'),
     (-0x3d, 1, 'force-abort flag'), (-0x3c, 28, 'file name string'),
     (-0x20, 28, 'module name string'), (-4, 4, 'security cookie')))


def checked_layout(layout):
    roles, cells = set(), set()
    for offset, width, role in layout:
        if width <= 0 or role in roles or cells.intersection(range(offset, offset+width)):
            raise ValueError('overlapping or ambiguous local objects')
        roles.add(role)
        cells.update(range(offset, offset+width))
    return {role: width for _, width, role in layout if role != 'security cookie'}


def role_tokens(tokens, layout, cookie=False):
    checked_layout(layout)
    def substitute(match):
        cell = int(match[1])
        # The existing normalizer removes EBP and the cookie from its cell
        # coordinates. Restore the physical EBP displacement for this census.
        physical = cell-4 if cookie and cell < 0 else cell
        candidates = [(offset, width, role) for offset, width, role in layout
                      if role != 'security cookie' and offset <= physical < offset+width]
        if len(candidates) != 1:
            raise ValueError('stack access has no whole-object role')
        offset, _, role = candidates[0]
        return '[local:'+role+f'+{physical-offset}]'
    result = []
    for token in tokens:
        if isinstance(token, tuple) and token[1] == 'direct':
            result.append(token[:2])  # Diagnostic: target proof remains pending.
        elif isinstance(token, str):
            result.append(re.sub(r'\[stack([+-]\d+)\]', substitute, token))
        else:
            result.append(token)
    return result


def generate(root, game):
    directory = root / 'docs/tracks/client'
    with (directory / 'ledger.csv').open(newline='') as stream:
        ledger = {int(r['address'], 16): r for r in csv.DictReader(stream)}
    contexts = []
    for name, sub in (('BF2.exe', 'BF2exe'), ('bf2_w32ded.exe', 'Bf2_w32ded')):
        path, export = game / name, root / 'out/name-map/exports' / sub
        client_classify.verify_image(path, export, name)
        pe = Image(path)
        pe.relocations.sort()
        contexts.append((path, pe, client_classify.body_ranges(export / 'effects-ranges.tsv')))
    rows, slot_rows = [], []
    for a in (ROOT_PAIR[0], *DIFFERENCE_CLASSES['typed local placement and lifetime']):
        b = int(ledger[a]['server'], 16)
        pair = (a, b)
        bodies = []
        record = dict(address=f'0x{a:08X}', server=f'0x{b:08X}', mapped_tokens_equal='',
            whole_object_proof=False, missing='whole-object widths, aliases, escapes and path-sensitive lifetime proof')
        for side, ((path, pe, ranges), entry) in enumerate(zip(contexts, pair)):
            spans = list(ranges[entry])
            if pair == ROOT_PAIR:
                fault = (0x455182, 0x43902a)[side]
                code = bytes.fromhex('c705000000006b300700')
                if (len(spans) != 2 or spans[0][0]+spans[0][1] != fault or
                        spans[1][0] != fault+len(code) or
                        bytes(pe.data[pe.off(fault):pe.off(fault)+len(code)]) != code):
                    raise ValueError('resumable trap continuation or null write changed')
                # The exported ranges omit this executable fault instruction.
                # Keep it between INT3 and cleanup, in its original order.
                spans = [(entry, sum(size for _, size in spans)+len(code))]
            instructions = {}
            for start, size in spans:
                decoded = pe_flow.decode(path, start, size)
                pc = start
                while pc < start+size:
                    if pc not in decoded or pc+len(decoded[pc][0]) > start+size:
                        raise ValueError('incomplete frame instruction range')
                    raw, text = decoded[pc]
                    if bytes(pe.data[pe.off(pc):pe.off(pc)+len(raw)]) != raw:
                        raise ValueError('frame instruction bytes changed')
                    instructions[pc] = raw, text
                    pc += len(raw)
            body = pe_flow.Body(entry, instructions, spans, [], [])
            bodies.append(body)
            label = ('client', 'dedicated')[side]
            record[label+'_ranges'] = json.dumps(spans)
            record[label+'_sha256'] = hashlib.sha256(b''.join(
                pe.data[pe.off(start):pe.off(start)+size] for start, size in spans)).hexdigest()
            for pc, (raw, text) in sorted(instructions.items()):
                for match in re.finditer(r'\[(ebp|esp)([^]]*)\]', text):
                    suffix = match[2]
                    displacement = re.fullmatch(r'(?: ([+-]) (0x[0-9a-f]+))?', suffix)
                    offset = (int(displacement[2], 16)*(1 if displacement[1] == '+' else -1)
                              if displacement and displacement[2] else 0 if displacement else None)
                    width_match = re.search(r'(byte|word|dword|qword|tbyte|xmmword) ptr ', text)
                    width = {'byte': 1, 'word': 2, 'dword': 4, 'qword': 8, 'tbyte': 10, 'xmmword': 16}.get(
                        width_match[1] if width_match and not text.startswith('lea ') else '')
                    role = ''
                    if pair == ROOT_PAIR and match[1] == 'ebp' and offset is not None:
                        role = next((role for start, size, role in LAYOUTS[side] if start <= offset < start+size), '')
                    slot_rows.append(dict(address=record['address'], server=record['server'], image=path.name,
                        site=f'0x{pc:08X}', bytes=raw.hex(), instruction=text, base=match[1],
                        displacement=offset if offset is not None else '', accessed_width=width or '',
                        proposed_role=role, address_materialized=text.startswith('lea '),
                        state='observed access; object/escape contract pending'))
        if pair == ROOT_PAIR:
            if checked_layout(LAYOUTS[0]) != checked_layout(LAYOUTS[1]):
                raise ValueError('different proposed whole-object roles or widths')
            normalized = []
            for side, (body, (_, pe, _)) in enumerate(zip(bodies, contexts)):
                tokens, _ = compiler_variants.normalized(pe, body,
                    compiler_variants.protection(pe) if side else None)
                normalized.append(role_tokens(tokens, LAYOUTS[side], cookie=bool(side)))
            record['mapped_tokens_equal'] = normalized[0] == normalized[1]
            record['missing'] = ('String widths are inferred from the member stride and imported operations. '
                'Indirect callback 455145/438FED receives the module, file name and message string addresses. '
                'Retention, address comparisons and accessed widths of every callback target are unproved. '
                'Direct callee, global and lifetime obligations also remain. Equal mapped tokens alone cannot admit the root.')
            record['client_layout'] = json.dumps(LAYOUTS[0])
            record['dedicated_layout'] = json.dumps(LAYOUTS[1])
            record['client_other_cells'] = json.dumps(((-7, 6, 'padding; no direct access'),
                (-0x60, 4, 'saved ebx'), (-0x64, 4, 'saved esi'), (-0x68, 4, 'saved edi'),
                (0, 4, 'saved ebp'), (4, 4, 'return address')))
            record['dedicated_other_cells'] = json.dumps(((-0x43, 6, 'padding; no direct access'),
                (-0x64, 4, 'saved ebx'), (-0x68, 4, 'saved esi'), (-0x6c, 4, 'saved edi'),
                (0, 4, 'saved ebp'), (4, 4, 'return address')))
        else:
            record['client_layout'] = record['dedicated_layout'] = 'not established'
            record['client_other_cells'] = record['dedicated_other_cells'] = 'not established'
        for side, body in enumerate(bodies):
            record[('client', 'dedicated')[side]+'_push_pop_events'] = json.dumps([
                (f'0x{pc:08X}', text) for pc, (_, text) in sorted(body.instructions.items())
                if text.startswith(('push ', 'pop ', 'ret', 'sub esp,', 'add esp,', 'mov esp,', 'leave'))])
        rows.append(record)
    return {'local-frame-audit.csv': csv_text(rows, tuple(rows[0])),
            'local-frame-accesses.csv': csv_text(slot_rows, tuple(slot_rows[0]))}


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
