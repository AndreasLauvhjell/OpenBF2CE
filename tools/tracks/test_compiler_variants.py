"""Synthetic normalizer contracts; these fixtures model no engine behavior."""
import struct
import unittest

import compiler_variants as cv
from pe_flow import Body


class Image:
    relocations = ()
    imports = {}


def body(entry, items):
    instructions = {}
    a = entry
    for code, text in items:
        raw = bytes.fromhex(code)
        instructions[a] = raw, text
        a += len(raw)
    return Body(entry, instructions, [(entry, a - entry)], [], [])


FRAME = [('55', 'push ebp'), ('8bec', 'mov ebp, esp')]
END = [('5d', 'pop ebp'), ('c3', 'ret')]


class CompilerVariants(unittest.TestCase):
    def compare(self, a, b, twins=None):
        return cv.compare(Image(), Image(), a, b, twins or {}, cv.Protection(0x3000, 0x4000))[0]

    def protected(self, entry, field=8, immediate=7):
        items = FRAME + [('83ec08', 'sub esp, 0x8'),
                         ('a100300000', 'mov eax, dword ptr [0x3000]'),
                         ('8945fc', 'mov dword ptr [ebp - 0x4], eax'),
                         ('894df8', 'mov dword ptr [ebp - 0x8], ecx'),
                         ('8b45f8', 'mov eax, dword ptr [ebp - 0x8]'),
                         (f'8b40{field:02x}', f'mov eax, dword ptr [eax + {field:#x}]'),
                         (f'83c0{immediate:02x}', f'add eax, {immediate:#x}'),
                         ('8b4dfc', 'mov ecx, dword ptr [ebp - 0x4]')]
        address = entry + sum(len(bytes.fromhex(raw)) for raw, _ in items)
        call = b'\xe8' + struct.pack('<i', 0x4000 - address - 5)
        return body(entry, items + [(call.hex(), 'call 0x4000'),
                                   ('8be5', 'mov esp, ebp')] + END)

    def plain(self, framed):
        if framed:
            return body(0x1000, FRAME + [('83ec04', 'sub esp, 0x4'),
                ('894dfc', 'mov dword ptr [ebp - 0x4], ecx'),
                ('8b45fc', 'mov eax, dword ptr [ebp - 0x4]'),
                ('8b4008', 'mov eax, dword ptr [eax + 0x8]'), ('83c007', 'add eax, 0x7'),
                ('8be5', 'mov esp, ebp')] + END)
        return body(0x1000, [('83ec04', 'sub esp, 0x4'),
            ('890c24', 'mov dword ptr [esp], ecx'), ('8b0424', 'mov eax, dword ptr [esp]'),
            ('8b4008', 'mov eax, dword ptr [eax + 0x8]'), ('83c007', 'add eax, 0x7'),
            ('83c404', 'add esp, 0x4'), ('c3', 'ret')])

    def test_cookie_only(self):
        self.assertEqual(self.compare(self.plain(True), self.protected(0x2000)), '')

    def test_frame_only_same_argument_slot(self):
        a = body(0x1000, [('8b442404', 'mov eax, dword ptr [esp + 0x4]'), ('c3', 'ret')])
        b = body(0x2000, FRAME + [('8b4508', 'mov eax, dword ptr [ebp + 0x8]')] + END)
        self.assertEqual(self.compare(a, b), '')

    def test_fixed_esp_alignment_preserves_the_proved_argument_slot(self):
        a = body(0x1000, [('8d2424', 'lea esp, [esp]'),
                         ('8b442404', 'mov eax, dword ptr [esp + 0x4]'), ('c3', 'ret')])
        b = body(0x2000, FRAME + [('8b4508', 'mov eax, dword ptr [ebp + 0x8]')] + END)
        self.assertEqual(self.compare(a, b), '')
        a = body(0x1000, [('29c4', 'sub esp, eax'), ('c3', 'ret')])
        b = body(0x2000, FRAME + [('29c4', 'sub esp, eax')] + END)
        self.assertTrue(self.compare(a, b))

    def test_cookie_and_frame_same_local(self):
        # A frame reset versus an ADD is not an approved instruction idiom.
        # Keep the local allocator and epilogue forms identical for this pair.
        a = body(0x1000, [('8b442404', 'mov eax, dword ptr [esp + 0x4]'), ('c3', 'ret')])
        items = FRAME + [('83ec04', 'sub esp, 0x4'),
            ('a100300000', 'mov eax, dword ptr [0x3000]'), ('8945fc', 'mov dword ptr [ebp - 0x4], eax'),
            ('8b4508', 'mov eax, dword ptr [ebp + 0x8]'), ('8b4dfc', 'mov ecx, dword ptr [ebp - 0x4]')]
        address = 0x2000 + sum(len(bytes.fromhex(raw)) for raw, _ in items)
        items += [(('e8' + struct.pack('<i', 0x4000 - address - 5).hex()), 'call 0x4000'),
                  ('8be5', 'mov esp, ebp')] + END
        # Zero allocation after removing the sole cookie cell is removed only as
        # part of the attested frame/protection prologue.
        self.assertEqual(self.compare(a, body(0x2000, items)), '')

    def test_changed_field_and_immediate_rejected(self):
        self.assertTrue(self.compare(self.plain(True), self.protected(0x2000, field=12)))
        self.assertTrue(self.compare(self.plain(True), self.protected(0x2000, immediate=8)))

    def test_different_or_unknown_callee_rejected(self):
        def call(entry, target):
            return body(entry, [('e8' + struct.pack('<i', target - entry - 5).hex(), f'call {target:#x}'), ('c3', 'ret')])
        a, b = call(0x1000, 0x5000), call(0x2000, 0x6000)
        self.assertEqual(self.compare(a, b, {0x5000: 0x6000}), '')
        self.assertTrue(self.compare(a, b, {0x5000: 0x6001}))
        self.assertTrue(self.compare(a, b))

    def test_changed_stack_slot_and_peephole_rejected(self):
        a = body(0x1000, [('8b442404', 'mov eax, dword ptr [esp + 0x4]'), ('c3', 'ret')])
        b = body(0x2000, FRAME + [('8b450c', 'mov eax, dword ptr [ebp + 0xc]')] + END)
        self.assertTrue(self.compare(a, b))
        self.assertTrue(self.compare(body(0x1000, [('40', 'inc eax'), ('c3', 'ret')]),
                                     body(0x2000, [('83c001', 'add eax, 0x1'), ('c3', 'ret')])))
        self.assertTrue(self.compare(body(0x1000, [('cc', 'int3')]),
                                     body(0x2000, [('c3', 'ret')])))

    def test_stack_argument_after_call_requires_proved_ret_cleanup(self):
        a = body(0x1000, [('50', 'push eax'),
            ('e8' + struct.pack('<i', 0x5000 - 0x1001 - 5).hex(), 'call 0x5000'),
            ('8b442404', 'mov eax, dword ptr [esp + 0x4]'), ('c3', 'ret')])
        b = body(0x2000, FRAME + [('50', 'push eax'),
            ('e8' + struct.pack('<i', 0x6000 - 0x2004 - 5).hex(), 'call 0x6000'),
            ('8b4508', 'mov eax, dword ptr [ebp + 0x8]')] + END)
        args = Image(), Image(), a, b, {0x5000: 0x6000}, cv.Protection(0x3000, 0x4000)
        self.assertTrue(cv.compare(*args)[0])
        self.assertEqual(cv.compare(*args, cleanups=(lambda _: (4, [0x5010]),
                                                   lambda _: (4, [0x6010])))[0], '')
        self.assertTrue(cv.compare(*args, cleanups=(lambda _: (8, [0x5010]),
                                                  lambda _: (4, [0x6010])))[0])


if __name__ == '__main__':
    unittest.main()
