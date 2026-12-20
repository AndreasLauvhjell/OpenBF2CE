"""Controls for diagnostic candidate ranking; no body admissions."""
import unittest
from order_pair_audit import disposition


class OrderCandidates(unittest.TestCase):
    def test_unique_ambiguous_and_missing_comparisons_are_distinct(self):
        self.assertEqual(disposition(10, [10]), 'confirmed (unique body shape)')
        self.assertEqual(disposition(10, [10, 10]), 'confirmed (unique body shape)')
        self.assertEqual(disposition(10, [10, 20]), 'ambiguous')
        self.assertEqual(disposition(10, [20, 30]), 'ambiguous')
        self.assertEqual(disposition(10, [20]), 'alternative neighbour: identity evidence required')
        self.assertEqual(disposition(10, []), 'not established: no equal body')
        self.assertEqual(disposition(10, [10], [20]), 'not established: incomplete comparison')


if __name__ == '__main__':
    unittest.main()
