"""Synthetic closed-table controls; no fixture admits an engine body."""
import copy
import unittest
from unittest.mock import patch

from publisher_tables import PublisherTables, boundary, closed_positions, complete_observation
import pe_flow
import server_twins
import test_twin_operands as fixtures


class ClosedTableControls(unittest.TestCase):
    def fixture(self, changed_publisher=False, changed_slot=False):
        images, instructions, flows, ranges, descriptions = [], [], [], [], []
        for side, owner in enumerate((0x1100, 0x1200)):
            pe = fixtures.Image(0x1000)
            pe.dword = lambda address, pe=pe: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
            ins = server_twins.Instructions()
            items = [(owner, bytes.fromhex('c70100200000'), 'mov dword ptr [ecx], 0x2000')]
            end = owner+6
            if side and changed_publisher:
                items.append((end, b'\x40', 'inc eax'))
                end += 1
            items.extend(((end, b'\xc3', 'ret'),
                          (0x1300, bytes([0xb0, 2 if side and changed_slot else 1]),
                           'mov al, 0x2' if side and changed_slot else 'mov al, 0x1'),
                          (0x1302, b'\xc3', 'ret')))
            for pc, raw, spelling in items:
                pe.data[pe.off(pc):pe.off(pc)+len(raw)] = raw
                ins[pc], ins.texts[pc] = raw, spelling
            pe.data[pe.off(0x2000):pe.off(0x2000)+8] = bytes.fromhex('0013000078563412')
            pe.relocations = [owner+2, 0x2000]
            rs = {owner: [(owner, end-owner+1)], 0x1300: [(0x1300, 3)]}
            images.append(pe)
            instructions.append(ins)
            ranges.append(rs)
            flows.append(pe_flow.Flow('unused', pe, rs, ins))
            publication = dict(site=hex(owner), exported_owner=hex(owner), instruction=items[0][2])
            descriptions.append(dict(publications=[publication], address_uses=[publication],
                data_address_references=[], undecoded_code_address_relocations=[],
                code_address_relocations=[hex(owner+2)], candidate_slots_are_relocated_entries=True,
                candidate_slots=[dict(slot='0x2000', target='0x1300')], candidate_slot_count=1,
                candidate_end='0x2004', boundary_word_value='0x12345678',
                boundary_word_relocated=False, boundary_word_target_section=None))
        ledger = [dict(address='0x1100', server='0x1200', kind='same')]
        ops = PublisherTables(images, ranges, instructions, flows, ledger, None)
        return ops, descriptions

    def prove_fixture(self, ops, descriptions):
        pair = (0x2000, 0x2000)
        ops.publisher_certificates[pair] = ops.publisher_certificate(pair, descriptions)
        ops.begin()
        ops.prove(('object', 'flow', *pair), 0)
        ops.commit()

    def test_complete_table_includes_the_actual_publisher_and_slot_bodies(self):
        ops, descriptions = self.fixture()
        self.prove_fixture(ops, descriptions)
        self.assertIn(('callee-body', 'flow', 0x1100, 0x1200, 0), ops.events)
        for changed in ('changed_publisher', 'changed_slot'):
            ops, descriptions = self.fixture(**{changed: True})
            if changed == 'changed_publisher':
                ops.correspondence.alternative = lambda *args, **kwargs: ('b', 'synthetic source identity')
            # Even a claimed source identity cannot replace the publisher's
            # failed complete body under this object-root obligation.
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                self.prove_fixture(ops, descriptions)

    def test_raw_bounds_slots_references_and_candidate_bijections_refuse(self):
        for change in ('boundary', 'slot byte', 'slot missing', 'extra reference', 'owner', 'candidate'):
            ops, descriptions = self.fixture()
            if change in ('boundary', 'slot byte'):
                address = 0x2004 if change == 'boundary' else 0x2000
                ops.images[1].data[ops.images[1].off(address)] ^= 1
            elif change == 'slot missing':
                descriptions[1]['candidate_slots'] = []
            elif change == 'extra reference':
                descriptions[1]['code_address_relocations'].append('0x1280')
            elif change == 'owner':
                descriptions[1]['publications'][0]['exported_owner'] = '0x1300'
            else:
                ops.ledger.append(dict(address='0x1100', server='0x1300', kind='same'))
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.prove_fixture(ops, descriptions)

    def descriptions(self, code=False):
        return [dict(candidate_slot_count=4, boundary_word_target_section='.text' if code else None,
                     boundary_word_value='0x1234', boundary_word_relocated=False) for _ in range(2)]

    def test_boundary_requires_equal_width_and_a_settled_successor(self):
        ends = (0x2010, 0x3010)
        self.assertIsNone(boundary(ends, 16, self.descriptions(), set()))
        self.assertEqual(boundary(ends, 16, self.descriptions(True), {ends}), ends)
        with self.assertRaisesRegex(ValueError, 'not settled'):
            boundary(ends, 16, self.descriptions(True), set())
        for field, value in (('candidate_slot_count', 5), ('boundary_word_value', '0x5678'),
                             ('boundary_word_relocated', True), ('boundary_word_target_section', '.text')):
            descriptions = self.descriptions()
            descriptions[1][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                boundary(ends, 16, descriptions, set())

    def test_missing_extra_and_crosswise_positions_refuse(self):
        a = (0x1100, 0x1200, 3, 0, 2)
        b = (0x1120, 0x1220, 4, 0, 2)
        closed_positions([a, b], [b, a])
        for right in ([], [a], [a, b, b], [a, (*b[:2], 3, 0, 2)],
                      [(a[0], b[1], *a[2:]), (b[0], a[1], *b[2:])]):
            with self.subTest(right=right), self.assertRaises(ValueError):
                closed_positions([a, b], right)

    def test_every_user_must_be_a_known_publisher(self):
        observation = dict(publications=[dict(site='0x1100', exported_owner='0x1100')],
            address_uses=[dict(site='0x1100')], data_address_references=[],
            undecoded_code_address_relocations=[], candidate_slots_are_relocated_entries=True)
        complete_observation(observation)
        for mutate in ('missing', 'extra', 'owner', 'data', 'undecoded', 'slots', 'duplicate'):
            changed = copy.deepcopy(observation)
            if mutate == 'missing':
                changed['publications'] = []
            elif mutate == 'extra':
                changed['address_uses'].append(dict(site='0x1120'))
            elif mutate == 'owner':
                changed['publications'][0]['exported_owner'] = ''
            elif mutate == 'data':
                changed['data_address_references'] = ['0x3000']
            elif mutate == 'undecoded':
                changed['undecoded_code_address_relocations'] = ['0x1140']
            elif mutate == 'duplicate':
                changed['publications'].append(changed['publications'][0])
            else:
                changed['candidate_slots_are_relocated_entries'] = False
            with self.subTest(mutate=mutate), self.assertRaises(ValueError):
                complete_observation(changed)

    def test_successor_dependency_and_failed_publisher_cannot_be_skipped(self):
        pair, successor = (0x2000, 0x3000), (0x2010, 0x3010)
        ops = PublisherTables.__new__(PublisherTables)
        ops.publisher_certificates = {pair: dict(size=16, successor=successor, publishers=[(0x1100, 0x1200)])}
        ops.settled_publisher_tables = {successor}
        key = ('object', 'flow', *successor)
        ops.cache, ops.events = {key: ('', ())}, []
        calls = []
        ops.prove = lambda key, depth: calls.append(key)
        ops.object_bytes = lambda *args: None
        with patch('publisher_tables.StrictOperands.callee') as publisher:
            ops.object(*pair, 'flow')
            publisher.assert_called_once_with(ops, 'flow', 0x1100, 0x1200)
        self.assertEqual(calls, [key])
        for cache in ({}, {key: ('writable global mapping conflict', ())}):
            ops.cache = cache
            with self.subTest(cache=cache), self.assertRaisesRegex(ValueError, 'not settled'):
                ops.object(*pair, 'flow')
        ops.cache = {key: ('', ())}
        with patch('publisher_tables.StrictOperands.callee', side_effect=ValueError('different publisher body')):
            with self.assertRaisesRegex(ValueError, 'different publisher body'):
                ops.object(*pair, 'flow')


if __name__ == '__main__':
    unittest.main()
