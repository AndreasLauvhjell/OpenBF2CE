"""Checks for the conservative compare/pop argument-site selector."""
import unittest
from x87_outgoing import procedures, survivors


class OutgoingSites(unittest.TestCase):
    def test_surviving_zero_below_new_argument(self):
        # The sprint-factor comparison pops the factor; zero survives below dt.
        instructions = [(0, "fucompi", "%st(1), %st"), (1, "flds", "0xc(%ebp)"),
                        (2, "fxch", "%st(1)"), (3, "fstps", "0x8(%esp)"),
                        (4, "fstps", "0xc(%esp)"), (5, "calll", "0x10")]
        self.assertEqual(survivors(instructions), [(0, 3)])

    def test_new_value_does_not_survive_comparison(self):
        instructions = [(0, "fucompi", "%st(1), %st"), (1, "fldz", ""),
                        (2, "fstps", "0x8(%esp)"), (3, "retl", "")]
        self.assertEqual(survivors(instructions), [])

    def test_unknown_depth_allows_two_new_loads(self):
        instructions = [(0, "fucompi", "%st(1), %st"), (1, "fld1", ""),
                        (2, "fldz", ""), (3, "fstp", "%st(0)"),
                        (4, "fstp", "%st(0)"), (5, "fstps", "(%esp)"), (6, "retl", "")]
        self.assertEqual(survivors(instructions), [(0, 5)])

    def test_branch_to_outgoing_store(self):
        instructions = [(0, "fcompp", ""), (1, "ja", "0x4"), (2, "calll", "0x20"),
                        (3, "retl", ""), (4, "fstps", "(%esp)"), (5, "calll", "0x30")]
        self.assertEqual(survivors(instructions), [(0, 4)])

    def test_template_symbol_and_final_procedure(self):
        text = "00000001 <name<int>>:\n 1: fldz\n 2: retl\n00000003 <last>:\n 3: retl\n"
        parsed = procedures(text)
        self.assertEqual(parsed[1], [(1, "fldz", ""), (2, "retl", "")])
        self.assertEqual(parsed[3], [(3, "retl", "")])


if __name__ == "__main__":
    unittest.main()
