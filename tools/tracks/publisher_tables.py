"""[CHOSEN, not recovered] Closed publisher proofs for bounded adjacent tables.

No program admission uses these diagnostic certificates. A successor must already
have its complete publisher/slot proof; its proof remains an outgoing dependency.
Every publisher is compared in full, including all operands, rather than accepted
from counterpart identity alone.
"""
from bisect import bisect_left
import collections
import hashlib

from memory_library_pair import StrictOperands
from twin_operands import Operands
from twin_root_evidence import Context


ADJACENT_TABLES = tuple((0x91f1c8+n, 0x801b70+n) for n in (0, 16, 32, 48, 64))


def closed_positions(left, right):
    """Require nonempty, one-to-one correspondence of every store position."""
    if not left or len(left) != len(set(left)) or len(right) != len(set(right)) or set(left) != set(right):
        raise ValueError('incomplete publisher instruction-position correspondence')


def boundary(ends, size, descriptions, settled):
    if size <= 0 or size % 4 or any(d['candidate_slot_count']*4 != size for d in descriptions):
        raise ValueError('different publisher-table widths')
    code = [d['boundary_word_target_section'] == '.text' for d in descriptions]
    if any(code):
        if not all(code) or tuple(ends) not in settled:
            raise ValueError('adjacent publisher table is not settled')
        return tuple(ends)
    if (descriptions[0]['boundary_word_value'] != descriptions[1]['boundary_word_value'] or
            descriptions[0]['boundary_word_relocated'] != descriptions[1]['boundary_word_relocated']):
        raise ValueError('different non-code publisher-table boundary')
    return None


def complete_observation(description):
    publishers = description['publications']
    sites = [r['site'] for r in publishers]
    if (not publishers or len(sites) != len(set(sites)) or
            set(sites) != {r['site'] for r in description['address_uses']} or
            len(description['address_uses']) != len(sites) or
            description['data_address_references'] or description['undecoded_code_address_relocations'] or
            not description['candidate_slots_are_relocated_entries'] or
            any(not r['exported_owner'] for r in publishers)):
        raise ValueError('publisher census contains an unproved user or escape')


class PublisherTables(Operands):
    def __init__(self, *args, **kwargs):
        self.publisher_certificates = {}
        self.settled_publisher_tables = set()
        super().__init__(*args, **kwargs)

    def object(self, a, b, route):
        certificate = self.publisher_certificates.get((a, b))
        if certificate is None:
            return super().object(a, b, route)
        successor = certificate['successor']
        if successor is not None:
            key = ('object', 'flow', *successor)
            cached = self.cache.get(key)
            if successor not in self.settled_publisher_tables or cached is None or cached[0]:
                raise ValueError('adjacent publisher table is not settled')
            self.prove(key, 0)
        self.object_bytes(a, b, certificate['size'], route, 0)
        for x, y in certificate['publishers']:
            # Inline the complete body into this obligation. A source/caller
            # identity fallback cannot replace a failed publisher body.
            StrictOperands.callee(self, route, x, y)
        self.events.append(('closed-publisher-table', route, a, b, 0))

    def publisher_certificate(self, pair, descriptions):
        ends = tuple(int(d['candidate_end'], 16) for d in descriptions)
        sizes = [end-start for start, end in zip(pair, ends)]
        if sizes[0] != sizes[1]:
            raise ValueError('different publisher-table widths')
        successor = boundary(ends, sizes[0], descriptions, self.settled_publisher_tables)
        for side, (end, description) in enumerate(zip(ends, descriptions)):
            pe = self.images[side]
            if (pe.dword(end) != int(description['boundary_word_value'], 16) or
                    pe.section(pe.dword(end)) != description['boundary_word_target_section'] or
                    (end in self.relocations[side]) != description['boundary_word_relocated']):
                raise ValueError('publisher-table boundary observation changed')
        maps = [collections.defaultdict(set), collections.defaultdict(set)]
        for row in self.ledger:
            if row.get('kind') in ('same', 'diff', 'minor') and row['server']:
                a, b = int(row['address'], 16), int(row['server'], 16)
                maps[0][a].add(b)
                maps[1][b].add(a)
        positions, publishers, witnesses = [], set(), []
        for side, (head, description) in enumerate(zip(pair, descriptions)):
            complete_observation(description)
            keys, relocations = [], set()
            if [int(s['slot'], 16) for s in description['candidate_slots']] != list(range(head, ends[side], 4)):
                raise ValueError('incomplete publisher-table slot census')
            for slot in description['candidate_slots']:
                address, target = int(slot['slot'], 16), int(slot['target'], 16)
                if (address not in self.relocations[side] or self.images[side].dword(address) != target or
                        self.images[side].section(target) != '.text' or target not in self.flows[side].entries):
                    raise ValueError('publisher table has an unproved slot')
            for publication in description['publications']:
                pc, owner = (int(publication[k], 16) for k in ('site', 'exported_owner'))
                peers = maps[side].get(owner, ())
                if len(peers) != 1:
                    raise ValueError('publisher has no unique candidate counterpart')
                peer = next(iter(peers))
                if maps[1-side].get(peer) != {owner}:
                    raise ValueError('publisher counterpart mapping is not one-to-one')
                owners = (owner, peer) if side == 0 else (peer, owner)
                body = self.flows[side].body(owner, 32768)
                pcs = sorted(body.instructions)
                if pc not in body.instructions:
                    raise ValueError('publisher reference is outside its complete body')
                raw, text = body.instructions[pc]
                slot = pc+len(raw)-4
                operands = self.images[side].relocations[
                    bisect_left(self.images[side].relocations, pc):
                    bisect_left(self.images[side].relocations, pc+len(raw))]
                if (raw[:1] != b'\xc7' or slot not in operands or
                        int.from_bytes(raw[-4:], 'little') != head or text != publication['instruction']):
                    raise ValueError('publisher store instruction changed')
                keys.append((*owners, pcs.index(pc), operands.index(slot), slot-pc))
                relocations.add(slot)
                publishers.add(owners)
                witnesses.append(dict(image=side, owner=f'0x{owner:08X}', site=f'0x{pc:08X}',
                    position=keys[-1], bytes=raw.hex(), ranges=body.ranges,
                    body_sha256=hashlib.sha256(b''.join(self.read(side, start, n)
                        for start, n in body.ranges)).hexdigest()))
            if relocations != {int(x, 16) for x in description['code_address_relocations']}:
                raise ValueError('publisher table has an unpaired code reference')
            positions.append(keys)
        closed_positions(*positions)
        return dict(size=sizes[0], successor=successor, publishers=sorted(publishers),
                    descriptions=descriptions, positions=witnesses)

    def settle_publisher_tables(self):
        contexts = [Context(flow.path, ranges, {pair[side] for pair in ADJACENT_TABLES}, {})
                    for side, (flow, ranges) in enumerate(zip(self.flows, self.ranges))]
        if any(context.pe.data != image.data for context, image in zip(contexts, self.images)):
            raise ValueError('publisher census image changed')
        records = []
        for pair in reversed(ADJACENT_TABLES):
            descriptions = [c.table(x) for c, x in zip(contexts, pair)]
            row = dict(address=f'0x{pair[0]:08X}', server=f'0x{pair[1]:08X}', result='not established',
                       judgment='', reason='', evidence=descriptions, dependencies=[])
            self.begin()
            try:
                certificate = self.publisher_certificate(pair, descriptions)
                self.publisher_certificates[pair] = certificate
                self.cache = {k: v for k, v in self.cache.items() if not v[0] and k != ('object', 'flow', *pair)}
                self.prove(('object', 'flow', *pair), 0)
                self.commit()
                self.settled_publisher_tables.add(pair)
                row.update(result='equal', judgment='pending', evidence=certificate, dependencies=self.events)
            except ValueError as error:
                row['reason'] = str(error)
            records.append(row)
        return records
