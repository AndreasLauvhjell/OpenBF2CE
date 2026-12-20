#!/usr/bin/env python3
"""[CHOSEN, not recovered] Compare memory providers without admitting EXE rows.

The candidate import policy is disabled by default. Export names select body
comparisons; they never substitute for their complete code/reference proofs.
"""
import argparse
import ast
import collections
import csv
import hashlib
import json
from pathlib import Path
import struct
from bisect import bisect_left
import re
import subprocess
import io
from types import SimpleNamespace

import pe_flow
from pe_ledger import Image
from input_paths import input_path
import server_twins
from twin_imports import Directory
from twin_operands import Operands
from twin_root_evidence import hexes, packed
from twin_roots import csv_text
from seh_scope import read

ROOT = Path(__file__).resolve().parents[2]
MODULES = ('Memory.dll', 'Memory_w32ded.dll')
INPUT_IMAGES = (*MODULES, 'BF2.exe', 'bf2_w32ded.exe')
# Interleaved fields and the one-based pointer-table access in the inspected
# libraries. These are address aliases, never independently sized objects.
STATE_ALIASES = {0x100076e4: 0x100076e0, 0x1011ef94: 0x1011ef90,
                 0x1011af74: 0x1011af78}


def exports(pe):
    """Read every occupied EAT slot, including unnamed exports and forwarders."""
    directory = Directory(pe)
    rva, size = directory.directory(0)
    if not rva:
        return []
    words = struct.unpack('<IIHHIIIIIII', directory.read(pe.base + rva, 40))
    base, count, n_names, eat, names, ordinals = words[5:]
    by_index = collections.defaultdict(list)
    seen_names = set()
    previous = ''
    for i in range(n_names):
        name = pe.base + pe.dword(pe.base + names + i * 4)
        index = struct.unpack('<H', directory.read(pe.base + ordinals + i * 2, 2))[0]
        if index >= count:
            raise ValueError('export name ordinal outside EAT')
        symbol = directory.string(name)
        if symbol in seen_names:
            raise ValueError('ambiguous duplicate export name')
        if symbol < previous:
            raise ValueError('unsorted export name table')
        seen_names.add(symbol)
        previous = symbol
        by_index[index].append(symbol)
    result = []
    for i in range(count):
        value = pe.dword(pe.base + eat + i * 4)
        if not value:
            if by_index[i]:
                raise ValueError('named export has zero EAT entry')
            continue
        forwarder = directory.string(pe.base + value) if rva <= value < rva + size else ''
        for name in by_index[i] or ['']:
            result.append(dict(symbol=name, ordinal=base + i,
                               address=pe.base + value, forwarder=forwarder))
    return result


class Candidate:
    """An explicit opt-in policy, scoped to this ordered pair of named providers."""
    def __init__(self, records=(), *, enabled=False, certificate=None, image_sha256=None):
        self.enabled = enabled
        self.image_sha256 = dict(image_sha256 or {})
        certificate = certificate or {}
        self.certified = (certificate.get('result') == 'equal' and
            set(self.image_sha256) == set(INPUT_IMAGES) and
            certificate.get('input_image_sha256') == self.image_sha256 and
            certificate.get('image_sha256') == [self.image_sha256[n] for n in MODULES])
        records = list(records)
        counts = collections.Counter(r['symbol'] for r in records)
        self.equal = {r['symbol'] for r in records if self.certified and
                      r.get('certificate_result') == 'equal' and counts[r['symbol']] == 1 and r['result'] == 'equal' and
                      r['client_address'] and r['dedicated_address'] and r['symbol']}

    @classmethod
    def live(cls, root, game, program_images, *, enabled=True):
        """Recompute equality and bind the four actual inputs to the saved evidence."""
        inputs = json.loads((root / 'docs/tracks/client/memory-library-inputs.json').read_text())
        saved = json.loads((root / 'docs/tracks/client/memory-library-certificate.json').read_text())
        expected = inputs['image_sha256']
        actual = {name: hashlib.sha256((game / name).read_bytes()).hexdigest() for name in INPUT_IMAGES}
        loaded = {name: hashlib.sha256(pe.data).hexdigest()
                  for name, pe in zip(INPUT_IMAGES[2:], program_images)}
        if (len(program_images) != 2 or actual != expected or
                any(actual[name] != digest for name, digest in loaded.items()) or
                saved.get('result') != 'equal' or saved.get('input_image_sha256') != actual or
                saved.get('image_sha256') != [actual[name] for name in MODULES]):
            return cls(enabled=enabled)
        context = {}
        records, _ = compare(game, proof_context=context)
        # Use the images compare() actually parsed, not just the files hashed
        # before it ran. A replacement between the two reads must abstain too.
        if context['image_sha256'] != actual:
            return cls(enabled=enabled)
        return cls(records, enabled=enabled, certificate=context['certificate'], image_sha256=actual)

    def matches_images(self, images):
        return self.certified and len(images) == 2 and all(
            hashlib.sha256(pe.data).hexdigest() == self.image_sha256[name]
            for name, pe in zip(INPUT_IMAGES[2:], images))

    def allows(self, left, right):
        if not self.enabled or left is None or right is None:
            return False
        return (left[0].lower(), right[0].lower()) == tuple(n.lower() for n in MODULES) and (
            left[1] == right[1] and not left[1].startswith('#') and left[1] in self.equal)


def verification_candidate(root, game, images, requested=None):
    """Select the live certificate policy for the exact EXEs being verified."""
    path = root / 'docs/tracks/client/memory-library-inputs.json'
    if requested is not None:
        if not requested.matches_images(images):
            return None
        # A previously constructed candidate cannot bypass fresh provider reads
        # when the EXEs happen to be unchanged. Ignore its supplied name set.
        requested = Candidate.live(root, game, images, enabled=requested.enabled)
    elif path.exists() and json.loads(path.read_text()).get('candidate_enabled') is True:
        requested = Candidate.live(root, game, images)
    return requested if requested is not None and requested.matches_images(images) else None


class StrictOperands(Operands):
    def callee(self, route, a, b):
        # This evidence family compares code modulo relocated operands only.
        # In particular, no /GS or frame-form normalization applies here.
        left, right = [f.body(x, 32768) for f, x in zip(self.flows, (a, b))]
        reason = server_twins.compare(dict(address=hex(a), server=hex(b), size=str(left.size)),
            *self.images, {a: left.ranges}, {b: right.ranges},
            {pc: raw for pc, (raw, _) in left.instructions.items()},
            {pc: raw for pc, (raw, _) in right.instructions.items()})
        if reason:
            raise ValueError(reason)
        if [[pc - left.entry for pc in targets] for _, targets in left.tables] != [
                [pc - right.entry for pc in targets] for _, targets in right.tables]:
            raise ValueError('different ordered switch destinations')
        self.references(self.items(left), self.items(right), route, ranges=(left.ranges, right.ranges))
        self.events.append(('callee-body', route, a, b, 0))


class LibraryState:
    """Closed instruction-position census, independent of program candidate pairs.

    Entries only select searches. Complete decoded bodies must compare before
    their instruction positions can identify state. Their outgoing obligations
    are still checked by the ordinary proof graph, including initialization.
    """
    def __init__(self, ops):
        self.ops = ops
        self.positions = [{}, {}]
        self.bodies = {}
        self.failures = {}
        entries = set.intersection(*(set(f.entries) for f in ops.flows))
        for entry in sorted(entries):
            try:
                bodies = [f.body(entry, 32768) for f in ops.flows]
                reason = server_twins.compare(dict(address=hex(entry), server=hex(entry), size=str(bodies[0].size)),
                    *ops.images, *({entry: b.ranges} for b in bodies),
                    *({pc: v[0] for pc, v in b.instructions.items()} for b in bodies))
                if reason:
                    raise ValueError(reason)
                self.bodies[entry] = bodies
                for side, body in enumerate(bodies):
                    for index, pc in enumerate(sorted(body.instructions)):
                        self.positions[side].setdefault(pc, []).append((entry, index))
            except ValueError as error:
                self.failures[entry] = str(error)
        self.references = []
        self.maps = collections.defaultdict(set)
        self.reverse = collections.defaultdict(set)
        for side, (pe, ins) in enumerate(zip(ops.images, ops.instructions)):
            refs = collections.defaultdict(set)
            covered = set()
            for pc, raw in ins.items():
                start = bisect_left(pe.relocations, pc)
                slots = pe.relocations[start:bisect_left(pe.relocations, pc + len(raw))]
                for operand, slot in enumerate(slots):
                    if slot + 4 > pc + len(raw):
                        # Linear objdump also decodes inline switch words. They
                        # have no proved code owner and cannot establish users.
                        # The second census below retains any data reference.
                        continue
                    covered.add(slot)
                    value = int.from_bytes(raw[slot-pc:slot-pc+4], 'little')
                    if pe.section(value) != '.data':
                        continue
                    owners = self.positions[side].get(pc, ())
                    # Unknown code owners must remain visible in the census.
                    refs[value].add((tuple(owners), operand, slot-pc, pc))
                literals = {int(x, 16) for x in re.findall(r'\b0x([0-9a-f]+)\b', ins.texts[pc])}
                for value in literals:
                    if pe.section(value) == '.data' and not any(
                            pe.dword(slot) == value for slot in slots):
                        refs[value].add(((), -1, -1, pc))
            for slot in pe.relocations:
                value = pe.dword(slot)
                if pe.section(value) == '.data' and slot not in covered:
                    refs[value].add(((), -1, -1, slot))
            self.references.append(refs)
        # Collect every proposal before proving any object. Crosswise users may
        # not win a processing-order race, even if one root was visited first.
        for entry, bodies in self.bodies.items():
            for l, r in zip(*(ops.items(body) for body in bodies)):
                values = []
                for side, (pc, raw, _) in enumerate((l, r)):
                    pe = ops.images[side]
                    values.append([pe.dword(slot) for slot in pe.relocations[
                        bisect_left(pe.relocations, pc):bisect_left(pe.relocations, pc+len(raw))]])
                for a, b in zip(*values):
                    if all(pe.section(x) == '.data' for pe, x in zip(ops.images, (a, b))):
                        self.maps[a].add(b)
                        self.reverse[b].add(a)
        self.string_uses = [self.cstring_uses(side) for side in range(2)]

    def cstring_uses(self, side):
        """Find literal arguments to imported APIs with NUL-terminated inputs.

        A fixed-point register analysis retains only import values common to
        every incoming path. Volatile registers die at calls. The short push to
        call window must be straight line, and its argument index must have a
        known string contract; arbitrary pointer arguments do not qualify.
        """
        pe = self.ops.images[side]
        result = collections.defaultdict(set)
        registers = ('eax', 'ecx', 'edx', 'ebx', 'esp', 'ebp', 'esi', 'edi')
        contracts = {('msvcr71.dll', 'sprintf'): {1}, ('msvcr71.dll', 'fprintf'): {1},
                     ('msvcr71.dll', 'fopen'): {0, 1}, ('msvcr71.dll', '_stricmp'): {0, 1},
                     ('msvcp71.dll', '??0?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@QAE@PBD@Z'): {0},
                     ('user32.dll', 'MessageBoxA'): {1, 2}}
        for bodies in self.bodies.values():
            body = bodies[side]
            states, work = {body.entry: (None,)*8}, [body.entry]
            before = {}
            while work:
                pc = work.pop()
                values = list(states[pc])
                before[pc] = tuple(values)
                raw, text = body.instructions[pc]
                op = text.split()[0]
                if op in ('mul', 'imul', 'div', 'idiv', 'cdq', 'cwd') and len(text.split(',')) == 1:
                    values[0] = values[2] = None
                if op in ('rep', 'repne', 'repe', 'loop', 'loope', 'loopne'):
                    for register in ('ecx', 'esi', 'edi'):
                        values[registers.index(register)] = None
                if op in ('xchg', 'popal', 'popa', 'enter', 'leave'):
                    values = [None]*8
                match = re.fullmatch(r'mov (e\w\w), dword ptr \[(0x[0-9a-f]+)\]', text)
                if match and match[1] in registers:
                    values[registers.index(match[1])] = pe.imports.get(int(match[2], 16))
                elif op == 'call':
                    for register in ('eax', 'ecx', 'edx'):
                        values[registers.index(register)] = None
                elif (match := re.match(r'\w+ (e\w\w|[abcd][lh]|[abcd]x|[sd]i|[sb]p)(?:,|$)', text)) and op not in ('cmp', 'test', 'push', 'jmp'):
                    register = match[1]
                    full = register if register in registers else ('e'+register if len(register) == 2 and register[1] not in 'lh' else 'e'+register[0]+'x')
                    if full in registers:
                        values[registers.index(full)] = None
                    if op == 'xchg':
                        values = [None]*8
                target, nxt = pe_flow.relative(raw, pc), pc+len(raw)
                successors = ([target] if op == 'jmp' else [target, nxt] if op.startswith('j') else
                              [] if op.startswith('ret') or op in ('int3', 'ud2', 'hlt') else [nxt])
                for successor in successors:
                    if successor not in body.instructions:
                        continue
                    state = tuple(values)
                    if successor in states:
                        state = tuple(a if a == b else None for a, b in zip(states[successor], state))
                        if state == states[successor]:
                            continue
                    states[successor] = state
                    work.append(successor)
            for pc, (raw, text) in body.instructions.items():
                if len(raw) != 5 or raw[0] != 0x68 or pc+1 not in self.ops.relocations[side]:
                    continue
                address = int.from_bytes(raw[1:], 'little')
                if pe.section(address) != '.rdata':
                    continue
                current, argument = pc+5, 0
                for _ in range(16):
                    if current not in body.instructions:
                        break
                    ins, spelling = body.instructions[current]
                    op = spelling.split()[0]
                    if op == 'call':
                        identity = pe.imports.get(pe_flow.import_slot(ins))
                        if identity is None and spelling[5:] in registers:
                            state = before.get(current, (None,)*8)
                            identity = state[registers.index(spelling[5:])]
                        api = tuple(identity.split('!', 1)) if identity else None
                        api = (api[0].lower(), api[1]) if api else None
                        if api and argument in contracts.get(api, ()):
                            result[address].add((pc, current, argument, identity))
                        elif argument == 1 and pe_flow.relative(ins, current) == 0x10001ee0 and self.diagnostic_string(side):
                            result[address].add((pc, current, argument, 'MessageBoxA via complete diagnostic wrapper'))
                        break
                    if op == 'push':
                        argument += 1
                    elif op in ('pop', 'enter', 'leave') or op.startswith(('j', 'ret', 'int')) or re.search(r'\besp\b', spelling):
                        break
                    current += len(ins)
            # Two conditional literals in AllocInfo's dump have a register
            # join before the push. Bind the entire choice/use window, the
            # exact format argument and the import value reaching the call.
            for start, end, literal_sites, format_slot, expected_format, prefix, between, suffix, call, argument, register in (
                    (0x10001150, 0x10001169, (0x10001154, 0x1000115b), 0x10001162,
                     b'\n# Allocation history (%s)\n\0', bytes.fromhex('807d0c00b8'), bytes.fromhex('7505b8'),
                     bytes.fromhex('5068'), 0x10001167, 2, 'edi'),
                    (0x10001201, 0x10001226, (0x10001206, 0x1000120d), 0x1000121b,
                     b'0x%08x%s\0', bytes.fromhex('8d78013bf9b9'), bytes.fromhex('7c05b9'),
                     bytes.fromhex('518b4e048b14815268'), 0x10001220, 3, '')):
                if not all(pc in body.instructions for pc in (start, *literal_sites, call)):
                    continue
                a, b = [pe.dword(pc+1) for pc in literal_sites]
                fmt = pe.dword(format_slot)
                tail = bytes.fromhex('53ffd7') if register else bytes.fromhex('53ff1568500010')
                expected = (prefix+a.to_bytes(4, 'little')+between+b.to_bytes(4, 'little')+
                            suffix+fmt.to_bytes(4, 'little')+tail)
                identity = (before.get(call, (None,)*8)[registers.index(register)] if register else pe.imports.get(0x10005068))
                if (identity != 'MSVCR71.dll!fprintf' or len(expected) != end-start or
                        self.ops.read(side, start, end-start) != expected or
                        self.ops.read(side, fmt, len(expected_format)) != expected_format or
                        any(pc+1 not in self.ops.relocations[side] for pc in literal_sites) or
                        format_slot not in self.ops.relocations[side]):
                    continue
                for pc, value in zip(literal_sites, (a, b)):
                    if pe.section(value) == '.rdata':
                        result[value].add((pc, call, argument, identity))
        return result

    def diagnostic_string(self, side):
        """Attest the complete internal forwarding path to MessageBoxA text.

        1EE0 forwards incoming [EBP+C] as callback argument 1. The immutable
        callback word selects 1DC0, which forwards that same argument as the
        imported MessageBoxA text. Preserve the refusal flag and null-write arm.
        """
        callback, caption = ((0x10005404, 0x100053ac), (0x100053ac, 0x10005408))[side]
        forward = (bytes.fromhex('558bec8b450884c07507c6050c710010018b4d0c5150ff15')+
                   callback.to_bytes(4, 'little')+bytes.fromhex('83c4085dc3'))
        consumer = (bytes.fromhex('558bec8b450c6a1668')+caption.to_bytes(4, 'little')+
                    bytes.fromhex('506a00ff15c0500010807d0800750ac705000000006b3007005dc3'))
        pe = self.ops.images[side]
        return (self.ops.read(side, 0x10001ee0, len(forward)) == forward and
                self.ops.read(side, 0x10001dc0, len(consumer)) == consumer and
                callback in self.ops.relocations[side] and pe.dword(callback) == 0x10001dc0 and
                pe.section(callback) == '.rdata' and
                pe.imports.get(0x100050c0, '').split('!', 1)[0].lower() == 'user32.dll' and
                pe.imports.get(0x100050c0, '').partition('!')[2] == 'MessageBoxA')

    def cstring(self, side, address):
        pe = self.ops.images[side]
        uses = self.string_uses[side].get(address, ())
        sites = {pc+1 for pc, _, _, _ in uses}
        references = {slot for slot in pe.relocations if pe.dword(slot) == address}
        # A returned/materialized pointer, indexed base or data initializer has
        # no such width contract and cannot borrow a printf use's bound.
        if not sites or references != sites:
            return None
        data = bytearray()
        for offset in range(4096):
            byte = self.ops.read(side, address+offset, 1)[0]
            data.append(byte)
            if not byte:
                return bytes(data)
            if not (32 <= byte < 127 or byte in (9, 10, 13)):
                return None
        return None

    def identity(self, a, b):
        if self.maps.get(a) != {b} or self.reverse.get(b) != {a}:
            raise ValueError('library state reference mapping conflict or missing user')
        records = [self.references[side].get(x, ()) for side, x in enumerate((a, b))]
        keys, users = [], set()
        for records_side in records:
            positions = set()
            for owners, operand, offset, pc in records_side:
                if not owners:
                    raise ValueError('library state reference from unproved code or data')
                # Every alternative owner is locally checked. Keeping all of
                # them also detects overlap/ownership disagreements.
                positions.add((owners, operand, offset))
                users.update(entry for entry, _ in owners)
            keys.append(positions)
        if not keys[0] or keys[0] != keys[1]:
            raise ValueError('incomplete library state instruction-position correspondence')
        return sorted(users)

    def object_users(self, a, b, size):
        """Include every interior reference, not just the leading address."""
        left = {x-a for x in self.references[0] if a <= x < a+size}
        right = {x-b for x in self.references[1] if b <= x < b+size}
        if left != right or not left:
            raise ValueError('different complete library object reference sets')
        users = set()
        for offset in sorted(left):
            users.update(self.identity(a+offset, b+offset))
        for alias, parent in STATE_ALIASES.items():
            if a <= parent < a+size and alias < a:
                users.update(self.identity(alias, b+alias-a))
        return sorted(users)


class StateOperands(StrictOperands):
    def object(self, a, b, route):
        if (a, b) in ((0x10005280, 0x100052a0), (0x10005284, 0x100052a4)):
            # The sentinel walker starts ECX=0, increments once per entry and
            # publishes the resulting count. Its only other writer resets 0.
            # 1870 uses EDI=0, a signed count guard before its first read, and
            # INC/CMP/JL on the back edge. 1B40 saves EAX=0 at EBP-8, guards
            # the first read, then reloads/increments/guards/stores that same
            # cell on every back edge. Neither counter address escapes. These
            # complete instruction sequences bind those observations; a changed
            # guard, alias, call or stack write must not borrow their bounds.
            for side, base in enumerate((0x10005280, 0x100052a0)):
                walker = (bytes.fromhex('33c9b8040000008da424000000003bc27e028bd08b048d')+
                    (base+4).to_bytes(4, 'little')+bytes.fromhex('83c10183f8ff75eb'))
                if self.read(side, 0x10001b52, len(walker)) != walker:
                    raise ValueError('pool table sentinel walker changed')
                words = [int.from_bytes(self.read(side, base+4*i, 4), 'little') for i in range(18)]
                if words[-1] != 0xffffffff or 0xffffffff in words[:-1]:
                    raise ValueError('pool table sentinel extent changed')
                writers = set()
                if any(0x100070fc < x < 0x10007100 for x in self.library_state.references[side]):
                    raise ValueError('unproved pool count interior access')
                for _, _, _, pc in self.library_state.references[side][0x100070fc]:
                    text = self.instructions[side].texts.get(pc, '')
                    if text.startswith('mov dword ptr [0x100070fc],'):
                        writers.add(pc)
                    elif not text.startswith(('cmp ', 'mov eax,', 'cmp eax,', 'cmp edi,')):
                        raise ValueError('unproved pool count access')
                if (writers != {0x10001b7d, 0x10001860} or
                        self.read(side, 0x10001b7d, 6) != bytes.fromhex('890dfc700010') or
                        self.read(side, 0x10001860, 10) != bytes.fromhex('c705fc70001000000000') or
                        self.read(side, 0x100070fc, 4) != b'\0'*4):
                    raise ValueError('unproved pool count writer')
                for entry, size, hashes in (
                        (0x10001870, 197, ('0d5fa04e8bc9654ebb3aac15b86ab0705a23ecc95c9235457cb0cc0166b77223',
                                          '0957a378104c62848d164f5a06ea305ba915bfe275f338a0172be34a8d711160')),
                        (0x10001b40, 446, ('e9b869e2e8f382931101d93c474b774f34f104ff7aabb33084939e18fece67a9',
                                          '4b01f9d64c4564a9af4bc2789541c3006abfffefed31978131cb0b63d53f343c'))):
                    if hashlib.sha256(self.read(side, entry, size)).hexdigest() != hashes[side]:
                        raise ValueError('pool table complete consumer guards changed')
                pe = self.images[side]
                for target, sites in ((base, {0x100018b8, 0x10001c33}), (base+4, {0x10001b69})):
                    if {slot for slot in pe.relocations if pe.dword(slot) == target} != sites:
                        raise ValueError('pool table has an unproved consumer')
            size = 72 - (a-0x10005280)
            self.object_bytes(a, b, size, route, 0)
            self.prove(('global', route, 0x100070fc, 0x100070fc), 0)
            self.events.append(('library-sentinel-table', route, a, b, 0))
            return
        if hasattr(self, 'library_state'):
            literals = [self.library_state.cstring(side, x) for side, x in enumerate((a, b))]
            if all(literals):
                if literals[0] != literals[1]:
                    raise ValueError('different library C-string bytes')
                self.object_bytes(a, b, len(literals[0]), route, 0)
                self.events.append(('library-cstring-consumer', route, a, b, 0))
                return
        # These widths are consumed explicitly, not inferred from neighbours.
        # get_callstack_debug_str copies 7 dwords, a word and a byte (31).
        # A returned pointer alone supplies no accessed-width certificate.
        for pair, size, site, left, right in (
                ((0x10005664, 0x1000553c), 31, 0x10002260,
                 '558bec56578b7d08b907000000be64560010f3a566a5a45f5e5dc3',
                 '558bec56578b7d08b907000000be3c550010f3a566a5a45f5e5dc3'),):
            if (a, b) == pair:
                for side, expected in enumerate((left, right)):
                    if self.read(side, site, len(bytes.fromhex(expected))) != bytes.fromhex(expected):
                        raise ValueError('read-only library consumer width changed')
                    pe = self.images[side]
                    if {slot for slot in pe.relocations if pe.dword(slot) == pair[side]} != {0x1000226e}:
                        raise ValueError('read-only library width has additional reference')
                self.object_bytes(a, b, size, route, 0)
                self.events.append(('library-readonly-width', route, a, b, 0))
                return
        return super().object(a, b, route)

    def global_object(self, a, b, route):
        self.library_state.identity(a, b)
        if a in STATE_ALIASES and b == a:
            if a == 0x1011af74:
                # EAX>=1 dominates the biased load; EAX=1 reads the true
                # table base at 11AF78. No instruction accesses the preceding
                # word as part of this alias, and there is exactly one user.
                code = bytes.fromhex('558bec8b450883f8017c178b048574af11108b4d0c83800c010000ff2988100100005dc3')
                for side in range(2):
                    refs = self.library_state.references[side][a]
                    if ({pc for _, _, _, pc in refs} != {0x10002cfb} or
                            self.read(side, 0x10002cf0, len(code)) != code):
                        raise ValueError('one-based library pointer-table alias changed')
            self.prove(('global', route, STATE_ALIASES[a], STATE_ALIASES[b]), 0)
            if self.building is not None:
                self.graph[self.building]['anchored'] = True
            self.events.extend((('library-state-alias', route, a, b, 0), ('global-map', route, a, b, 0)))
            return
        extents = [self.library_extent(side, x) for side, x in enumerate((a, b))]
        sizes = [size for size, _ in extents]
        if sizes[0] != sizes[1]:
            raise ValueError('different library state extents')
        boundaries = [boundary for _, boundary in extents]
        if boundaries[0] != boundaries[1]:
            raise ValueError('different library state boundary objects')
        users = self.library_state.object_users(a, b, sizes[0])
        raw = [self.read(side, x, sizes[side]) for side, x in enumerate((a, b))]
        if raw[0] != raw[1]:
            raise ValueError('different library state initial bytes')
        self.object_bytes(a, b, sizes[0], route, 0, 'different library state initial bytes')
        # Closed position correspondence anchors identity, but never excuses an
        # unproved user. Each complete user is an outgoing graph obligation.
        if self.building is not None:
            self.graph[self.building]['anchored'] = True
        if boundaries[0] is not None:
            # Position identity selects a boundary; its complete user and
            # initialization proof must also remain an outgoing obligation.
            self.prove(('global', route, *boundaries[0]), 0)
        for entry in users:
            self.target(entry, entry, route, 0)
        self.events.extend((('library-state-reference-set', route, a, b, 0),
                            ('global-map', route, a, b, 0)))

    def library_extent(self, side, address):
        if self.images[side].section(address) == '.data':
            refs = self.library_state.references[side]
            # Scalar-only references prove their accessed widths directly.
            widths = []
            for _, _, _, pc in refs.get(address, ()):
                text = self.instructions[side].texts.get(pc, '')
                widths.append(self.memory_width(text, address))
            if widths and all(widths):
                return max(widths), None
            # A next object is usable only after its complete reference identity
            # is established. The histogram's two fields are interior aliases;
            # the reset loop proves the complete interleaved array instead.
            if address in (0x100076e0, 0x100076e4):
                for side_index in range(len(self.images)):
                    code = bytes.fromhex('33c933c08bff8988e076001083c0083d8038010072f0')
                    if self.read(side_index, 0x1000246a, len(code)) != code:
                        raise ValueError('histogram bound loop changed')
                return 0x1001af60 - address, None
            if address in (0x1011ef90, 0x1011ef94):
                self.library_state.identity(0x1011f398, 0x1011f398)
                return 0x1011f398 - address, (0x1011f398, 0x1011f398)
            if address == 0x1011af74:
                self.library_state.identity(0x1011cf78, 0x1011cf78)
                return 0x1011cf78 - address, (0x1011cf78, 0x1011cf78)
            # These addresses are biased bases/interleaved fields, not separate
            # adjacent objects. Do not truncate an indexed object at an alias.
            higher = sorted(x for x in refs if x > address and x not in (0x1011af74, 0x1011ef94))
            if higher:
                end = higher[0]
                peers = self.library_state.maps.get(end, ()) if side == 0 else self.library_state.reverse.get(end, ())
                if len(peers) == 1:
                    peer = next(iter(peers))
                    pair = (end, peer) if side == 0 else (peer, end)
                    self.library_state.identity(*pair)
                    return end - address, pair
            raise ValueError('unknown library state extent')
        raise ValueError('library state is not writable data')

    def extent(self, side, address, indexed=False):
        if self.images[side].section(address) == '.data' and hasattr(self, 'library_state'):
            return self.library_extent(side, address)[0]
        if self.images[side].section(address) == '.rdata':
            # Library evidence requires a consumed width, not the nearest
            # relocation or a printable prefix. Known C-string consumers and
            # instruction-bound copies are handled before this fallback.
            raise ValueError('unknown library read-only accessed width')
        return super().extent(side, address, indexed)


def certificate_extents(images):
    """Bound the provider objects that straddle literal or loader padding.

    These observations bind complete consumers and every relocation referrer.
    They supply extents only; the certificate still compares every object byte,
    pointer target and overlapping mapping independently.
    """
    contracts = [{}, {}]
    for side, pe in enumerate(images):
        def exact(address, expected):
            if read(pe, address, len(expected)) != expected:
                raise ValueError('provider extent consumer changed')
        def add(address, size, kind, sites, evidence):
            if {slot for slot in pe.relocations if pe.dword(slot) == address} != set(sites):
                raise ValueError('provider extent has additional or missing reference')
            contracts[side][address] = dict(extent=size, kind=kind, evidence=evidence)

        # Both indexed bases belong to one contiguous 18-word table. The
        # sentinel walker reads base+4 through word 17; the count it publishes
        # bounds the two consumers starting at base. Pairing the interior
        # address separately cannot hide a gap: these overlapping spans must
        # agree in the certificate's address map.
        base = (0x10005280, 0x100052a0)[side]
        for entry, size, hashes in (
                (0x10001870, 197, ('0d5fa04e8bc9654ebb3aac15b86ab0705a23ecc95c9235457cb0cc0166b77223',
                                  '0957a378104c62848d164f5a06ea305ba915bfe275f338a0172be34a8d711160')),
                (0x10001b40, 446, ('e9b869e2e8f382931101d93c474b774f34f104ff7aabb33084939e18fece67a9',
                                  '4b01f9d64c4564a9af4bc2789541c3006abfffefed31978131cb0b63d53f343c'))):
            if hashlib.sha256(read(pe, entry, size)).hexdigest() != hashes[side]:
                raise ValueError('pool table complete consumer guards changed')
        words = struct.unpack('<18I', read(pe, base, 72))
        if words[-1] != 0xffffffff or 0xffffffff in words[:-1]:
            raise ValueError('pool table sentinel extent changed')
        references = {pe.dword(slot): set() for slot in pe.relocations if base <= pe.dword(slot) < base+72}
        for slot in pe.relocations:
            if pe.dword(slot) in references:
                references[pe.dword(slot)].add(slot)
        if references != {base: {0x100018b8, 0x10001c33}, base+4: {0x10001b69}}:
            raise ValueError('pool table has an unproved consumer')
        for address, size in ((base, 72), (base+4, 68)):
            add(address, size, 'contiguous indexed sentinel table', references[address],
                ['0x10001870: EDI count guards', '0x10001b40: sentinel and EBP-8 count guards',
                 '18 contiguous dwords including the 0xffffffff sentinel'])

        # fmul dword ptr [constant]: the complete reference census is one load.
        address = (0x10005278, 0x10005164)[side]
        exact(0x100012b3, b'\xd8\x0d'+address.to_bytes(4, 'little'))
        add(address, 4, 'scalar read width', {0x100012b5}, ['fmul dword', '0x100012b3'])

        # Every user is an absolute indirect call, hence reads one pointer.
        address = (0x10005404, 0x100053ac)[side]
        sites = {0x10001ef8, 0x10001f80, 0x1000200e, 0x100020c0, 0x10002101}
        for slot in sites:
            exact(slot-2, b'\xff\x15'+address.to_bytes(4, 'little'))
        add(address, 4, 'callback pointer', sites, sorted(map(hex, sites)))

        address = (0x10005664, 0x1000553c)[side]
        exact(0x10002260, bytes.fromhex('558bec56578b7d08b907000000be')+
              address.to_bytes(4, 'little')+bytes.fromhex('f3a566a5a45f5e5dc3'))
        add(address, 31, 'instruction-bound copy', {0x1000226e},
            ['0x10002260', 'seven dwords, one word, one byte'])

        # This particular return branch materializes the complete diagnostic
        # literal. Its spelling and terminator were read in both images; this
        # is not a generic printable-prefix rule for arbitrary returned data.
        address = (0x100057f4, 0x100056f8)[side]
        exact(0x10003267, b'\xb8'+address.to_bytes(4, 'little')+b'\xc3')
        exact(address, b'no resources found\0')
        add(address, 19, 'fixed diagnostic literal', {0x10003268},
            ['0x10003267', 'no resources found, including terminator'])

        # The five PE32 TypeDescriptors share the one-entry type_info table.
        # Their first word is the table pointer, then the CRT cache word and
        # the decorated type name. The next table word is non-code in both
        # images, so neither padding nor the following SEH scope is a slot.
        address = (0x1000585c, 0x10005710)[side]
        descriptors = {0x10007044, 0x1000705c, 0x1000707c, 0x1000709c, 0x100070c0}
        if pe.dword(address) != 0x10003e5a or address not in pe.relocations or (
                address+4 in pe.relocations or pe.section(pe.dword(address+4)) == '.text'):
            raise ValueError('provider type_info table bound changed')
        for descriptor in descriptors:
            if read(pe, descriptor+8, 4) != b'.?AV':
                raise ValueError('provider TypeDescriptor changed')
        add(address, 4, 'type_info destructor table', descriptors,
            ['PE32 TypeDescriptor heads', *sorted(map(hex, descriptors)), 'next word is non-code'])
        # PE32 RTTI stores the complete-object locator immediately before the
        # vtable. Include that pointer and its entire outgoing closure.
        if address-4 not in pe.relocations or pe.section(pe.dword(address-4)) != '.rdata':
            raise ValueError('provider type_info locator missing')
        contracts[side][address]['prefix'] = 4

        # Two guard marker literals have immutable pointer initializers but no
        # code reader. Their complete objects and pointer words are certified
        # separately, rather than silently omitting detached relocations.
        for address, text, slot in ((
                (0x100053ec, 0x100053b8)[side], b'BF2{\0\0\0\0', (0x100053f4, 0x100053a4)[side]),
                ((0x100053f8, 0x100053b0)[side], b'}BF2\0\0\0\0', (0x10005400, 0x100053a8)[side])):
            exact(address, text)
            add(address, len(text), 'fixed guard marker', {slot}, [hex(slot), 'immutable marker initializer'])
    return contracts


def compare(game, *, proof_context=None):
    from memory_image_certificate import Certificate, headers
    # SafeSEH contains absolute VAs: inspect the bounded header before Image
    # follows them, including a patched ImageBase with stale on-disk pointers.
    fields = [headers(SimpleNamespace(data=(game / name).read_bytes()))[0] for name in MODULES]
    for name in fields[0]:
        if fields[0][name] != fields[1][name]:
            raise ValueError('different PE provider header: '+name)
    try:
        images = [Image(game / name) for name in MODULES]
    except (TypeError, struct.error) as error:
        raise ValueError('malformed provider image: '+str(error)) from error
    for pe in images:
        pe.relocations.sort()
    inventories = [exports(pe) for pe in images]
    instructions = [server_twins.disassembly(game / name) for name in MODULES]
    flows = []
    for name, pe, ins in zip(MODULES, images, instructions):
        entries = set(pe.exports)
        entries.update(pe_flow.relative(raw, pc) for pc, raw in ins.items() if raw[:1] == b'\xe8')
        # Padding only proposes an entry; Flow must independently reach its
        # complete terminals and signature() checks all instructions and masks.
        for pc, raw in ins.items():
            if raw != b'\xcc' and ins.get(pc-1) == b'\xcc':
                entries.add(pc)
        entries.update(pe.dword(slot) for slot in pe.relocations
                       if pe.section(slot) != '.text' and pe.section(pe.dword(slot)) == '.text')
        # A complete export jump wrapper attests its target as a separate body.
        # Otherwise the flow reader rightly refuses the intervening code gap.
        for entry in pe.exports:
            pc = entry
            if bytes(pe.data[pe.off(pc):pe.off(pc)+4]) == bytes.fromhex('558bec5d'):
                pc += 4
            raw = ins.get(pc, b'')
            if len(raw) == 5 and raw[:1] == b'\xe9':
                entries.add(pe_flow.relative(raw, pc))
        flows.append(pe_flow.Flow(game / name, pe, entries, ins))
    ops = StateOperands(images, [{}, {}], instructions, flows, [], None)
    ops.library_state = LibraryState(ops)
    cstrings = []
    for side, pe in enumerate(images):
        contracts = {}
        for address in {pe.dword(slot) for slot in pe.relocations}:
            if pe.section(address) == '.rdata':
                value = ops.library_state.cstring(side, address)
                if value is not None:
                    contracts[address] = len(value)
        cstrings.append(contracts)
    # Printable bytes alone cannot type an object: a UTF-16 string or a scalar
    # can have an early zero byte too. Only the complete instruction-derived
    # narrow-string consumer census supplies the terminator bound.
    certificate = Certificate(images, exports, cstring_contracts=cstrings,
        extent_contracts=certificate_extents(images), auxiliary_spans=(
            (0x100053f4, 0x100053a4, 4, 'detached guard marker pointer'),
            (0x10005400, 0x100053a8, 4, 'detached guard marker pointer')),
        readonly_size_pairs={'.rdata': (0x1858, 0x176f)}).run(audit=True)
    names = [{r['symbol']: r for r in records if r['symbol']} for records in inventories]
    programs = [Directory(Image(game / name)) for name in ('BF2.exe', 'bf2_w32ded.exe')]
    image_sha256 = {name: hashlib.sha256(pe.data).hexdigest() for name, pe in zip(
        INPUT_IMAGES, (*images, *(p.pe for p in programs)))}
    certificate['input_image_sha256'] = image_sha256
    rows = []
    for symbol in sorted(names[0].keys() | names[1].keys()):
        pair = [n.get(symbol) for n in names]
        row = dict(symbol=symbol)
        for label, record in zip(('client', 'dedicated'), pair):
            row.update({label + '_ordinal': record['ordinal'] if record else '',
                        label + '_address': hexes(record['address']) if record else '',
                        label + '_forwarder': record['forwarder'] if record else ''})
        row.update(result='not established', reason='', dependencies='[]', witness='')
        row['masked_body_comparison'] = ''
        for side, label in enumerate(('client', 'dedicated')):
            row[label + '_body_ranges'] = '[]'
            row[label + '_body_sha256'] = ''
        if not all(pair):
            row['reason'] = 'export missing from one library'
        elif any(r['forwarder'] for r in pair):
            row['reason'] = 'forwarded implementation not inspected'
        else:
            a, b = (r['address'] for r in pair)
            try:
                bodies = [f.body(x, 32768) for f, x in zip(flows, (a, b))]
                for side, (label, body) in enumerate(zip(('client', 'dedicated'), bodies)):
                    row[label + '_body_ranges'] = packed([(hexes(x), n) for x, n in body.ranges])
                    row[label + '_body_sha256'] = hashlib.sha256(b''.join(
                        read(images[side], x, n) for x, n in body.ranges)).hexdigest()
                reason = server_twins.compare(dict(address=hex(a), server=hex(b), size=str(bodies[0].size)),
                    *images, {a: bodies[0].ranges}, {b: bodies[1].ranges},
                    {pc: raw for pc, (raw, _) in bodies[0].instructions.items()},
                    {pc: raw for pc, (raw, _) in bodies[1].instructions.items()})
                row['masked_body_comparison'] = reason or 'equal prerequisite; referenced operands require proof'
            except ValueError as error:
                row['masked_body_comparison'] = 'not established: ' + str(error)
            ops.begin()
            try:
                ops.target(a, b, 'flow', 0)
                ops.commit()
                row['result'] = 'equal'
                row['dependencies'] = packed(ops.events)
            except ValueError as error:
                row['reason'] = str(error)
                witness = ops.origins.get(('callee', 'flow', a, b)) or ops.refusal_witness
                row['witness'] = packed(witness)
                # A missing extent/identity is not an observed code difference.
                if any(s in str(error) for s in ('masked bytes or masks differ', 'different read-only accessed bytes',
                                                'different read-only object bytes', 'different ordered switch')):
                    row['result'] = 'differs'
        for label, directory, module in zip(('client', 'dedicated'), programs, MODULES):
            slots = sorted(slot for slot, record in directory.slots.items()
                           if record['module'].lower() == module.lower() and record['symbol'] == symbol)
            row[label + '_program_imports'] = ';'.join(map(hexes, slots))
        rows.append(row)
    for row in rows:
        row.update(per_export_result=row['result'], per_export_reason=row['reason'],
                   certificate_result=certificate['result'])
        if certificate['result'] == 'equal':
            row.update(result='equal', reason='',
                       equality_basis='whole-image certificate',
                       dependencies=packed([['whole-image-certificate', *MODULES]]))
        else:
            row['equality_basis'] = 'per-export witness' if row['result'] == 'equal' else ''
    inventory = [dict(image=name, symbol=r['symbol'], ordinal=r['ordinal'],
                      address=hexes(r['address']), forwarder=r['forwarder'])
                 for name, records in zip(MODULES, inventories) for r in records]
    results = {r['symbol']: r for r in rows}
    imported = []
    for program, directory, module in zip(('BF2.exe', 'bf2_w32ded.exe'), programs, MODULES):
        for slot, record in sorted(directory.slots.items()):
            if record['module'].lower() == module.lower():
                result = results.get(record['symbol'], {})
                imported.append(dict(program=program, module=record['module'], slot=hexes(slot),
                    lookup_slot=hexes(record['lookup_slot']), descriptor=hexes(record['descriptor']),
                    symbol=record['symbol'], result=result.get('result', 'not established'),
                    reason=result.get('reason', 'no named export pair')))
    outputs = {'memory-library-pair.csv': csv_text(rows, tuple(rows[0])),
               'memory-library-certificate.json': json.dumps(certificate, indent=2) + '\n',
               'memory-library-exports.csv': csv_text(inventory, tuple(inventory[0])),
               'memory-library-program-imports.csv': csv_text(imported, tuple(imported[0])),
               'memory-library-inputs.json': json.dumps(dict(
                   image_sha256=image_sha256,
                   candidate_enabled=False), indent=2) + '\n'}
    objects = []
    for a in sorted(ops.library_state.references[0]):
        peers = ops.library_state.maps.get(a, ())
        b = next(iter(peers)) if len(peers) == 1 else None
        base_a, base_b = STATE_ALIASES.get(a, a), STATE_ALIASES.get(b, b)
        record = dict(kind='writable address alias' if a in STATE_ALIASES else 'writable state',
                      client_address=hexes(a), dedicated_address=hexes(b) if b else '',
                      client_object_base=hexes(base_a), dedicated_object_base=hexes(base_b) if b else '',
                      address_bias=a-base_a,
                      result='not established', reason='', extent='', initial_sha256='', dedicated_initial_sha256='',
                      reference_identity='', initial_bytes_equal='', extent_source='',
                      client_references=packed(sorted(ops.library_state.references[0][a])),
                      dedicated_references=packed(sorted(ops.library_state.references[1].get(b, ()))),
                      dependencies='[]')
        ops.begin()
        try:
            if b is None:
                raise ValueError('no unique library state candidate')
            ops.library_state.identity(a, b)
            record['reference_identity'] = 'complete local instruction positions; user proofs pending'
            size = ops.extent(0, base_a, indexed=True)
            record['extent'] = size
            record['extent_source'] = ('complete parent object '+hexes(STATE_ALIASES[a]) if a in STATE_ALIASES else
                'reset loop 1000246A: stride 8; terminal offset 0x13880' if a == 0x100076e0 else
                'adjacent independently identified object 0x1011F398' if a == 0x1011ef90 else
                'maximum direct scalar access width' if all(ops.memory_width(ops.instructions[0].texts.get(pc, ''), a)
                    for _, _, _, pc in ops.library_state.references[0][a]) else
                'next independently identified object address')
            record['initial_sha256'] = hashlib.sha256(ops.read(0, base_a, size)).hexdigest()
            record['dedicated_initial_sha256'] = hashlib.sha256(ops.read(1, base_b, size)).hexdigest()
            record['initial_bytes_equal'] = ops.read(0, base_a, size) == ops.read(1, base_b, size)
            ops.prove(('global', 'flow', a, b), 0)
            ops.commit()
            record.update(result='equal', reference_identity='complete instruction positions and user pair proofs',
                          dependencies=packed(ops.events))
        except ValueError as error:
            record['reason'] = str(error)
        objects.append(record)
    literal_pairs = set()
    for facts in ops.graph.values():
        for kind, _, a, b, _ in facts['events']:
            if kind in ('library-cstring-consumer', 'library-readonly-width', 'library-sentinel-table'):
                literal_pairs.add((kind, a, b))
    for kind, a, b in sorted(literal_pairs):
        if kind == 'library-cstring-consumer':
            size = len(ops.library_state.cstring(0, a))
            refs = [ops.library_state.string_uses[side].get(x, ()) for side, x in enumerate((a, b))]
        elif kind == 'library-readonly-width':
            size = 31
            refs = [[(0x10002268, 0x10002272, '7 dwords + word + byte')]]*2
        else:
            size = 72 - (a-0x10005280)
            refs = [[(0x10001b52, 0x10001b73, 'sentinel walker; count writers checked'),
                     (0x10001870, 197, 'EDI reset and count guards'),
                     (0x10001b40, 446, 'EBP-8 counter reset, reload, increment and count guards')]]*2
        objects.append(dict(kind=kind, client_address=hexes(a), dedicated_address=hexes(b),
            client_object_base=hexes(a), dedicated_object_base=hexes(b), address_bias=0,
            result='local bytes equal', reason='', extent=size,
            initial_sha256=hashlib.sha256(ops.read(0, a, size)).hexdigest(),
            dedicated_initial_sha256=hashlib.sha256(ops.read(1, b, size)).hexdigest(),
            reference_identity='read-only accessed width', initial_bytes_equal=True,
            extent_source=kind,
            client_references=packed(sorted(refs[0])), dedicated_references=packed(sorted(refs[1])),
            dependencies='[]'))
    outputs['memory-library-objects.csv'] = csv_text(objects, tuple(objects[0]))
    with (ROOT / 'tools/tracks/fixtures/memory-library-baseline.csv').open(newline='') as stream:
        baseline = {r['symbol']: r['result'] for r in csv.DictReader(stream)}
    holdout = [dict(symbol=r['symbol'], client_address=r['client_address'],
                    dedicated_address=r['dedicated_address'], judgment='pending',
                    dependencies=r['dependencies']) for r in rows
               if r['result'] == 'equal' and baseline.get(r['symbol']) != 'equal']
    outputs['memory-library-holdout.csv'] = csv_text(holdout,
        ('symbol', 'client_address', 'dedicated_address', 'judgment', 'dependencies'))
    if proof_context is not None:
        proof_context['operands'] = ops
        proof_context['certificate'] = certificate
        proof_context['image_sha256'] = image_sha256
    return rows, outputs


def provider_source(source):
    """Hash the complete candidate implementation and its provider constants."""
    module = ast.parse(source)
    selected = [node for node in module.body if
                isinstance(node, ast.ClassDef) and node.name == 'Candidate' or
                isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id in ('MODULES', 'INPUT_IMAGES') for t in node.targets)]
    if len(selected) not in (2, 3):
        raise ValueError('ambiguous candidate implementation')
    return hashlib.sha256(ast.dump(ast.Module(body=selected, type_ignores=[]), include_attributes=False).encode()).hexdigest()


def same_provider_decisions(old_records, new_records, domains):
    """Check the full finite import-identity domain, including absent imports."""
    # Reuse is a comparison of saved policies, never an admission. Image hashes
    # and the live certificate are checked separately before a cached run.
    def names(records):
        counts = collections.Counter(r['symbol'] for r in records)
        return {r['symbol'] for r in records if r.get('certificate_result') == 'equal' and
                r['result'] == 'equal' and counts[r['symbol']] == 1 and
                r['client_address'] and r['dedicated_address']}
    old, new = map(names, (old_records, new_records))
    def allows(names, left, right):
        return bool(left and right and (left[0].lower(), right[0].lower()) ==
                    tuple(n.lower() for n in MODULES) and left[1] == right[1] and
                    not left[1].startswith('#') and left[1] in names)
    for left in [None, *domains[0]]:
        for right in [None, *domains[1]]:
            if allows(old, left, right) != allows(new, left, right):
                return False
    return True


def reusable_dry_run(root, export_records, comparison, routes_digest):
    """Reuse only a committed complete proof with identical observable inputs.

    Export evidence may advance for names absent from one program. Exhaustive
    policy equality on both complete import directories proves that no program
    obligation changes. Any changed allocation permission forces a full run.
    """
    def committed(path):
        return subprocess.run(['git', 'show', 'HEAD:'+path], cwd=root,
            capture_output=True, text=True, check=True).stdout
    try:
        source = committed('tools/tracks/memory_library_pair.py')
        summary = json.loads(committed('docs/tracks/client/memory-library-dry-run.json'))
        records_text = committed('docs/tracks/client/memory-library-pair.csv')
        result = committed('docs/tracks/client/memory-library-dry-run.csv')
        images = json.loads(committed('docs/tracks/client/memory-library-inputs.json'))['image_sha256']
        # The original result predates the result-digest field. Its exact
        # committed certificate is retained; every subsequent result binds it.
        result_digest = summary.get('result_sha256', 'c6a59f87accdb76c099e86edda98578fcf990a1801d6780422b064ba39d6b665')
        if (set(images) != {*MODULES, 'BF2.exe', 'bf2_w32ded.exe'} or
                summary['comparison_sha256'] != comparison or summary['disabled_routes_sha256'] != routes_digest or
                summary['policy_sha256'] != hashlib.sha256(source.encode()).hexdigest() or
                summary['export_evidence_sha256'] != hashlib.sha256(records_text.encode()).hexdigest() or
                result_digest != hashlib.sha256(result.encode()).hexdigest() or
                not summary['candidate_enabled_in_dry_run'] or summary['admission_policy_enabled'] or
                not summary['admission_artifacts_unchanged'] or
                provider_source(source) != provider_source(Path(__file__).read_text())):
            return None
        with (root / 'docs/tracks/client/twin-routes.csv').open(newline='') as stream:
            routes = {r['address']: r for r in csv.DictReader(stream)}
        cached_rows = list(csv.DictReader(io.StringIO(result)))
        if (len({r['address'] for r in cached_rows}) != len(cached_rows) or
                any(r['address'] not in routes or r['server'] != routes[r['address']]['server'] or
                    r['disabled_failure'] != routes[r['address']]['reason'] for r in cached_rows)):
            return None
        effects = collections.Counter(r['effect'] for r in cached_rows)
        lost = sum(r['effect'] == 'next first failure' and bool(routes[r['address']]['route']) for r in cached_rows)
        passing = sum(bool(r['route']) for r in routes.values())
        if (summary['candidates'] != len(routes) or summary['disabled_passing'] != passing or
                summary['direct_releases'] != effects['direct'] or summary['cascade_releases'] != effects['cascade'] or
                summary['changed_first_failures'] != effects['next first failure'] or
                summary['candidate_passing'] != passing+effects['direct']+effects['cascade']-lost):
            return None
        game = input_path(None, 'BF2_RETAIL_GAME_DIR')
        if any(hashlib.sha256((game / name).read_bytes()).hexdigest() != digest for name, digest in images.items()):
            return None
        directories = [Directory(Image(game / name)) for name in ('BF2.exe', 'bf2_w32ded.exe')]
        domains = [sorted({directory.identity(slot) for slot in directory.slots}) for directory in directories]
        old_records = list(csv.DictReader(io.StringIO(records_text)))
        if not same_provider_decisions(old_records, export_records, domains):
            return None
        summary.update(policy_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
            export_evidence_sha256=hashlib.sha256(csv_text(export_records, tuple(export_records[0])).encode()).hexdigest(),
            result_sha256=hashlib.sha256(result.encode()).hexdigest(),
            provider_policy_source_sha256=provider_source(Path(__file__).read_text()),
            provider_domain_sha256=hashlib.sha256(packed(domains).encode()).hexdigest(),
            verification='reused complete committed proof: images, comparison inputs and every import-policy decision identical')
        return {'memory-library-dry-run.csv': result,
                'memory-library-dry-run.json': json.dumps(summary, indent=2)+'\n'}
    except (OSError, KeyError, ValueError, TypeError, subprocess.CalledProcessError):
        return None


def own_provider_reference(pe, items, module):
    """Include register-loaded IAT references as well as direct import calls."""
    for pc, raw, _ in items:
        begin = bisect_left(pe.relocations, pc)
        end = bisect_left(pe.relocations, pc+len(raw))
        for slot in pe.relocations[begin:end]:
            if slot+4 <= pc+len(raw) and pe.imports.get(pe.dword(slot), '').partition('!')[0].lower() == module.lower():
                return True
    return False


def dry_run(root, export_records, *, reuse_identical_policy=False, assume_certificate=False):
    import csv
    from client_ledger import load_ledger
    from twin_operands import input_digest
    directory = root / 'docs/tracks/client'
    def read(name):
        with (directory / name).open(newline='') as stream:
            return list(csv.DictReader(stream))
    snapshot = {p: hashlib.sha256(p.read_bytes()).hexdigest() for p in directory.iterdir() if p.is_file()}
    certificate_status = sorted({r.get('certificate_result', 'not inspected') for r in export_records})
    if assume_certificate and certificate_status != ['equal']:
        raise ValueError('counterfactual requires a live equal memory certificate')
    if reuse_identical_policy and not assume_certificate:
        reused = reusable_dry_run(root, export_records, input_digest(root, load_ledger(directory / 'ledger.csv')),
                                  snapshot[directory / 'twin-routes.csv'])
        if reused is not None:
            if any(hashlib.sha256(p.read_bytes()).hexdigest() != digest for p, digest in snapshot.items()):
                raise ValueError('dry run changed a proof or admission artifact')
            return reused
    baseline = {r['address']: r for r in read('twin-routes.csv')}
    ledger = load_ledger(directory / 'ledger.csv')
    addresses = set(baseline)
    rows = [r for r in ledger if r['address'] in addresses]
    context = {}
    game = input_path(None, 'BF2_RETAIL_GAME_DIR')
    candidate = Candidate.live(root, game, [Image(game / name) for name in INPUT_IMAGES[2:]])
    server_twins.verify(root, rows, ledger=ledger, source_bodies=read('bodies.csv'),
        proof_context=context, publish=False, memory_library_candidate=candidate)
    if any(hashlib.sha256(p.read_bytes()).hexdigest() != digest for p, digest in snapshot.items()):
        raise ValueError('dry run changed a proof or admission artifact')
    ops = context['operands']
    released, changed = [], []
    direct = cascade = 0
    for row in context['records']:
        prior = baseline[row['address']]
        if bool(row['route']) and not prior['route']:
            spans = row['client_ranges'] or ops.ranges[0].get(int(row['address'], 16), [])
            own_import = own_provider_reference(ops.images[0], ops.export_items(0, spans), 'Memory.dll')
            kind = 'direct' if own_import else 'cascade'
            direct += kind == 'direct'
            cascade += kind == 'cascade'
            released.append(dict(address=row['address'], server=row['server'], effect=kind,
                                 disabled_failure=prior['reason'], candidate_failure=''))
        elif not row['route'] and prior['reason'] != row['reason']:
            changed.append(dict(address=row['address'], server=row['server'], effect='next first failure',
                                disabled_failure=prior['reason'], candidate_failure=row['reason']))
    # Include the four allocation wrappers and other provider rows even when
    # their first refusal does not move: zero release is evidence too.
    triage = read('twin-difference-triage.csv')
    concerned = {r['address'] for r in triage if 'different providers' in r['state']}
    current = {r['address']: r for r in context['records']}
    listed = {r['address'] for r in released + changed}
    for address in sorted(concerned - listed):
        row = current[address]
        changed.append(dict(address=address, server=row['server'], effect='refused' if not row['route'] else 'passes disabled policy',
                            disabled_failure=baseline[address]['reason'], candidate_failure=row['reason']))
    records = released + changed
    summary = dict(candidate_enabled_in_dry_run=True, admission_policy_enabled=False,
        provider_equality_assumed=assume_certificate, certificate_status=certificate_status,
        comparison_sha256=input_digest(root, ledger), policy_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        export_evidence_sha256=hashlib.sha256(csv_text(export_records, tuple(export_records[0])).encode()).hexdigest(),
        disabled_routes_sha256=snapshot[directory / 'twin-routes.csv'],
        candidates=len(rows), disabled_passing=sum(bool(r['route']) for r in baseline.values()),
        candidate_passing=sum(bool(r['route']) for r in context['records']), direct_releases=direct,
        cascade_releases=cascade, changed_first_failures=sum(r['effect'] == 'next first failure' for r in changed),
        admission_artifacts_unchanged=True)
    result = csv_text(records, ('address', 'server', 'effect', 'disabled_failure', 'candidate_failure'))
    summary.update(result_sha256=hashlib.sha256(result.encode()).hexdigest(), verification='complete program recheck')
    outputs = {'memory-library-dry-run.csv': result,
               'memory-library-dry-run.json': json.dumps(summary, indent=2) + '\n',
               'memory-library-dry-run-holdout.csv': csv_text(
                   [dict(r, judgment='pending') for r in released],
                   ('address', 'server', 'effect', 'disabled_failure', 'candidate_failure', 'judgment'))}
    if assume_certificate:
        outputs = {name.replace('memory-library-dry-run', 'memory-library-assumed-dry-run'): content
                   for name, content in outputs.items()}
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--dry-run', action='store_true', help='run candidate proofs without publishing admissions')
    parser.add_argument('--assume-certificate', action='store_true',
                        help='separate counterfactual dry run assuming every named provider export equal')
    parser.add_argument('--reuse-identical-policy', action='store_true',
                        help='reuse a committed dry-run proof only with identical inputs and complete import-policy decisions')
    args = parser.parse_args()
    records, outputs = compare(input_path(None, 'BF2_RETAIL_GAME_DIR'))
    if args.assume_certificate and not args.dry_run:
        parser.error('--assume-certificate requires --dry-run')
    if args.dry_run:
        outputs.update(dry_run(ROOT, records, reuse_identical_policy=args.reuse_identical_policy,
                               assume_certificate=args.assume_certificate))
    valid = True
    for name, content in outputs.items():
        path = ROOT / 'docs/tracks/client' / name
        if args.check:
            if not path.exists() or path.read_text() != content:
                print('stale: ' + name)
                valid = False
        else:
            path.write_text(content)
    return 0 if valid else 1


if __name__ == '__main__':
    raise SystemExit(main())
