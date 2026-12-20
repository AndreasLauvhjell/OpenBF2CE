"""A proposed frame mapping must retain roles, widths and every local operand."""
import unittest
from local_frame_audit import checked_layout, role_tokens, LAYOUTS


class LocalRoles(unittest.TestCase):
    def test_whole_object_widths_roles_and_aliases(self):
        self.assertEqual(checked_layout(LAYOUTS[0]), checked_layout(LAYOUTS[1]))
        with self.assertRaisesRegex(ValueError, 'overlapping'):
            checked_layout(((-32, 28, 'string'), (-8, 1, 'flag')))
        with self.assertRaisesRegex(ValueError, 'ambiguous'):
            checked_layout(((-32, 28, 'string'), (-64, 28, 'string')))
        self.assertEqual(role_tokens(['lea ecx, [stack-64]'], LAYOUTS[0]),
                         role_tokens(['lea ecx, [stack-56]'], LAYOUTS[1], cookie=True))
        self.assertNotEqual(role_tokens(['lea ecx, [stack-64]'], LAYOUTS[0]),
                            role_tokens(['lea ecx, [stack-28]'], LAYOUTS[1], cookie=True))
        self.assertNotEqual(role_tokens(['lea ecx, [stack-64]'], LAYOUTS[0]),
                            role_tokens(['lea ecx, [stack-55]'], LAYOUTS[1], cookie=True))
        with self.assertRaisesRegex(ValueError, 'no whole-object role'):
            role_tokens(['lea ecx, [stack-6]'], LAYOUTS[0])
        self.assertNotEqual(role_tokens(['int3', 'mov dword ptr [0x0], 0x7306b'], LAYOUTS[0]),
                            role_tokens(['int3', 'mov dword ptr [0x0], 0x7306c'], LAYOUTS[0]))
        self.assertNotEqual(role_tokens(['call eax', 'int3'], LAYOUTS[0]),
                            role_tokens(['int3', 'call eax'], LAYOUTS[0]))


if __name__ == '__main__':
    unittest.main()
