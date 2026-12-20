"""Synthetic negative cases for classification and hold-out publication gates."""
import copy
import unittest

import function_kinds as kinds


class MemberImage:
    def __init__(self):
        self.references = {0x1000: [(0x1000, 0x9000)]}
        self.tables = {}
        self.destructors = {0x2000: {'kind': 'destructor'}}
        texts = ['push ebp', 'mov ebp, esp', 'push esi', 'mov esi, ecx',
                 'call 0x2000', 'test byte ptr [ebp + 0x8], 0x1',
                 'je 0x100a', 'push esi', 'call 0x3000', 'add esp, 0x4',
                 'mov eax, esi', 'pop esi', 'pop ebp', 'ret 0x4']
        self.records = {0x1000: {'instructions': [(0x1000 + i, b'', t) for i, t in enumerate(texts)]}}

    def target(self, text):
        return {'call 0x2000': 0x2000,
                'call 0x3000': 'Memory.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z'}.get(text, '')


class FunctionKinds(unittest.TestCase):
    def test_error_literal_alone_is_not_a_length_error_helper(self):
        image = kinds.AuditImage.__new__(kinds.AuditImage)
        image.error_cache = {}
        image.funcs = {0x1000: [kinds.console.Insn(0x1000, 'PUSH', ('0x9000',)),
                                kinds.console.Insn(0x1005, 'RET', ())]}
        image.pe = object()  # A rejected body must not consult the literal.
        self.assertEqual(image.length_errors(0x1000), [])

    def test_delete_requires_the_real_flag_and_free_skip(self):
        image = MemberImage()
        self.assertTrue(kinds.deleting_member(image, 0x1000))
        for index, replacement in ((5, 'test byte ptr [ebp + 0x8], 0x2'),
                                   (6, 'je 0x100b'), (7, 'push edi'),
                                   (9, 'add esp, 0x8'), (13, 'ret 0x8')):
            altered = copy.deepcopy(image)
            p, raw, _ = altered.records[0x1000]['instructions'][index]
            altered.records[0x1000]['instructions'][index] = p, raw, replacement
            self.assertFalse(kinds.deleting_member(altered, 0x1000), replacement)

    def test_delete_requires_positive_reference_and_original_this_return(self):
        image = MemberImage()
        image.references.clear()
        self.assertFalse(kinds.deleting_member(image, 0x1000))

    def test_written_logic_before_delete_test_is_rejected(self):
        for logic in ('call dword ptr [eax + 0x4]', 'call 0x4000',
                      'mov ecx, dword ptr [0x9000]', 'push 0x1',
                      'jne 0x1005', 'int3', 'mov dword ptr [esi + 0x4], 0x7',
                      'mov dword ptr [esi + 0x4], 0x0'):
            image = MemberImage()
            address, raw, _ = image.records[0x1000]['instructions'][4]
            image.records[0x1000]['instructions'][4] = address, raw, logic
            self.assertFalse(kinds.deleting_member(image, 0x1000), logic)
        image = MemberImage()
        image.destructors.clear()
        self.assertFalse(kinds.deleting_member(image, 0x1000))

    def test_zero_stores_require_the_complete_container_pattern(self):
        image = MemberImage()
        texts = ['mov eax, dword ptr [esi + 0x4]', 'test eax, eax',
                 'je 0x1006', 'push eax', 'call 0x3000', 'add esp, 0x4',
                 'mov dword ptr [esi + 0x4], 0x0',
                 'mov dword ptr [esi + 0x8], 0x0',
                 'mov dword ptr [esi + 0xc], 0x0']
        body = [(0x1000 + n, b'', t) for n, t in enumerate(texts)]
        self.assertTrue(kinds.destruction_only(image, body, 'esi'))
        self.assertFalse(kinds.destruction_only(image, body +
            [(0x1010, b'', 'mov dword ptr [esi + 0x10], 0x0')], 'esi'))
        self.assertFalse(kinds.destruction_only(image, body +
            [(0x1010, b'', 'mov dword ptr [esi + 0x4], 0x0')], 'esi'))
        self.assertFalse(kinds.destruction_only(image, body[:-1], 'esi'))

    def test_imported_non_destructor_and_repeated_this_calls_are_rejected(self):
        image = MemberImage()
        image.target = lambda text: ('KERNEL32.dll!FreeLibrary' if text == 'call 0x2000'
                                    else 'Memory.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z')
        self.assertFalse(kinds.deleting_member(image, 0x1000))
        image = MemberImage()
        body = [(1, b'', 'call 0x2000'), (2, b'', 'mov ecx, esi'),
                (3, b'', 'call 0x2000')]
        self.assertFalse(kinds.destruction_only(image, body, 'esi'))

    def test_other_saved_registers_and_frame_teardown_do_not_hide_a_body(self):
        image = MemberImage()
        texts = ['push ebp', 'mov ebp, esp', 'push esi', 'mov esi, ecx',
                 'push edi', 'call 0x2000', 'test byte ptr [ebp + 0x8], 0x1',
                 'je 0x100b', 'push esi', 'call 0x3000', 'add esp, 0x4',
                 'pop edi', 'mov eax, esi', 'pop esi', 'mov esp, ebp', 'pop ebp', 'ret 0x4']
        image.records[0x1000]['instructions'] = [(0x1000 + n, b'', t) for n, t in enumerate(texts)]
        self.assertTrue(kinds.deleting_member(image, 0x1000))
        image.records[0x1000]['instructions'][5] = (0x1005, b'', 'int3')
        self.assertFalse(kinds.deleting_member(image, 0x1000))
        image = MemberImage()
        p, raw, _ = image.records[0x1000]['instructions'][10]
        image.records[0x1000]['instructions'][10] = p, raw, 'mov eax, edi'
        self.assertFalse(kinds.deleting_member(image, 0x1000))

    def test_holdout_rejects_wrong_undecidable_and_changed_population(self):
        rows = [dict(address=hex(0x1000 + n), server=hex(0x2000 + n),
                     **{'class': '2'}, rule='deleting-member-v2',
                     client_sha256=str(n), dedicated_sha256=str(n + 1)) for n in range(45)]
        reviews = kinds.holdout(rows)
        self.assertEqual(len(reviews), 40)
        self.assertEqual(reviews, kinds.holdout(rows))
        for row in reviews:
            row.update(verdict='right', evidence='Both PE flag/free/RET4 and the destructor call inspected')
        self.assertEqual(kinds.reviewed_classes(rows, reviews), {2})
        for verdict in ('wrong', 'undecidable', ''):
            altered = copy.deepcopy(reviews)
            altered[0]['verdict'] = verdict
            self.assertFalse(kinds.reviewed_classes(rows, altered))
        rows[0]['client_sha256'] = 'changed bytes'
        self.assertFalse(kinds.reviewed_classes(rows, reviews))


if __name__ == '__main__':
    unittest.main()
