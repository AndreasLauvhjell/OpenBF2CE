"""Diagnostic normalization gate tests; no retail behavior is modeled."""
import copy
import unittest

import diff_pairs as pairs
from test_server_twins import Image


class DiffPairs(unittest.TestCase):
    def rows(self):
        return [dict.fromkeys(pairs.FIELDS, '') | dict(
            address=f'0x{a:08X}', server=f'0x{a + 0x1000:08X}', size='1',
            comparison='addresses-only', client_sha256='a', dedicated_sha256='b')
            for a in range(0x1000, 0x1004)]

    def reviews(self, rows, fingerprint):
        return [dict(address=a, population_sha256=fingerprint, seed=str(pairs.SEED),
                     verdict='right', note='instruction judgment')
                for a in pairs.holdout_addresses(rows, sample=2)]

    def test_unequal_or_incomplete_bodies_never_propose_address_only(self):
        a, b = Image(0x1000, b'\x33\xc0\xc3'), Image(0x2000, b'\x33\xc0\xc3')
        scope = [dict(address='0x00001000', server='0x00002000', size='3')]
        ranges = [{a.base: [(a.base, 3)]}, {b.base: [(b.base, 3)]}]
        instructions = [{a.base: b'\x33\xc0', a.base + 2: b'\xc3'},
                        {b.base: b'\x33\xc0', b.base + 2: b'\xc3'}]
        self.assertEqual(pairs.classify(scope, [a, b], ranges, instructions)[0]['comparison'], 'addresses-only')
        b.data = b'\x33\xc9\xc3'
        instructions[1][b.base] = b'\x33\xc9'
        self.assertIn('semantic-kind-unresolved', pairs.classify(scope, [a, b], ranges, instructions)[0]['comparison'])
        b.data = b'\x33\xc0\xc3'
        instructions[1] = {}
        self.assertNotEqual(pairs.classify(scope, [a, b], ranges, instructions)[0]['comparison'], 'addresses-only')
        scope[0]['size'] = '2'
        self.assertIn('size-disagreement', pairs.classify(scope, [a, b], ranges, instructions)[0]['comparison'])

    def test_one_wrong_stale_missing_duplicate_or_empty_judgment_stops_rule(self):
        rows = self.rows()
        fingerprint = pairs.population_digest(rows, b'comparator')
        reviews = self.reviews(rows, fingerprint)
        pairs.approve(rows, reviews, fingerprint, sample=2)
        for key, value in [('verdict', 'wrong'), ('population_sha256', 'stale'),
                           ('seed', '0'), ('note', ' ')]:
            changed = copy.deepcopy(reviews)
            changed[0][key] = value
            with self.assertRaises(ValueError):
                pairs.approve(rows, changed, fingerprint, sample=2)
        for changed in [reviews[:1], reviews + reviews[:1], [reviews[0], reviews[0]]]:
            with self.assertRaises(ValueError):
                pairs.approve(rows, changed, fingerprint, sample=2)
        changed = copy.deepcopy(rows)
        changed[-1]['dedicated_sha256'] = 'changed unsampled body'
        with self.assertRaises(ValueError):
            pairs.approve(changed, reviews, pairs.population_digest(changed, b'comparator'), sample=2)
        self.assertNotEqual(fingerprint, pairs.population_digest(rows, b'new comparator'))

    def test_normalization_preserves_source_review_and_refuses_changed_pair(self):
        evidence = self.rows()[:1]
        source = [dict(image='BF2.exe', address=evidence[0]['address'], size='1',
                       symbol='recorded symbol', file='Code/Owner.cpp', status='todo',
                       commit='', kind='diff', server=evidence[0]['server'])]
        expected = dict(source[0], kind='same')
        self.assertEqual(pairs.normalize(source, evidence), [expected])
        self.assertEqual(source[0]['kind'], 'diff')
        self.assertEqual(pairs.normalize([expected], evidence), [expected])
        for key, value in [('size', '2'), ('server', '0x00003000'), ('kind', 'minor')]:
            with self.assertRaises(ValueError):
                pairs.normalize([dict(source[0], **{key: value})], evidence)
        with self.assertRaises(ValueError):
            pairs.normalize([], evidence)

    def test_ranges_and_bytes_both_bind_the_judgment(self):
        a = Image(0x1000, b'\xc3\x90\xc3')
        digest = pairs.body_digest(a, [(0x1000, 1), (0x1002, 1)])
        self.assertNotEqual(digest, pairs.body_digest(a, [(0x1000, 1), (0x1001, 1)]))
        a.data = b'\xc3\x90\x90'
        self.assertNotEqual(digest, pairs.body_digest(a, [(0x1000, 1), (0x1002, 1)]))
        with self.assertRaises(ValueError):
            pairs.body_digest(a, [(0x1000, 4)])


if __name__ == '__main__':
    unittest.main()
