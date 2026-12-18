"""Synthetic MSVC instruction/table fixtures; no retail inputs required."""
import collections
import types
import unittest

import pe_compiler as pc


def listing(a, texts):
    return [dict(entry=hex(a), address=hex(a + i), instruction=t, references='')
            for i, t in enumerate(texts)]


class Image:
    def __init__(self):
        self.imports = {0x3000: 'crt!_initterm', 0x3004: 'crt!_atexit',
                        0x3008: 'crt!__CxxFrameHandler', 0x300c: 'crt!??3@YAXPAX@Z'}
        self.words = {}
        self.relocations = []
        self.extents = {'.rdata': (0x2000, 0x200, 0, 0x200)}

    def section(self, a):
        if isinstance(a, int):
            return '.text' if 0x1000 <= a < 0x2000 else '.rdata' if 0x2000 <= a < 0x4000 else None

    def dword(self, a):
        return self.words.get(a, 0)


class CompilerRules(unittest.TestCase):
    def setUp(self):
        self.pe = Image()

    def classify(self, instructions, incoming=()):
        funcs = {int(r['entry'], 16): dict(name='FUN', thunk=False) for r in instructions}
        return pc.classify(self.pe, funcs, instructions, incoming)

    def test_actual_initializer_bounds_and_constant_callback(self):
        self.pe.words.update({0x2000: 0x1100})
        ins = listing(0x1000, ['MOV dword ptr [ESP],0x2004', 'PUSH 0x2000',
                              'CALL dword ptr [0x3000]'])
        ins += listing(0x1100, ['PUSH 0x1200', 'MOV EAX,0x1', 'CALL dword ptr [0x3004]', 'RET'])
        ins += listing(0x1200, ['RET'])
        out = self.classify(ins)
        self.assertTrue(out[0x1100].startswith('crt-initializer:'))
        self.assertTrue(out[0x1200].startswith('crt-exit-callback:'))
        ins[0]['instruction'] = 'MOV EAX,0x2004'
        self.assertFalse(self.classify(ins))

    def test_unknown_stack_argument_and_non_initializer_registration_stay_open(self):
        self.pe.words[0x2000] = 0x1100
        ins = listing(0x1000, ['PUSH 0x2004', 'PUSH EAX', 'CALL dword ptr [0x3000]'])
        ins += listing(0x1100, ['PUSH 0x1200', 'CALL dword ptr [0x3004]', 'RET'])
        ins += listing(0x1200, ['RET'])
        self.assertFalse(self.classify(ins))
        self.assertEqual(pc.pushed_constants(listing(0x1000, ['PUSH 0x1234', 'SUB ESP,0x4']), 2), [])

    def test_eh_map_requires_real_handler_and_exclusive_references(self):
        self.pe.words.update({0x2000: 0x19930520, 0x2004: 1, 0x2008: 0x2020,
                              0x2020: 0xffffffff, 0x2024: 0x1200})
        ins = listing(0x1000, ['MOV EAX,0x2000', 'JMP dword ptr [0x3008]'])
        ins += listing(0x1200, ['LEA ECX,[EBP + -0x10]', 'RET'])
        incoming = [dict(entry='0x1200', address='0x2024', type='DATA')]
        self.assertTrue(self.classify(ins, incoming)[0x1200].startswith('eh-unwind-only:'))
        self.assertNotIn(0x1200, self.classify(ins, incoming + [dict(entry='0x1200', address='0x1300', type='CALL')]))
        self.pe.words[0x2040] = 0x1200
        self.assertNotIn(0x1200, self.classify(ins, incoming))
        self.pe.words.pop(0x2040)
        self.pe.words[0x2020] = 2  # Invalid forward state.
        self.assertNotIn(0x1200, self.classify(ins, incoming))

    def test_scalar_wrapper_needs_flags_branch_delete_return_and_cleanup(self):
        ins = listing(0x1000, ['PUSH ESI', 'MOV ESI,ECX', 'CALL 0x1500',
            'TEST byte ptr [ESP + 0x8],0x1', 'JZ 0x1008', 'PUSH ESI',
            'CALL dword ptr [0x300c]', 'ADD ESP,0x4', 'MOV EAX,ESI', 'POP ESI', 'RET 0x4'])
        self.assertTrue(self.classify(ins)[0x1000].startswith('scalar-deleting-destructor:'))
        for index, replacement in ((3, 'TEST byte ptr [ESP + 0x8],0x2'), (4, 'JZ 0x1009'),
                                   (6, 'CALL 0x1600'), (8, 'XOR EAX,EAX'), (10, 'RET')):
            changed = [dict(r) for r in ins]
            changed[index]['instruction'] = replacement
            self.assertNotIn(0x1000, self.classify(changed))

    def test_names_never_classify_a_function(self):
        ins = listing(0x1000, ['RET'])
        for name in ('Unwind@1000', 'Catch@1000', 'entry'):
            self.assertFalse(pc.classify(self.pe, {0x1000: dict(name=name)}, ins, []))

    def test_vector_cookie_loop_and_two_flag_arms(self):
        # Synthetic trivial-class vector-deleting wrapper with local branches.
        texts = ['PUSH EBP', 'MOV EBP,ESP', 'MOV DL,byte ptr [EBP + 0x8]', 'TEST DL,0x2',
            'PUSH ESI', 'MOV ESI,ECX', 'JZ 0x101c', 'MOV ECX,dword ptr [ESI + -0x4]',
            'PUSH EDI', 'LEA EDI,[ESI + -0x4]', 'LEA EAX,[ESI + ECX*0x4]', 'SUB ECX,0x1',
            'JS 0x1012', 'ADD ECX,0x1', 'SUB EAX,0x4', 'SUB ECX,0x1',
            'MOV dword ptr [EAX],0x2080', 'JNZ 0x100e', 'TEST DL,0x1', 'JZ 0x1017',
            'PUSH EDI', 'CALL dword ptr [0x300c]', 'ADD ESP,0x4', 'MOV EAX,EDI',
            'POP EDI', 'POP ESI', 'POP EBP', 'RET 0x4', 'TEST DL,0x1',
            'MOV dword ptr [ESI],0x2080', 'JZ 0x1022', 'PUSH ESI',
            'CALL dword ptr [0x300c]', 'ADD ESP,0x4', 'MOV EAX,ESI', 'POP ESI', 'POP EBP', 'RET 0x4']
        ins = listing(0x1000, texts)
        self.assertTrue(self.classify(ins)[0x1000].startswith('vector-deleting-destructor:'))
        for index, text in ((3, 'TEST DL,0x1'), (7, 'MOV ECX,dword ptr [ESI + -0x8]'),
                            (17, 'JNZ 0x100f'), (29, 'MOV dword ptr [ESI],0x2090')):
            changed = [dict(r) for r in ins]
            changed[index]['instruction'] = text
            self.assertNotIn(0x1000, self.classify(changed))


if __name__ == '__main__':
    unittest.main()
