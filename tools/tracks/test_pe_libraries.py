"""Synthetic framework/table/kernel evidence; no image content is checked in."""
import types
import unittest

import pe_libraries as lib
from test_pe_compiler import Image, listing


class LibraryRules(unittest.TestCase):
    def test_crt_cookie_initializer_is_library_even_in_initializer_table(self):
        pe = Image()
        pe.data = b'fixture'
        pe.cstr = lambda *args: None
        names = ['GetSystemTimeAsFileTime', 'GetCurrentProcessId', 'GetCurrentThreadId',
                 'GetTickCount', 'QueryPerformanceCounter']
        for i, name in enumerate(names):
            pe.imports[0x3100 + i * 4] = 'system!' + name
        ins = listing(0x1000, ['CMP EAX,0xbb40e64e'] +
            ['CALL dword ptr [0x%x]' % (0x3100 + i * 4) for i in range(5)] + ['RET'])
        funcs = {0x1000: dict(name='FUN')}
        self.assertEqual(lib.classify(pe, funcs, ins, {})[0x1000][0], 'crt')
        ins[-2]['instruction'] = 'CALL 0x1800'
        self.assertNotIn(0x1000, lib.classify(pe, funcs, ins, {}))

    def test_message_map_wrapper_requires_complete_record_and_framework_base(self):
        pe = Image()
        pe.imports[0x3010] = 'BFMFC.DLL!#1'
        pe.words.update({0x2000: 0x1500, 0x2004: 0x2040,
                         0x2040: 0x200, 0x2044: 0, 0x2048: 0, 0x204c: 0,
                         0x2050: 0x32, 0x2054: 0x1600})
        pe.cstr = lambda *args: None
        by = {0x1000: listing(0x1000, ['MOV EAX,0x2000', 'RET']),
              0x1500: listing(0x1500, ['JMP dword ptr [0x3010]'])}
        self.assertEqual(lib.framework_leaf_returns(pe, by)[0x1000][0], 'mfc')
        pe.words[0x2054] = 0x9000
        self.assertFalse(lib.framework_leaf_returns(pe, by))
        pe.words[0x2054] = 0x1600
        pe.imports[0x3010] = 'other!#1'
        self.assertFalse(lib.framework_leaf_returns(pe, by))

    def test_kernel_matches_entire_body_and_only_parameterizes_nil_offset(self):
        first = listing(0x1000, ['MOV EAX,dword ptr [ECX]',
            'CMP byte ptr [EAX + 0x145],0x0', 'JZ 0x1000', 'RET'])
        second = listing(0x1200, ['MOV EAX,dword ptr [ECX]',
            'CMP byte ptr [EAX + 0x25],0x0', 'JZ 0x1200', 'RET'])
        self.assertEqual(lib.canonical_tree(first), lib.canonical_tree(second))
        second[0]['instruction'] = 'MOV EAX,dword ptr [ECX + 0x4]'
        self.assertNotEqual(lib.canonical_tree(first), lib.canonical_tree(second))
        second[0]['instruction'] = 'CALL 0x1400'
        self.assertIsNone(lib.canonical_tree(second))


if __name__ == '__main__':
    unittest.main()
