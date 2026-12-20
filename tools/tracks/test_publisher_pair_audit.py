"""Publisher identity and incomplete tables cannot substitute for body proofs."""
import unittest
from publisher_pair_audit import canonical_pair, complete_publisher, table_complete, dependency_order


class PublisherControls(unittest.TestCase):
    def test_bases_precede_dependants_and_cycles_remain_explicit(self):
        self.assertEqual(dependency_order(['derived', 'base'], {'derived': ['base']}), (['base', 'derived'], []))
        self.assertEqual(dependency_order(['a', 'b', 'c', 'derived'],
                         {'a': ['b'], 'b': ['a'], 'derived': ['a']}),
                         (['a', 'b', 'c', 'derived'], ['a', 'b']))
    def test_dedicated_owner_keys_are_reversed_before_proving(self):
        self.assertEqual(canonical_pair('0x100->0x200', 'BF2.exe'), '0x00000100->0x00000200')
        self.assertEqual(canonical_pair('0x200->0x100', 'bf2_w32ded.exe'), '0x00000100->0x00000200')
        with self.assertRaises(ValueError):
            canonical_pair('0x200->0x100', 'other.exe')

    def test_identity_only_other_pair_and_missing_publisher_refuse(self):
        pair = (100, 200)
        self.assertFalse(complete_publisher([('counterpart-b', 'flow', *pair, 0)], pair))
        self.assertFalse(complete_publisher([('callee-body', 'flow', 100, 201, 0)], pair))
        self.assertTrue(complete_publisher([('callee-body', 'flow', *pair, 0)], pair))
        self.assertTrue(table_complete([True, True], True, True))
        self.assertFalse(table_complete([], True, True))
        self.assertFalse(table_complete([True, False], True, True))
        self.assertFalse(table_complete([True], False, True))
        self.assertFalse(table_complete([True], True, False))


if __name__ == '__main__':
    unittest.main()
