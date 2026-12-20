"""Diagnostic boundary tests; no retail behavior is modeled here."""
from pathlib import Path
import tempfile
import unittest

import twin_account as account


class TwinAccount(unittest.TestCase):
    def test_extent_edges_report_a_real_branch_without_claiming_ownership(self):
        class Image:
            data = b'\xeb\x01\x90\xc3'
            def off(self, address):
                return address - 0x100 if 0x100 <= address < 0x104 else None
        decoded = {0x100: (b'\xeb\x01', 'jmp 0x103')}
        self.assertEqual(account.extent_facts(Image(), 0x100, 4, [(0x100, 2)], decoded),
                         ('direct-branch-into-omitted-bytes', '0x00000100->0x00000103'))
        self.assertEqual(account.extent_facts(Image(), 0x100, 4, [], decoded),
                         ('no-client-ranges', ''))

    def test_imported_span_reports_every_hole_without_extending_body(self):
        ranges = [(0x100, 4), (0x108, 3), (0x120, 8)]
        self.assertEqual(account.extent_gaps(0x100, 16, ranges),
                         [(0x104, 4), (0x10b, 5)])
        self.assertEqual(account.extent_gaps(0x100, 4, []), [(0x100, 4)])
        self.assertEqual(account.extent_gaps(0x100, 0, []), [])

    def test_alignment_never_hides_changed_field_branch_or_encoding(self):
        left = [(0x100, b'\x8b\x41\x18', 'mov eax, dword ptr [ecx + 0x18]'),
                (0x103, b'\xeb\x02', 'jmp 0x107 <label>')]
        right = [(0x200, b'\x8b\x41\x20', 'mov eax, dword ptr [ecx + 0x20]'),
                 (0x203, b'\xeb\x04', 'jmp 0x209 <label>')]
        text = account.differences(left, right)
        for value in ('0x18', '0x20', '0x107', '0x209', '8b4118', 'eb04'):
            self.assertIn(value, text)
        self.assertIn('(none)', account.differences(left, []))

    def test_span_reader_keeps_overlap_and_original_instruction_bytes(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'listing'
            path.write_text('100: 90 nop\n104: c3 ret\n108: cc int3\n110: 90 nop\n')
            decoded = account.instructions(path, {0x100: 0x110, 0x104: 0x105})
            self.assertEqual(set(decoded), {0x100, 0x104, 0x108})
            self.assertEqual(decoded[0x108], (b'\xcc', 'int3'))

    def test_complete_range_requires_exact_instruction_boundaries(self):
        decoded = {0x100: (b'\x90', 'nop'), 0x101: (b'\xc2\x04\x00', 'ret 4')}
        self.assertTrue(account.complete_range(decoded, 0x100, 4))
        self.assertFalse(account.complete_range(decoded, 0x100, 3))
        self.assertFalse(account.complete_range(decoded, 0x102, 2))

    def test_wrong_image_source_occurrence_is_only_a_candidate(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'Code').mkdir()
            (root / 'Code/a.cpp').write_text('// Other.exe 0x00401000 callee\n')
            result = account.source_candidates(root, {0x401000})
            self.assertEqual(dict(result), {0x401000: ['Code/a.cpp:1']})


if __name__ == '__main__':
    unittest.main()
