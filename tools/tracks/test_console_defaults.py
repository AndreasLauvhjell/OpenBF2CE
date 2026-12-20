"""Executed-order defaults and source declaration checks."""
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest

import bf2_evidence as be
import console_defaults as defaults


class ConsoleDefaults(unittest.TestCase):
    def test_handwritten_defaults_at_instance(self):
        raw = ('BF2_CONSOLE_OBJECT("old", 2, 17)\nclass Binding {};\n'
               'BF2_CONSOLE_OBJECT("heightmapcluster", 2, 0)\nBinding instance;\n')
        self.assertEqual((2, 0), defaults.source_values(dict(line=2, instance_line=4), raw))

    def test_descending_blocks_and_out_of_line_constructor(self):
        # Synthetic instruction fixture follows the Base initializer's shape
        # (ELF 0x08663D10): initialization branches to the highest block first.
        def ins(a, mn, text):
            return be.gc.Insn(a, mn, text)
        body = [ins(1, 'cmpl', '$0x1, 0x8(%ebp)'), ins(2, 'je', '0x64'),
                ins(3, 'retl', ''),
                ins(20, 'movl', '$0x2, 0x8(%esp)'), ins(21, 'movl', '$0xe, 0xc(%esp)'),
                ins(22, 'movl', '$0x500, 0x4(%esp)'),
                ins(23, 'calll', '0x200 <SetConsoleClassDefaultsC1>'),
                ins(24, 'movl', '0x8abbc34, %eax'), ins(25, 'movl', '%eax, 0x310'),
                ins(26, 'movzbl', '0x8abbc38, %eax'), ins(27, 'movb', '%al, 0x314'),
                ins(28, 'retl', ''),
                ins(100, 'movl', '$0x2, 0x8(%esp)'), ins(101, 'movl', '$0x1, 0xc(%esp)'),
                ins(102, 'movl', '$0x500, 0x4(%esp)'),
                ins(103, 'calll', '0x200 <SetConsoleClassDefaultsC1>'), ins(104, 'jmp', '0x14')]
        elf = SimpleNamespace(syms=[], cstr=lambda _: 'ObjectTemplate')
        metadata, trace = {}, []
        be.registration_prefixes(elf, body, metadata=metadata, defaults_trace=trace)
        self.assertEqual([103, 23], [r[0] for r in trace])
        self.assertEqual((2, 14), (metadata[0x310], metadata[0x314]))

    def test_binding_mismatch_explicit_override_and_final_defaults(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / 'Fixture.cpp'
            path.write_text('BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 23)\n'
                            'BIND()\nBF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)\n')
            site = dict(file='Fixture.cpp', line=2)
            entry = dict(file='Fixture.cpp', source_line=2, tu='Original.cpp', name='run',
                         defaults=('objectTemplate', 2, 1), init=10)
            traces = {10: [(100, 'ObjectTemplate', 2, 1), (20, 'ObjectTemplate', 2, 0)]}
            counts, errors = defaults.compare([entry], [site], traces, root)
            self.assertEqual(1, counts['Original.cpp']['mismatches'])
            self.assertEqual(1, len(errors))
            site['expanded'] = 'm_access = 2; m_category = 1;'
            self.assertEqual([], defaults.compare([entry], [site], traces, root)[1])
            path.write_text(path.read_text().replace('2, 0)', '2, 14)'))
            self.assertIn('TU-final', defaults.compare([entry], [site], traces, root)[1][0])

    def test_image_exclusion_is_not_a_registered_binding(self):
        with tempfile.TemporaryDirectory() as root:
            Path(root, 'Fixture.cpp').write_text('BF2_CONSOLE_OBJECT("Sound", 2, 17)\nBIND()\n')
            entry = dict(file='Fixture.cpp', source_line=2, tu='Sound.cpp', name='run', prefix='sound',
                         defaults=('sound', 2, 17), init=10)
            site = dict(file='Fixture.cpp', line=2, dedicated=False)
            counts, errors = defaults.compare([entry], [site], {}, root)
            self.assertEqual(0, counts['Sound.cpp']['dedicated'])
            self.assertTrue(any('excluded from DEDICATED=1' in error for error in errors))


if __name__ == '__main__':
    unittest.main()
