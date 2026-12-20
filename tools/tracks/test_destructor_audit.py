"""Rejected-shape sampling binds every pair, including unsampled bytes."""
import copy
import unittest

import destructor_audit as audit


class RejectedDestructorSample(unittest.TestCase):
    def test_sample_is_distinct_reproducible_and_binds_the_population(self):
        rows = [dict(address=hex(0x1000 + n), server=hex(0x2000 + n),
                     client_sha256=str(n), dedicated_sha256=str(n + 1))
                for n in range(100)]
        selected = audit.sample(rows)
        self.assertEqual(selected, audit.sample(rows))
        self.assertEqual(len(selected), 40)
        self.assertEqual(len({r['address'] for r in selected}), 40)
        sampled = {r['address'] for r in selected}
        altered = copy.deepcopy(rows)
        next(r for r in altered if r['address'] not in sampled)['dedicated_sha256'] = 'changed'
        self.assertNotEqual(selected[0]['population'], audit.sample(altered)[0]['population'])
        self.assertTrue(all(not r['destruction_only'] and not r['evidence'] for r in selected))

    def test_small_population_keeps_every_pair_without_granting_a_judgment(self):
        rows = [dict(address='0x1000', server='0x2000', client_sha256='a',
                     dedicated_sha256='b')]
        selected = audit.sample(rows)
        self.assertEqual(len(selected), 1)
        self.assertEqual(selected[0]['address'], '0x1000')
        self.assertEqual(selected[0]['destruction_only'], '')


if __name__ == '__main__':
    unittest.main()
