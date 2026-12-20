"""Synthetic instruction-flow contracts; no production engine substitutes."""
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

from pe_flow import Flow


class Image:
    def __init__(self, data, imports=None):
        self.data, self.imports = data, imports or {}
    def off(self, address):
        return address - 0x1000 if 0x1000 <= address < 0x1000 + len(self.data) else None
    def section(self, address):
        return '.text' if self.off(address) is not None else None
    def dword(self, address):
        offset = self.off(address)
        return None if offset is None else struct.unpack_from('<I', self.data, offset)[0]


class FlowTests(unittest.TestCase):
    def flow(self, items, imports=None, entries=()):
        decoded, data, address = {}, b'', 0x1000
        for code, text in items:
            raw = bytes.fromhex(code)
            decoded[address] = raw, text
            data += raw
            address += len(raw)
        patcher = patch('pe_flow.decode', side_effect=lambda path, start, size:
                        {a: v for a, v in decoded.items() if start <= a < start + size})
        patcher.start()
        self.addCleanup(patcher.stop)
        return Flow(Path('fixture.exe'), Image(data, imports), entries)

    def test_delete_import_returns_and_throw_import_stops(self):
        items = [('ff1500200000', 'call dword ptr [0x2000]'),
                 ('83c404', 'add esp, 0x4'), ('c3', 'ret')]
        f = self.flow(items, {0x2000: 'Memory.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z'})
        self.assertEqual(f.body(0x1000, 10).size, 10)
        f = self.flow(items, {0x2000: 'MSVCR71.dll!_CxxThrowException'})
        self.assertEqual(f.body(0x1000, 6).size, 6)

    def test_only_jumped_over_alignment_can_be_a_hole(self):
        f = self.flow([('eb03', 'jmp 0x1005'), ('8d4900', 'lea ecx, [ecx]'), ('c3', 'ret')])
        b = f.body(0x1000, 3)
        self.assertEqual((b.size, b.holes), (3, [(0x1002, 3)]))
        f = self.flow([('eb03', 'jmp 0x1005'), ('8d4000', 'lea eax, [eax]'), ('c3', 'ret')])
        with self.assertRaisesRegex(ValueError, 'non-alignment'):
            f.body(0x1000, 3)

    def test_executed_alignment_is_preserved(self):
        f = self.flow([('8d4900', 'lea ecx, [ecx]'), ('c3', 'ret')])
        self.assertEqual(f.body(0x1000, 4).ranges, [(0x1000, 4)])

    def test_folded_getter_does_not_require_exported_range(self):
        f = self.flow([('8b8184000000', 'mov eax, dword ptr [ecx + 0x84]'), ('c3', 'ret')])
        self.assertEqual(f.body(0x1000, 7).size, 7)

    def test_external_tail_and_overlap(self):
        f = self.flow([('e9fbefffff', 'jmp 0x0')], entries={0})
        self.assertEqual(f.body(0x1000, 5).size, 5)
        f = self.flow([('e9fbefffff', 'jmp 0x0')])
        with self.assertRaisesRegex(ValueError, 'unproved external tail'):
            f.body(0x1000, 5)
        f = self.flow([('7401', 'je 0x1003'), ('b801000000', 'mov eax, 0x1'), ('c3', 'ret')])
        with self.assertRaises(ValueError):
            f.body(0x1000, 8)

    def test_cleanup_requires_every_return_and_no_unknown_tail(self):
        f = self.flow([('c20400', 'ret 0x4')], entries={0x1000: [(0x1000, 3)]})
        self.assertEqual(f.cleanup(0x1000), (4, [0x1000]))
        f = self.flow([('7403', 'je 0x1005'), ('c20400', 'ret 0x4'),
                       ('c20800', 'ret 0x8')], entries={0x1000: [(0x1000, 8)]})
        self.assertIsNone(f.cleanup(0x1000))
        self.assertIsNone(f.return_cleanup(0x1000))

    def test_return_cleanup_reads_callee_returns_despite_unknown_nested_call(self):
        f = self.flow([('ffd0', 'call eax'), ('c20400', 'ret 0x4')],
                      entries={0x1000: [(0x1000, 5)]})
        self.assertIsNone(f.cleanup(0x1000))
        self.assertEqual(f.return_cleanup(0x1000), (4, [0x1002]))
        f = self.flow([('eb00', 'jmp 0x1002'), ('c20800', 'ret 0x8')],
                      entries={0x1000: [(0x1000, 2)], 0x1002: [(0x1002, 3)]})
        self.assertEqual(f.return_cleanup(0x1000), (8, [0x1002]))

    def test_cleanup_requires_the_entry_return_cell(self):
        f = self.flow([('83c404', 'add esp, 0x4'), ('c20400', 'ret 0x4')],
                      entries={0x1000: [(0x1000, 6)]})
        self.assertIsNone(f.cleanup(0x1000))
        self.assertIsNone(f.return_cleanup(0x1000))
        f = self.flow([('55', 'push ebp'), ('8bec', 'mov ebp, esp'),
                       ('83ec08', 'sub esp, 0x8'), ('c9', 'leave'), ('c20400', 'ret 0x4')],
                      entries={0x1000: [(0x1000, 10)]})
        self.assertEqual(f.cleanup(0x1000), (4, [0x1007]))
        f = self.flow([('e9fbefffff', 'jmp 0x0')], entries={0x1000: [(0x1000, 5)]})
        self.assertIsNone(f.cleanup(0x1000))

    def test_import_tail_needs_an_attested_external_cleanup_fact(self):
        f = self.flow([('ff2500200000', 'jmp dword ptr [0x2000]')],
                      {0x2000: 'Memory.dll!free'}, {0x1000: [(0x1000, 6)]})
        self.assertIsNone(f.return_cleanup(0x1000))
        f.cleanup_facts[0x1000] = (0, [0x10002117])
        self.assertEqual(f.return_cleanup(0x1000), (0, [0x10002117]))


if __name__ == '__main__':
    unittest.main()
