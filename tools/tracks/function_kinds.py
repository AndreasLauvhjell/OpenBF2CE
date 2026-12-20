#!/usr/bin/env python3
"""[CHOSEN, not recovered] Audit untied PE functions by compiler/library shape.

This is a classification audit, not a source identity propagator. Both original
PEs must independently pass the rule. Imported sizes, exported AddressSets and
the contiguous inspection span are distinct. No range enters server_twins.
Residual rows are explicitly unresolved: failure to recognize a template does
not prove that somebody wrote an engine function.

Private disassembly and literals stay in the caller's existing --scratch folder.
Public tables contain addresses, hashes, structural evidence and source hints.
No classification is published into client_bodies until its fixed-seed hold-out
has been reviewed. A changed population invalidates that review.
"""
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import random
import re
import subprocess

import client_classify as cc
import console_bindings as console
import twin_account
from input_paths import require_input

ROOT = Path(__file__).resolve().parents[2]
SEED = 17831
CLASSES = {1: 'Exception-handling code', 2: 'Destructor shape candidates',
           3: 'Standard-library template instantiations', 4: 'Other library code',
           5: 'Engine hand list (includes unresolved candidates)'}
IMAGES = (('BF2.exe', 'BF2exe', 'address'),
          ('Bf2_w32ded.exe', 'Bf2_w32ded', 'server'))
TABLE = 'docs/tracks/client/function-kinds.csv'
REVIEWS = 'tools/tracks/fixtures/function-kind-holdout.csv'
SCOPE = 'tools/tracks/fixtures/function-kind-scope.csv'
DESTRUCTORS = 'tools/tracks/fixtures/destructor-callees.csv'
DESTRUCTOR_BODIES = 'tools/tracks/fixtures/destructor-bodies.csv'
FIELDS = ('address', 'server', 'kind', 'size', 'class', 'rule', 'review',
          'description', 'client_end', 'dedicated_end', 'client_sha256',
          'dedicated_sha256', 'client_evidence', 'dedicated_evidence',
        'area', 'callers', 'class_tables', 'literal_references',
          'candidate_file', 'candidate_symbol', 'this_class', 'destructor_form')
REVIEW_FIELDS = ('population', 'seed', 'class', 'address', 'server', 'rule', 'verdict', 'evidence')
INPUTS = 'docs/tracks/client/function-kind-inputs.json'


def read(path, delimiter=','):
    with Path(path).open(newline='') as stream:
        return list(csv.DictReader(stream, delimiter=delimiter))


def csv_text(rows, fields):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def hx(address):
    return console.hx(address)


class AuditImage:
    def __init__(self, root, game, image, folder, scope, key, scratch):
        self.image = image
        self.pe = cc.Image(game / image)
        export = root / 'out/name-map/exports' / folder
        cc.verify_image(game / image, export, image)
        self.funcs = console.instructions(export / 'console-instructions.tsv')
        self.ranges = cc.body_ranges(export / 'effects-ranges.tsv')
        self.references = collections.defaultdict(list)
        for row in cc.rows(export / 'effects-refs.tsv'):
            source = console.number(row['from'])
            if source is None:
                continue
            self.references[int(row['function'], 16)].append(
                (int(row['target'], 16), source))
        self.tables = collections.defaultdict(list)
        for row in cc.rows(export / 'class-tables.tsv'):
            self.tables[int(row['target'], 16)].append((int(row['table'], 16), int(row['slot'])))
        self.destructors = {}
        if (root / DESTRUCTORS).exists():
            for row in read(root / DESTRUCTORS):
                if row['image'] != image:
                    continue
                first, end = int(row['address'], 16), int(row['end'], 16)
                off = self.pe.off(first)
                if off is None or digest(self.pe.data[off:off + end - first]) != row['sha256']:
                    raise ValueError('destructor callee bytes changed: ' + row['address'])
                self.destructors[first] = row
        spans = {int(row[key], 16): max([int(row[key], 16) + int(row['size']),
                 *(a + n for a, n in self.ranges.get(int(row[key], 16), ()))]) for row in scope}
        listing = scratch / (folder + '-function-kinds.disassembly')
        with listing.open('w') as stream:
            subprocess.run(['objdump', '-d', '-M', 'intel', str(game / image)],
                           stdout=stream, check=True)
        decoded = twin_account.instructions(listing, spans)
        self.records, self.error_cache = {}, {}
        for entry, end in sorted(spans.items()):
            # Walk instruction boundaries, excluding overlapping alternate decodes.
            if not twin_account.complete_range(decoded, entry, end - entry):
                decoded.update(twin_account.focused_decode(game / image, entry, end - entry))
            cursor, instructions = entry, []
            while cursor < end and cursor in decoded:
                raw, text = decoded[cursor]
                instructions.append((cursor, raw, re.sub(r' <[^>]*>', '', text)))
                cursor += len(raw)
            # Some primary exports stop immediately before RET after POP EBP.
            # Inspect that one original instruction explicitly; never infer a
            # next-entry boundary or change an exported body/range.
            extension = 0
            if cursor == end and instructions and instructions[-1][2] == 'pop ebp':
                off = self.pe.off(end)
                tail = self.pe.data[off:off + 3] if off is not None else b''
                if tail and tail[0] in (0xc2, 0xc3):
                    extension = 3 if tail[0] == 0xc2 else 1
                    instructions.append((end, tail[:extension],
                        'ret ' + hex(int.from_bytes(tail[1:3], 'little')) if extension == 3 else 'ret'))
                    end += extension
            off = self.pe.off(entry)
            raw = self.pe.data[off:off + end - entry]
            complete = b''.join(code for _, code, _ in instructions) == raw
            literals = []
            for address, _, text in instructions:
                for value in re.findall(r'0x[0-9a-f]+', text):
                    target = int(value, 16)
                    if self.pe.section(target) in ('.rdata', '.data'):
                        string = self.pe.cstr(target, 512)
                        if string and len(string) >= 5 and all(32 <= ord(ch) < 127 for ch in string):
                            literals.append((address, target, string))
            self.records[entry] = dict(instructions=instructions, complete=complete,
                end=end, extension=extension, sha256=digest(raw), literals=literals)

    def target(self, text):
        match = re.fullmatch(r'(?:call|jmp) (0x[0-9a-f]+)', text)
        if match:
            address = int(match[1], 16)
            ins = console.Insn(0, 'CALL', (hex(address),))
            return cc.import_target(ins, self.pe, self.funcs) or address
        match = re.fullmatch(r'(?:call|jmp) dword ptr \[(0x[0-9a-f]+)\]', text)
        return self.pe.imports.get(int(match[1], 16), '') if match else ''

    def shape(self, entry):
        instructions = self.records[entry]['instructions']
        labels = {a: n for n, (a, _, _) in enumerate(instructions)}
        result = []
        for _, _, text in instructions:
            target = self.target(text)
            if text.startswith('call ') and target:
                text = 'call ' + ('self' if target == entry else 'callee' if isinstance(target, int) else target)
            elif re.match(r'j\w+ 0x', text):
                text = re.sub(r'0x[0-9a-f]+', lambda m: '@' + str(labels.get(int(m[0], 16), 'outside')), text)
            text = re.sub(r'0x[0-9a-f]+', lambda m: 'ADDR' if self.pe.section(int(m[0], 16)) else m[0], text)
            result.append(text)
        return tuple(result)

    def length_errors(self, entry):
        """Recognize the complete MSVC _Xlen exception-construction helper."""
        if entry not in self.error_cache:
            values = []
            instructions = self.funcs.get(entry, ())
            calls = [cc.import_target(i, self.pe, self.funcs).split('!')[-1]
                     for i in instructions if i.mnemonic == 'CALL']
            expected = ['??0?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@QAE@PBD@Z',
                        '??0exception@@QAE@XZ',
                        '??0?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@QAE@ABV01@@Z',
                        '_CxxThrowException']
            prefix = [(i.mnemonic, i.ops) for i in instructions[:3]]
            framed = len(instructions) == 18 and prefix == [
                ('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP')), ('SUB', ('ESP', '0x44'))]
            # BF2.exe 0x4F75F0 omits EBP; its same four imported operations
            # construct the same length_error in the 0x44-byte stack buffer.
            frameless = len(instructions) == 16 and prefix[:1] == [('SUB', ('ESP', '0x44'))]
            if (not (framed or frameless) or calls != expected
                    or instructions[-1].mnemonic != 'CALL'):
                self.error_cache[entry] = values
                return values
            for ins in instructions:
                if ins.mnemonic == 'PUSH' and len(ins.ops) == 1:
                    address = console.number(ins.ops[0])
                    if address and self.pe.section(address) in ('.rdata', '.data'):
                        value = self.pe.cstr(address, 128)
                        off = self.pe.off(ins.address)
                        if (self.pe.data[off:off + 5] == b'\x68' + address.to_bytes(4, 'little')
                                and value in ('vector<T> too long', 'list<T> too long', 'deque<T> too long')):
                            values.append(value)
            self.error_cache[entry] = values
        return self.error_cache[entry]


def destruction_only(image, instructions, receiver, seen=(), landings=None):
    """Accept only proved member/base destruction; unknown callees fail closed.

    A delete-flag suffix says nothing about the preceding body. In particular,
    releasing a raw pointer or calling an OS API is written destructor logic.
    """
    ecx_offset = 0
    base_calls = 0
    calls = []
    tables = {table for entries in image.tables.values() for table, _ in entries}
    required_zeroes = set()
    stores = set()
    aliases = {receiver: 0}
    cursor = 0
    while cursor < len(instructions):
        address, _, text = instructions[cursor]
        # Exact MSVC vector<T>::_Tidy for trivially destructible T. The three
        # pointer resets may follow a flag TEST (removed by the caller), but
        # every one is still checked below. A lone free is never sufficient.
        load = re.fullmatch(r'mov eax, dword ptr \[' + receiver + r' \+ (0x[0-9a-f]+)\]', text)
        block = instructions[cursor:cursor + 7]
        if load and len(block) == 7:
            parts = [t for _, _, t in block]
            jump = re.fullmatch(r'je (0x[0-9a-f]+)', parts[2])
            free = image.target(parts[4])
            if (parts[1] == 'test eax, eax' and jump and parts[3] == 'push eax'
                    and isinstance(free, str) and '?bf_free@memory@' in free
                    and parts[5] == 'add esp, 0x4'
                    and (landings or {}).get(int(jump[1], 16), int(jump[1], 16)) == block[6][0]):
                offset = int(load[1], 16)
                reset = cursor + 6
                if instructions[reset][2] == 'mov ecx, ' + receiver:
                    reset += 1
                triple = ['mov dword ptr [' + receiver + ' + ' + hex(offset + k) + '], 0x0'
                          for k in (0, 4, 8)]
                if [t for _, _, t in instructions[reset:reset + 3]] != triple:
                    return ''
                required_zeroes.update((instructions[reset + n][0], offset + 4 * n)
                                       for n in range(3))
                calls.append(hx(block[4][0]) + ': vector storage free')
                cursor += 6
                continue
        cursor += 1
        alias = re.fullmatch(r'lea (esi|edi|ebx), \[' + receiver + r' \+ (0x[0-9a-f]+)\]', text)
        if alias and alias[1] != receiver:
            aliases[alias[1]] = int(alias[2], 16)
            continue
        move = re.fullmatch(r'mov ecx, (esi|edi|ebx)', text)
        if move and move[1] in aliases:
            ecx_offset = aliases[move[1]]
            continue
        member = re.fullmatch(r'lea ecx, \[' + receiver + r' \+ (0x[0-9a-f]+)\]', text)
        if member:
            ecx_offset = int(member[1], 16)
            continue
        store = re.fullmatch(r'mov dword ptr \[' + receiver + r'(?: \+ 0x[0-9a-f]+)?\], (0x[0-9a-f]+)', text)
        if store and (int(store[1], 16) in tables or int(store[1], 16) == 0):
            if int(store[1], 16) == 0:
                displacement = re.search(r' \+ (0x[0-9a-f]+)', text)
                stores.add((address, int(displacement[1], 16) if displacement else 0))
            continue
        if not text.startswith('call '):
            return ''
        target = image.target(text)
        if isinstance(target, str):
            if not re.search(r'!\?\?(?:1|_D)', target):
                return ''
        elif isinstance(target, int):
            if target in seen:
                return ''
            classified = getattr(image, 'destructors', {}).get(target)
            if not classified or classified['kind'] not in ('destructor', 'container-destructor'):
                return ''
        else:
            return ''
        if ecx_offset is None:
            return ''
        if ecx_offset == 0:
            base_calls += 1
            if base_calls > 1:
                return ''
        elif base_calls:
            return ''  # The base destructor is last.
        calls.append(hx(address) + '->' + (hx(target) if isinstance(target, int) else target))
        ecx_offset = None  # A call clobbers ECX; every next receiver must be established.
    # Every zero-store occurrence must be one of an accepted vector tidy's resets.
    # An otherwise plausible destructor can contain hand-written zero stores.
    if required_zeroes != stores:
        return ''
    return ';'.join(calls) or '(only vtable stores)'


def deleting_member(image, entry):
    """Require destruction-only body as well as the flag/free/return arm."""
    record = image.records[entry]
    ins = record['instructions']
    texts = [text for _, _, text in ins]
    if not image.references.get(entry):
        return ''
    framed = texts[:2] == ['push ebp', 'mov ebp, esp']
    moves = [t for t in texts if re.fullmatch(r'mov (esi|edi|ebx), ecx', t)]
    if len(moves) != 1:
        return ''
    receiver = moves[0].split()[1].rstrip(',')
    # Find the sole conditional object deallocation, independently of saved
    # registers and frame teardown. No unexamined prefix or suffix is allowed.
    frees = []
    for n in range(len(ins) - 3):
        branch = re.fullmatch(r'je (0x[0-9a-f]+)', texts[n])
        free = image.target(texts[n + 2])
        if (branch and texts[n + 1] == 'push ' + receiver and texts[n + 3] == 'add esp, 0x4'
                and isinstance(free, str) and '?bf_free@memory@hfe@dice@@YAXPAX@Z' in free
                and n + 4 < len(ins) and int(branch[1], 16) == ins[n + 4][0]):
            frees.append(n)
    if len(frees) != 1:
        return ''
    n = frees[0]
    tail = texts[n + 4:]
    materialize = 'mov eax, ' + receiver
    if (not tail or tail.count(materialize) != 1 or tail[-1] != 'ret 0x4'
            or 'pop ' + receiver not in tail
            or tail.index(materialize) > tail.index('pop ' + receiver)):
        return ''
    middle = [t for t in tail[:-1] if t != materialize]
    if framed and middle[-2:] == ['mov esp, ebp', 'pop ebp']:
        middle = middle[:-2]
    elif framed and middle[-1:] == ['pop ebp']:
        middle = middle[:-1]
    elif framed:
        return ''
    if any(t not in ('pop esi', 'pop edi', 'pop ebx') for t in middle):
        return ''
    # TEST may precede only register saves/moves and vtable stores, which do
    # not change EFLAGS. No intervening call, arithmetic or second condition.
    for test in range(n - 1, -1, -1):
        flag = 'test byte ptr [ebp + 0x8], 0x1' if framed else 'test byte ptr [esp + 0x8], 0x1'
        if texts[test] == flag:
            if all(t.startswith(('mov ', 'push ')) for t in texts[test + 1:n]):
                body = ins[2:n] if framed else ins[:n]
                body = [i for i in body if i[0] != ins[test][0]]
                saves = []
                # Register saves and establishing this can be scheduled across
                # an early flag TEST; they must still precede the actual body.
                while body and (body[0][2] in ('push esi', 'push edi', 'push ebx', moves[0])):
                    if body[0][2].startswith('push '):
                        saves.append(body[0][2].replace('push ', 'pop '))
                    body.pop(0)
                if list(reversed(saves)) != middle or moves[0] not in texts[:n]:
                    return ''
                calls = destruction_only(image, body, receiver, (entry,),
                                         {ins[test][0]: ins[test + 1][0]})
                if not calls:
                    return ''
                return 'flag TEST at %s; JE %s; free %s; returns this; RET4; destructor calls %s; references %s' % (
                    hx(ins[test][0]), hx(ins[n + 4][0]), hx(ins[n + 2][0]),
                    calls,
                    ';'.join(hx(src) for _, src in image.references[entry]))
            break
    return ''


def classify(image, entry):
    record = image.records[entry]
    if not record['complete']:
        return 5, '', 'Unresolved instruction extent; no rule applied'
    evidence = deleting_member(image, entry)
    if evidence:
        return 2, 'deleting-member-v2', evidence
    shape = image.shape(entry)
    text = ' | '.join(shape)
    # MSVC _Tree::_Erase: recurse on right, advance left, destroy payload,
    # deallocate node, loop until the same _Isnil byte, preserving the owner.
    if (shape[:2] == ('push ebp', 'mov ebp, esp') and shape[-1:] == ('ret 0x4',)
            and 'call self' in shape and len(shape) < 100
            and any(t.startswith('cmp byte ptr [') for t in shape)
            and any(t in shape for t in ('mov esi, dword ptr [esi]', 'mov edi, dword ptr [edi]'))
            and any('bf_free@memory' in t for t in shape)
            and any(t in shape for t in ('mov eax, dword ptr [esi + 0x8]', 'mov eax, dword ptr [edi + 0x8]'))):
        guards = [t for t in shape if t.startswith('cmp byte ptr [')]
        if len(guards) == 2 and guards[0].split(' + ')[-1] == guards[1].split(' + ')[-1]:
            return 3, 'tree-destroy-v1', '_Tree::_Erase; right recursion to %s; left traversal; %s; node free; complete RET4' % (hx(entry), ';'.join(guards))
    errors = []
    for address, _, instruction in record['instructions']:
        if instruction.startswith('call '):
            target = image.target(instruction)
            if isinstance(target, int):
                errors += [(address, target, value) for value in image.length_errors(target)]
    vector_error = [(a, t) for a, t, value in errors if value == 'vector<T> too long']
    triple = all(any('[esi + ' + offset + ']' in t for t in shape) for offset in ('0x4', '0x8', '0xc'))
    if vector_error and triple and any('bf_free@memory' in t for t in shape):
        detail = 'vector pointer triple +4/+8/+C; _Xlen call %s -> %s; ' % tuple(map(hx, vector_error[0]))
        half_growth = any(t.startswith('shr ') and (',' not in t or t.endswith(', 0x1')) for t in shape)
        if half_growth and shape[-1:] == ('ret 0xc',):
            return 3, 'vector-insert-v1', detail + '_Insert_n; 1.5x growth; reallocation and in-place arms; RET12'
        if shape[-1:] == ('ret 0x4',):
            return 3, 'vector-reserve-v1', detail + 'reserve; capacity check, reallocate/copy/free, replace triple; RET4'
    strings = {value for _, _, value in record['literals']}
    if ('invalid map/set<T> iterator' in strings
            and shape[:3] == ('push ebp', 'mov ebp, esp', 'sub esp, 0x50')
            and shape[-1:] == ('ret 0x8',) and any('bf_free@memory' in t for t in shape)
            and sum(t.startswith('cmp byte ptr [') for t in shape) >= 4):
        return 3, 'tree-erase-v1', '_Tree::erase(iterator); nil-iterator exception; parent/left/right relinking; colour tests; node destruction/free; iterator result; RET8'
    return 5, '', 'Unresolved; no positive compiler/library rule. This is not proof of written engine code'


def population(rows, kind):
    members = [r for r in rows if int(r['class']) == kind]
    payload = [[r[k] for k in ('address', 'server', 'class', 'rule', 'client_sha256', 'dedicated_sha256')]
               for r in members]
    return digest(json.dumps(payload, separators=(',', ':')).encode())


def holdout(rows):
    result = []
    for kind in range(1, 5):
        members = [r for r in rows if int(r['class']) == kind]
        # Replacing the destructor rule requires a fresh sample. Unchanged
        # library populations retain their already inspected sample.
        seed = SEED + kind if kind == 2 else 15015 + kind
        sample = random.Random(seed).sample(members, min(40, len(members)))
        for row in sorted(sample, key=lambda r: r['address']):
            result.append(dict(population=population(rows, kind), seed=str(seed),
                **{key: row[key] for key in ('class', 'address', 'server', 'rule')},
                verdict='', evidence=''))
    return result


def reviewed_classes(rows, reviews):
    expected = holdout(rows)
    keys = REVIEW_FIELDS[:6]
    if [tuple(r[k] for k in keys) for r in reviews] != [tuple(r[k] for k in keys) for r in expected]:
        return set()
    return {kind for kind in range(1, 5) if any(int(r['class']) == kind for r in expected)
            and all(r['verdict'] == 'right' and r['evidence'].strip()
                    for r in reviews if int(r['class']) == kind)}


def residual_description(image, entry):
    record = image.records[entry]
    instructions = record['instructions']
    calls = [(address, image.target(text)) for address, _, text in instructions if text.startswith('call ')]
    offsets = sorted({int(match[1], 16) for _, _, text in instructions
                      if (match := re.search(r'\[(?:ecx|esi|edi) \+ (0x[0-9a-f]+)\]', text))})
    parts = ['Unresolved; %d decoded instructions; %d calls' % (len(instructions), len(calls))]
    if offsets:
        parts.append('ECX/ESI/EDI memory displacements ' + '/'.join(hex(n) for n in offsets[:12]))
    if instructions:
        parts.append('last instruction %s at %s' % (instructions[-1][2], hx(instructions[-1][0])))
    if not record['complete']:
        parts.append('inspection bound cuts an instruction; no complete-body assertion')
    return '; '.join(parts)


def element_width(image, entry, rule):
    """Report only instruction-attested widths, without inventing C++ types."""
    if rule in ('tree-destroy-v1', 'tree-erase-v1'):
        for _, _, text in image.records[entry]['instructions']:
            match = re.fullmatch(r'cmp byte ptr \[e(?:ax|bx|si|di) \+ (0x[0-9a-f]+)\], 0x0', text)
            if match:
                nil = int(match[1], 16)
                if nil >= 13:
                    return 'node value occupies %d bytes between links +0xC and colour +%s; type unresolved' % (nil - 13, hex(nil - 1))
    if rule.startswith('vector-'):
        instructions = image.records[entry]['instructions']
        # max_size is UINT_MAX / sizeof(T) in these inspected MSVC instances.
        # Read the bound immediately before the proved _Xlen call; shifts alone
        # are insufficient (12-byte elements use a magic multiply plus SAR1).
        for index, (_, _, text) in enumerate(instructions):
            target = image.target(text)
            if not text.startswith('call ') or not isinstance(target, int) or 'vector<T> too long' not in image.length_errors(target):
                continue
            for _, _, previous in reversed(instructions[max(0, index - 12):index]):
                match = re.fullmatch(r'(?:mov|cmp) \w+, (0x[0-9a-f]+)', previous)
                bound = int(match[1], 16) if match else 0xffffffff if re.fullmatch(r'or \w+, -0x1', previous) else None
                if bound and bound >= 0xffff and image.pe.section(bound) is None:
                    width = 0xffffffff // bound
                    if 0 < width <= 4096 and 0xffffffff // width == bound:
                        return 'element stride %d bytes from max_size bound %s; type unresolved' % (width, hex(bound))
    return 'element type/width unresolved'


def approved_claims(root, game):
    """Read only current, image-bound, fully reviewed classification decisions."""
    if not (root / TABLE).exists():
        return []
    inputs = json.loads((root / INPUTS).read_text())
    for name in (TABLE, REVIEWS, SCOPE, DESTRUCTORS, DESTRUCTOR_BODIES, 'tools/tracks/function_kinds.py'):
        if digest((root / name).read_bytes()) != inputs['files'][name]:
            raise ValueError('stale function-kind input: ' + name)
    rows = read(root / TABLE)
    scope = read(root / SCOPE)
    keys = ('address', 'server', 'kind', 'size')
    if [tuple(r[k] for k in keys) for r in rows] != [tuple(r[k] for k in keys) for r in scope]:
        raise ValueError('function-kind scope mismatch')
    approved = reviewed_classes(rows, read(root / REVIEWS))
    images = {name: cc.Image(game / name) for name, _, _ in IMAGES}
    for name, image in images.items():
        if digest(image.data) != inputs['images'][name]:
            raise ValueError('function-kind image changed: ' + name)
    result = []
    for row in rows:
        kind = int(row['class'])
        if row['review'] != 'right':
            continue
        if kind == 2 and row['destructor_form'] not in ('wrapper', 'implicit'):
            # Pure member teardown is not enough to invent an implicit C++
            # destructor. Explicit source destructors get their own source tie;
            # unknown class/source identities remain on the hand list.
            continue
        if kind not in approved:
            raise ValueError('function-kind hold-out not approved: ' + row['address'])
        for name, key, end, sha in (('BF2.exe', 'address', 'client_end', 'client_sha256'),
                                   ('Bf2_w32ded.exe', 'server', 'dedicated_end', 'dedicated_sha256')):
            image = images[name]
            first, last = int(row[key], 16), int(row[end], 16)
            off = image.off(first)
            if (off is None or last <= first or image.off(last - 1) != off + last - first - 1
                    or digest(image.data[off:off + last - first]) != row[sha]):
                raise ValueError('function-kind bytes changed: ' + row['address'])
        generated = kind in (1, 2)
        result.append(dict(image='BF2.exe', address=row['address'],
            body='generated' if generated else 'library',
            evidence='function-kind-generated' if generated else 'function-kind-library',
            library='' if generated else 'stl' if kind == 3 else 'unresolved',
            via=row['rule'] + '; dedicated ' + row['server'] + '; ' + row['client_evidence'],
            reason=row['client_evidence'] + '; dedicated: ' + row['dedicated_evidence']))
    return result


def generate(root, game, scratch):
    scope = read(root / SCOPE)
    images = [AuditImage(root, game, image, folder, scope, key, scratch) for image, folder, key in IMAGES]
    bodies = {r['address']: r for r in read(root / 'docs/tracks/client/bodies.csv')}
    callers = collections.defaultdict(list)
    for row in cc.rows(root / 'out/name-map/exports/BF2exe/calls.tsv'):
        for callee in row['callees'].split(','):
            if callee:
                callers[int(callee, 16)].append(int(row['entry'], 16))
    facts = json.loads((root / 'out/name-map/class-evidence.json').read_text())
    classes = {(image, table): identity[0] for image, table, identity, _ in facts['classes']}
    destructor_bodies = {r['address']: r for r in read(root / DESTRUCTOR_BODIES)}
    known_tables = {table for entries in images[0].tables.values() for table, _ in entries}
    rows, packet = [], []
    for item in scope:
        a, d = int(item['address'], 16), int(item['server'], 16)
        client, dedicated = (im.records[entry] for im, entry in zip(images, (a, d)))
        left, right = (classify(im, entry) for im, entry in zip(images, (a, d)))
        kind, rule = left[:2] if left[:2] == right[:2] else (5, '')
        table_names = sorted({classes.get(('BF2.exe', table), hx(table)) for table, _ in images[0].tables[a]})
        sources = sorted({bodies[hx(c)]['file'] for c in callers[a] if hx(c) in bodies and bodies[hx(c)]['file']})
        owners = set()
        for caller in callers[a]:
            symbol = bodies.get(hx(caller), {}).get('symbol', '').split('(')[0]
            if '::' in symbol:
                owners.add(symbol.rsplit('::', 1)[0])
        area = (';'.join(table_names) or ';'.join(sorted(owners)) or
                ';'.join(sorted({str(Path(p).parent) for p in sources})) or 'Unresolved area')
        row = dict(zip(FIELDS, [''] * len(FIELDS)))
        row.update(**item, **{'class': str(kind)}, rule=rule, review='pending' if kind < 5 else 'unresolved',
            description=(residual_description(images[0], a) if kind == 5 else left[2]),
            client_end=hx(client['end']), dedicated_end=hx(dedicated['end']),
            client_sha256=client['sha256'], dedicated_sha256=dedicated['sha256'],
            client_evidence=left[2], dedicated_evidence=right[2], area=area,
            callers=';'.join(hx(c) for c in sorted(set(callers[a]))),
            class_tables=';'.join('%s[%d]' % (hx(t), s) for t, s in images[0].tables[a]),
            literal_references=';'.join('%s->%s:sha256:%s' % (hx(p), hx(t), digest(s.encode()))
                                        for p, t, s in client['literals']))
        decision = destructor_bodies.get(item['address'], {})
        stored = []
        for _, _, text in client['instructions']:
            match = re.fullmatch(r'mov dword ptr \[(?:ecx|esi|edi)\], (0x[0-9a-f]+)', text)
            if match and int(match[1], 16) in known_tables:
                table = int(match[1], 16)
                stored.append(classes.get(('BF2.exe', table), 'unresolved class at vtable ' + hx(table)))
        row['this_class'] = decision.get('this_class') or '; '.join(dict.fromkeys(stored))
        row['destructor_form'] = decision.get('disposition', '')
        if kind == 2 and not row['destructor_form']:
            local = [images[0].target(t) for _, _, t in client['instructions'] if t.startswith('call ')]
            dtors = [t for t in local if isinstance(t, int) and t in images[0].destructors]
            # No inlined member/base body: just a separate destructor followed
            # by the deleting arm. Everything else requires a source identity.
            row['destructor_form'] = ('wrapper' if not stored and len(dtors) == 1 and len(local) == 2 else 'hand')
            if not stored and dtors:
                row['this_class'] = images[0].destructors[dtors[-1]]['this_class']
        if decision:
            row['description'] += '; ' + decision['note']
            if decision['disposition'] == 'source':
                row.update(candidate_file=decision['file'], candidate_symbol=decision['symbol'])
        if kind == 3:
            row['description'] += '; ' + element_width(images[0], a, rule)
        body = bodies.get(item['address'], {})
        if body.get('body') in ('done', 'chosen', 'stop') and '::~' in body.get('symbol', ''):
            row['this_class'] = body['symbol'].split('::~', 1)[0]
        if kind == 5 and body.get('body') in ('done', 'chosen', 'stop'):
            row.update(review='source-tied', candidate_file=body['file'], candidate_symbol=body['symbol'])
            row['description'] += '; source tie: ' + body['file'] + ' ' + body['symbol']
        rows.append(row)
    reviews = read(root / REVIEWS) if (root / REVIEWS).exists() else []
    approved = reviewed_classes(rows, reviews)
    if reviews and not approved:
        print('Function-kind population/sample changed: prior publication approval invalidated')
    for row in rows:
        if int(row['class']) in approved:
            row['review'] = 'right'
    for sample in holdout(rows):
        row = next(r for r in rows if r['address'] == sample['address'])
        packet.append(json.dumps(row, indent=2))
        for im, entry in zip(images, (int(row['address'], 16), int(row['server'], 16))):
            packet.append(im.image + ' ' + hx(entry))
            packet += ['%s %s %s' % (hx(p), raw.hex(), text)
                       for p, raw, text in im.records[entry]['instructions']]
            packet.append('')
    (scratch / 'function-kind-holdout.txt').write_text('\n'.join(packet))
    return rows


def summary(rows, root=ROOT):
    lines = ['# Untied function kinds', '',
        'Generated by `tools/tracks/function_kinds.py`. Frozen original `same` scope. '
        'Class 5 is the residual hand list and includes unrecognized library candidates; '
        'this audit does not claim that every residual is written engine code. '
        'Only classes with a fully right, current hold-out can supply generated/library ties.', '',
        '| Class | Candidate rows | Reviewed for ties |', '| --- | ---: | ---: |']
    for kind, name in CLASSES.items():
        members = [r for r in rows if int(r['class']) == kind]
        publishable = sum(r['review'] in ('right', 'source-tied') and
                         (kind != 2 or r['destructor_form'] in ('source', 'wrapper', 'implicit')) for r in members)
        lines.append('| %d. %s | %d | %d |' % (kind, name, len(members), publishable))
    lines += ['', '| Rule | Rows |', '| --- | ---: |']
    for rule, count in sorted(collections.Counter(r['rule'] for r in rows if r['rule']).items()):
        lines.append('| %s | %d |' % (rule, count))
    lines += ['', 'Hold-out verdicts and their individual evidence: '
        '[function-kind-holdout.csv](../../../tools/tracks/fixtures/function-kind-holdout.csv). '
        'The sample uses seeds 17833 (class 2) and 15018 (class 3). No new class-1 or '
        'class-4 rule is proved in this partial audit; zero candidates is not an absence claim.', '',
        'The deleting-member rule checks the complete body, not only the TEST-bit-0 / conditional free / '
        'return-this / RET4 suffix. Only vtable stores, zero triples within an accepted container pattern, proved member/base destructor calls and '
        'exact container teardown qualify. Indirect calls, other imports, global loads, arbitrary '
        'pushes, branches and traps fail closed. Local callees have separate byte-bound '
        '[classifications](../../../tools/tracks/fixtures/destructor-callees.csv). '
        'An inlined explicit destructor belongs to its source destructor; a pure body with an '
        'unknown source identity remains open. The tree-destruction rule requires right recursion, left traversal, '
        'paired nil guards, payload destruction and node deallocation. Vector insertion/reserve '
        'requires the pointer triple and an independently identified _Xlen callee; insertion '
        'also has half-capacity growth and RET12. Iterator erasure requires the standard '
        'invalid-iterator exception arm, nil/colour tests, relinking, node free and RET8. '
        'MSVC container machinery is classified, not reconstructed in engine source. '
        'Unknown element types stay unresolved.']
    decisions = read(root / DESTRUCTOR_BODIES)
    lines += ['', '## Destructor dispositions', '',
        'The unsafe deleting-member ties are withdrawn. Source comparisons and every unresolved '
        'case are recorded in [destructor-bodies.csv](../../../tools/tracks/fixtures/destructor-bodies.csv).', '',
        '| Entry | Class | Disposition | Evidence |', '| --- | --- | --- | --- |']
    for decision in decisions:
        if decision['group'] != 'destruction-only candidate' or decision['disposition'] == 'source':
            lines.append('| %s | %s | %s | %s |' % (decision['address'], decision['this_class'] or 'unresolved',
                'source destructor' if decision['disposition'] == 'source' else 'open', decision['note'].replace('|', '\\|')))
    lines += ['', '## Destruction-only hold-out', '',
        'Seed 17833. Question: contains nothing but member and base destruction? '
        'This judgment establishes the body shape, not an implicit source destructor.', '',
        '| Client | Dedicated | Judgment and deciding instructions |', '| --- | --- | --- |']
    for review in read(root / REVIEWS):
        if review['rule'] == 'deleting-member-v2':
            lines.append('| %s | %s | %s |' % (review['address'], review['server'], review['evidence'].replace('|', '\\|')))
    lines += ['', 'Rules operate on the independently decoded bytes and references in both PE images. '
        'No code or source tie is propagated from a caller. The private hold-out packet includes '
        'both disassemblies. The checked-in hold-out records the seed, entire candidate-population '
        'digest, verdict and evidence. Any changed population requires a new review.', '',
        '## Residual hand list by area', '', '| Area | Rows | Entries |', '| --- | ---: | --- |']
    groups = collections.defaultdict(list)
    for row in rows:
        if (row['class'] == '5' and row['review'] != 'source-tied' or
                row['class'] == '2' and row['destructor_form'] == 'hand'):
            groups[row['area']].append(row['address'])
    for area, addresses in sorted(groups.items(), key=lambda x: (-len(x[1]), x[0])):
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
        parser.error('--scratch must be an existing analysis/build directory')
    rows = generate(args.root, args.game, args.scratch)
    if args.prepare_holdout:
        path = args.scratch / 'function-kind-holdout.csv'
        path.write_text(csv_text(holdout(rows), REVIEW_FIELDS))
        (args.scratch / 'function-kind-candidates.csv').write_text(csv_text(rows, FIELDS))
        print(path)
        return
    outputs = ((TABLE, csv_text(rows, FIELDS)),
               ('docs/tracks/client/function-kinds-summary.md', summary(rows, args.root)))
    if args.check:
        valid = all(cc.client.check_text(args.root / name, text) for name, text in outputs)
        if valid:
            approved_claims(args.root, args.game)
        return 0 if valid else 1
    for name, text in outputs:
        (args.root / name).write_text(text)
    provenance = dict(images={name: digest((args.game / name).read_bytes()) for name, _, _ in IMAGES},
        files={name: digest((args.root / name).read_bytes()) for name in
               (TABLE, REVIEWS, SCOPE, DESTRUCTORS, DESTRUCTOR_BODIES, 'tools/tracks/function_kinds.py')})
    (args.root / INPUTS).write_text(json.dumps(provenance, indent=2, sort_keys=True) + '\n')
    print(collections.Counter(row['class'] for row in rows))


if __name__ == '__main__':
    raise SystemExit(main())
