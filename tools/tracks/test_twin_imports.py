"""Synthetic import identity controls; no provider implementation is assumed."""
import struct
from types import SimpleNamespace
import unittest

from pe_flow import Body
import server_twins
from test_server_twins import Image as CodeImage
import test_twin_operands as operand_fixtures
from twin_routes import matching_switches
from twin_imports import Directory, terminal_pair
from twin_root_evidence import selected_differences, waiters


def image(module=b'API.dll', symbol=b'entry', ordinal=None, delay=False):
    data = bytearray(0x1000)
    struct.pack_into('<I', data, 0x3c, 0x80)
    struct.pack_into('<H', data, 0x84, 0x14c)
    optional = 0x98
    struct.pack_into('<H', data, optional, 0x10b)
    struct.pack_into('<I', data, optional + 92, 16)
    struct.pack_into('<II', data, optional + 96 + 12 * 8, 0x400, 8)
    if delay:
        struct.pack_into('<II', data, optional + 96 + 13 * 8, 0x200, 64)
        struct.pack_into('<8I', data, 0x200, 1, 0x300, 0, 0x400, 0x500, 0, 0, 0)
    else:
        struct.pack_into('<II', data, optional + 96 + 8, 0x200, 40)
        struct.pack_into('<5I', data, 0x200, 0x500, 0, 0, 0x300, 0x400)
    data[0x300:0x300+len(module)+1] = module + b'\0'
    data[0x602:0x602+len(symbol)+1] = symbol + b'\0'
    value = 0x80000000 | ordinal if ordinal is not None else 0x600
    struct.pack_into('<I', data, 0x500, value)
    struct.pack_into('<I', data, 0x400, value)
    return SimpleNamespace(data=data, base=0x1000,
        off=lambda a: a-0x1000 if 0x1000 <= a < 0x2000 else None)


def thunk(slot=0x1400, prefix=b''):
    raw = prefix + b'\xff\x25' + slot.to_bytes(4, 'little')
    return Body(0x3000, {0x3000: (raw, 'jmp import')}, [(0x3000, len(raw))], [], [])


class ImportCertificates(unittest.TestCase):
    def test_same_provider_and_name_including_module_case(self):
        directories = [Directory(image()), Directory(image(module=b'api.DLL'))]
        self.assertEqual(terminal_pair(directories, [thunk(), thunk(prefix=bytes.fromhex('558bec5d'))]),
                         ('api.dll', 'entry'))

    def test_same_name_in_another_module_refuses(self):
        with self.assertRaisesRegex(ValueError, 'different import module'):
            terminal_pair([Directory(image()), Directory(image(module=b'Other.dll'))], [thunk(), thunk()])

    def test_ordinal_cannot_be_tied_to_a_name_without_provider_evidence(self):
        with self.assertRaisesRegex(ValueError, 'different import module or name'):
            terminal_pair([Directory(image()), Directory(image(ordinal=7))], [thunk(), thunk()])

    def test_two_slots_do_not_hide_other_body_differences(self):
        first, second = Directory(image()), Directory(image())
        second.slots[0x1404] = dict(second.slots[0x1400])
        self.assertEqual(terminal_pair([first, second], [thunk(), thunk(0x1404)]), ('api.dll', 'entry'))
        with self.assertRaisesRegex(ValueError, 'complete terminal import thunk'):
            terminal_pair([first, second], [thunk(), thunk(0x1404, b'\x50')])

    def test_reaching_an_import_on_only_one_path_refuses(self):
        branch = thunk()
        branch.instructions[branch.entry-2] = (b'\x74\x06', 'je other path')
        branch.entry -= 2
        branch.ranges = [(branch.entry, 8)]
        with self.assertRaisesRegex(ValueError, 'complete terminal import thunk'):
            terminal_pair([Directory(image()), Directory(image())], [thunk(), branch])

    def test_slot_outside_iat_refuses_even_if_descriptor_names_it(self):
        directory = Directory(image())
        directory.slots[0x1500] = dict(directory.slots[0x1400])
        with self.assertRaisesRegex(ValueError, 'outside declared import address table'):
            terminal_pair([directory, directory], [thunk(), thunk(0x1500)])
        with self.assertRaisesRegex(ValueError, 'outside declared import address table'):
            directory.identity(0x1401)

    def test_delay_import_has_its_own_named_lookup_and_descriptor(self):
        directory = Directory(image(delay=True))
        self.assertEqual(directory.identity(0x1400), ('api.dll', 'entry'))
        self.assertTrue(directory.slots[0x1400]['delay'])
        with self.assertRaisesRegex(ValueError, 'outside declared import address table'):
            directory.identity(0x1404)  # the terminator is not an imported slot

    def test_truncated_or_unterminated_descriptors_refuse(self):
        pe = image()
        struct.pack_into('<II', pe.data, 0x98 + 96 + 8, 0x200, 20)
        with self.assertRaisesRegex(ValueError, 'unterminated import descriptors'):
            Directory(pe)
        pe = image()
        struct.pack_into('<I', pe.data, 0x200, 0x1000)
        with self.assertRaisesRegex(ValueError, 'truncated import directory'):
            Directory(pe)

    def test_waiting_rows_are_unions_and_exclude_the_function_itself(self):
        roots = [dict(address='a', server='b', waiting_rows='a;x;y'),
                 dict(address='a', server='b', waiting_rows='a;y;z'),
                 dict(address='c', server='d', waiting_rows='c;q')]
        self.assertEqual(waiters(roots)['a', 'b'], {'x', 'y', 'z'})
        rows = [dict(address='c', server='d'), dict(address='a', server='b')]
        self.assertEqual(selected_differences(rows, roots, 1), rows[1:])

    def test_one_differing_switch_entry_refuses(self):
        left = Body(0x1000, {}, [(0x1000, 64)], [], [(0x3000, [0x1010, 0x1020])])
        right = Body(0x2000, {}, [(0x2000, 64)], [], [(0x4000, [0x2010, 0x2020])])
        self.assertTrue(matching_switches(left, right))
        right.tables = [(0x4000, [0x2010, 0x2024])]
        self.assertFalse(matching_switches(left, right))

    def test_bounds_check_differing_by_one_refuses(self):
        left = CodeImage(0x1000, bytes.fromhex('83f801c3'))
        right = CodeImage(0x2000, bytes.fromhex('83f802c3'))
        row = dict(address='0x1000', server='0x2000', size='4')
        reason = server_twins.compare(row, left, right, {0x1000: [(0x1000, 4)]},
            {0x2000: [(0x2000, 4)]}, {0x1000: left.data[:3], 0x1003: b'\xc3'},
            {0x2000: right.data[:3], 0x2003: b'\xc3'})
        self.assertEqual(reason, 'masked bytes or masks differ')

    def test_wrong_tail_counterpart_refuses(self):
        fixture = operand_fixtures.OperandControls()
        fixture.setUp()
        code = bytes.fromhex('b801000000c3')
        fixture.images[1].data[0x200:0x206] = code
        other = Body(0x10200, {0x10200: (code[:5], 'mov eax, 0x1'),
                               0x10205: (b'\xc3', 'ret')}, [(0x10200, 6)], [], [])
        # The wrong target is a complete readable function, not a missing-entry
        # failure. Its extra returned value must survive the comparison.
        fixture.ops.flows[1].body.side_effect = lambda entry, budget: other
        with self.assertRaisesRegex(ValueError, 'unproven callee counterpart'):
            fixture.ops.target(0x1100, 0x10200, 'flow', 0)


if __name__ == '__main__':
    unittest.main()
