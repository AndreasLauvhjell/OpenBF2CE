"""Synthetic metadata controls; these fixtures make no recovery claims."""
import unittest

from pe_data import Evidence
from server_twins import Instructions
import test_twin_operands as fixtures
from pe_flow import Body
from unittest.mock import Mock


class Metadata(unittest.TestCase):
    def setUp(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        self.ops = fixture.ops
        self.images = fixture.images

    def word(self, side, offset, value, relocated=False):
        image = self.images[side]
        image.data[offset:offset+4] = value.to_bytes(4, 'little')
        if relocated:
            image.relocations.append(image.base + offset)
            image.relocations.sort()

    def descriptor(self, side, offset=0x2000):
        image = self.images[side]
        self.word(side, offset, image.base+0x1040, True)
        image.data[offset+8:offset+17] = b'.?AVT@@\0\0'
        return image.base + offset

    def table(self, side, offset=0x1020, displacement=0):
        image = self.images[side]
        base = image.base
        td = self.descriptor(side)
        col, chd, arr, bcd = (base+x for x in (0x1100, 0x1140, 0x1180, 0x11a0))
        self.word(side, offset-4, col, True)
        self.word(side, offset, base+0x100, True)
        self.word(side, offset+4, base+0x100, True)
        for x, value, reloc in ((0x1104, displacement, False), (0x110c, td, True), (0x1110, chd, True),
                                (0x1148, 1, False), (0x114c, arr, True), (0x1180, bcd, True),
                                (0x11a0, td, True), (0x11ac, 0xffffffff, False)):
            self.word(side, x, value, reloc)
        return base + offset

    def test_complete_rtti_bounds_and_offset_identity(self):
        heads = [self.table(side, displacement=side*4) for side in (0, 1)]
        tables = [Evidence(self.ops, side).rtti_tables()[head] for side, head in enumerate(heads)]
        self.assertEqual([r['size'] for r in tables], [8, 8])
        self.assertEqual([r['name'] for r in tables], ['.?AVT@@'] * 2)
        self.assertNotEqual(tables[0]['offset'], tables[1]['offset'])

    def refresh(self):
        self.ops.cache.clear()
        self.ops.data_evidence = [Evidence(self.ops, side) for side in (0, 1)]
        for e in self.ops.data_evidence:
            e.rtti_tables()
        self.ops.begin()

    def test_same_type_name_at_different_subobject_offsets_refuses(self):
        heads = [self.table(side, displacement=side*4) for side in (0, 1)]
        self.refresh()
        with self.assertRaisesRegex(ValueError, 'different RTTI identity'):
            self.ops.data(*heads, ('', ''), 'flow', 0)

    def test_unequal_tables_and_truncated_metadata_refuse(self):
        heads = [self.table(side) for side in (0, 1)]
        self.word(1, 0x1024, 0)
        self.refresh()
        with self.assertRaisesRegex(ValueError, 'different leading code-slot counts'):
            self.ops.data(*heads, ('', ''), 'flow', 0)
        self.images[1].relocations.remove(self.images[1].base+0x1180)
        self.refresh()
        with self.assertRaisesRegex(ValueError, 'incomplete RTTI'):
            self.ops.data(*heads, ('', ''), 'flow', 0)

    def test_swapped_slots_refuse_even_with_matching_rtti(self):
        heads = [self.table(side) for side in (0, 1)]
        for side, image in enumerate(self.images):
            target = image.base+0x200
            self.word(side, 0x1024, target, True)
            # A duplicate relocation is not an extra physical relocation word.
            image.relocations = sorted(set(image.relocations))
            code = bytes.fromhex('b801000000c3')
            image.data[0x200:0x206] = code
            ret = image.base+0x100
            bodies = {ret: Body(ret, {ret: (b'\xc3', 'ret')}, [(ret, 1)], [], []),
                target: Body(target, {target: (code[:5], 'mov eax, 0x1'), target+5: (b'\xc3', 'ret')},
                             [(target, 6)], [], [])}
            self.ops.flows[side] = Mock(body=Mock(side_effect=lambda a, budget, bodies=bodies: bodies[a]),
                                       return_cleanup=Mock(return_value=0))
        self.refresh()
        self.ops.data(*heads, ('', ''), 'flow', 0)
        self.assertTrue(any(e[0] == 'rtti-vtable' for e in self.ops.events))
        image = self.images[1]
        self.word(1, 0x1020, image.base+0x200)
        self.word(1, 0x1024, image.base+0x100)
        self.refresh()
        with self.assertRaisesRegex(ValueError, 'unproven callee counterpart'):
            self.ops.data(*heads, ('', ''), 'flow', 0)

    def test_missing_or_truncated_hierarchy_never_attests_a_bound(self):
        head = self.table(0)
        self.word(0, 0x1148, 513)
        self.assertNotIn(head, Evidence(self.ops, 0).rtti_tables())
        self.word(0, 0x1148, 1)
        self.images[0].relocations.remove(self.images[0].base+0x1180)
        self.assertNotIn(head, Evidence(self.ops, 0).rtti_tables())

    def test_adjacent_tables_end_before_the_next_locator(self):
        head = self.table(0)
        self.word(0, 0x1028, self.images[0].base+0x1100, True)
        self.word(0, 0x102c, self.images[0].base+0x100, True)
        tables = Evidence(self.ops, 0).rtti_tables()
        self.assertEqual(tables[head]['size'], 8)
        self.assertEqual(tables[head+12]['size'], 4)

    def test_unrelocated_tail_and_unreadable_tail_refuse(self):
        head = self.table(0)
        self.images[0].relocations.remove(head+4)
        self.assertNotIn(head, Evidence(self.ops, 0).rtti_tables())
        self.images[0].relocations.append(head+4)
        original = self.ops.read
        self.ops.read = lambda side, address, size: (_ for _ in ()).throw(ValueError('truncated')) if address == head+8 else original(side, address, size)
        self.assertNotIn(head, Evidence(self.ops, 0).rtti_tables())

    def throw(self, side):
        image = self.images[side]
        base = image.base
        td = self.descriptor(side)
        for offset, value, relocated in ((0x120c, base+0x1240, True), (0x1240, 1, False),
                (0x1244, base+0x1280, True), (0x1284, td, True), (0x128c, 0xffffffff, False),
                (0x1294, 16, False)):
            self.word(side, offset, value, relocated)
        ins = Instructions()
        for offset, raw, text in ((0x100, b'\x68'+(base+0x1200).to_bytes(4, 'little'), 'push '+hex(base+0x1200)),
                                  (0x105, bytes.fromhex('8d4df0'), 'lea ecx, [ebp - 0x10]'),
                                  (0x108, b'\x51', 'push ecx'),
                                  (0x109, b'\xff\x15'+(base+0x1380).to_bytes(4, 'little'), 'call dword ptr ['+hex(base+0x1380)+']')):
            ins[base+offset], ins.texts[base+offset] = raw, text
        image.relocations.append(base+0x101)
        image.relocations.sort()
        image.imports[base+0x1380] = 'MSVCR71.dll!_CxxThrowException'
        return td, ins

    def test_consumed_throw_metadata_attests_the_complete_type_name(self):
        td, ins = self.throw(0)
        records = Evidence(self.ops, 0).exception_descriptors(ins)
        self.assertEqual(records[td]['name'], '.?AVT@@')
        self.assertEqual(records[td]['size'], 16)
        # Another adjacent object's bytes are outside this record's format.
        self.images[0].data[0x2010] = 255
        self.assertEqual(Evidence(self.ops, 0).exception_descriptors(ins)[td]['size'], 16)

    def test_a_single_user_or_partial_metadata_is_no_type_identity(self):
        td, ins = self.throw(0)
        self.images[0].imports.clear()
        self.assertEqual(Evidence(self.ops, 0).exception_descriptors(ins), {})
        self.images[0].imports[self.images[0].base+0x1380] = 'MSVCR71.dll!_CxxThrowException'
        self.images[0].relocations.remove(self.images[0].base+0x1244)
        self.assertEqual(Evidence(self.ops, 0).exception_descriptors(ins), {})

    def crc(self):
        image = self.images[0]
        image.data.extend(b'\0' * 0x4000)
        image.extents['.rdata'] = (image.base+0x1000, 0x4000, 0x1000, 0x4000)
        values = list(range(2048))
        source = 'crc_table[TBLS][256] = {' + ','.join(f'0x{x:08x}UL' for x in values) + '};'
        image.data[0x1000:0x3000] = b''.join(x.to_bytes(4, 'little') for x in values)
        ins = Instructions()
        ins[image.base+0x100] = b'\xb8' + (image.base+0x1000).to_bytes(4, 'little')
        ins[image.base+0x105] = b'\xc3'
        image.data[0x100:0x106] = ins[image.base+0x100] + b'\xc3'
        self.ops.ranges[0][image.base+0x100] = [(image.base+0x100, 6)]
        image.relocations.append(image.base+0x101)
        return image, source, ins

    def test_upstream_crc_array_needs_every_word_and_complete_getter(self):
        image, source, ins = self.crc()
        records = Evidence(self.ops, 0).zlib_tables(source, ins)
        self.assertEqual(len(records), 8)
        self.assertEqual(records[image.base+0x1400]['index'], 1)
        self.assertEqual(records[image.base+0x1400]['size'], 1024)
        image.data[0x2fff] ^= 1
        self.assertEqual(Evidence(self.ops, 0).zlib_tables(source, ins), {})
        image.data[0x2fff] ^= 1
        ins[image.base+0x105] = b'\x90'
        self.assertEqual(Evidence(self.ops, 0).zlib_tables(source, ins), {})

    def test_crc_adjacent_bytes_do_not_extend_or_truncate_the_upstream_array(self):
        image, source, ins = self.crc()
        image.data[0x3000:0x3004] = b'tail'
        self.assertEqual(len(Evidence(self.ops, 0).zlib_tables(source, ins)), 8)
        image.relocations.append(image.base+0x2000)
        self.assertEqual(Evidence(self.ops, 0).zlib_tables(source, ins), {})


if __name__ == '__main__':
    unittest.main()
