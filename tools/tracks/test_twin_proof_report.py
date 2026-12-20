"""Synthetic accounting controls; no image comparisons or hold-out judgments."""
import csv
import hashlib
from pathlib import Path
import tempfile
import unittest

import twin_proof_report as report


class ProofReport(unittest.TestCase):
    def candidate_scope(self, root, addresses):
        path = root / 'tools/tracks/fixtures/twin-candidate-scope.csv'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('address\n' + '\n'.join(addresses) + '\n')

    def test_additional_candidates_do_not_change_the_frozen_population(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.candidate_scope(root, ['old', 'retained'])
            live = [dict(address='new'), dict(address='retained'), dict(address='old')]
            scoped, additional = report.scoped_candidates(root, live)
            self.assertEqual([r['address'] for r in scoped], ['retained', 'old'])
            self.assertEqual(additional, [live[0]])

    def test_missing_original_candidate_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.candidate_scope(root, ['missing'])
            with self.assertRaisesRegex(ValueError, 'incomplete fixed candidate comparison'):
                report.scoped_candidates(root, [dict(address='new')])

    def test_duplicate_candidate_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            self.candidate_scope(root, ['old'])
            with self.assertRaisesRegex(ValueError, 'incomplete fixed candidate comparison'):
                report.scoped_candidates(root, [dict(address='old'), dict(address='old')])

    def test_import_slots_are_not_counted_as_open_callee_rows(self):
        sites = [dict(address='caller', client_target='iat', evidence='c'),
                 dict(address='other', client_target='open', evidence='a'),
                 dict(address='refused', client_target='open', evidence='unproven')]
        body = [dict(address='open', body='')]
        self.assertEqual(report.open_callee_callers(sites, {'caller', 'other', 'refused'}, body), {'other'})

    def test_observed_and_missing_causes_are_distinct(self):
        for reason in ('masked bytes or masks differ', 'different import module or name',
                       'different read-only object bytes', 'different read-only object relocation masks',
                       'callee fallback: different function extents'):
            self.assertEqual(report.classification(reason), 'observed difference')
        for reason in ('unknown read-only object extent', 'unproved vtable object slot',
                       'callee fallback cycle', 'flow escaped search budget',
                       'stack slot after unknown call cleanup', 'different vtable slot count',
                       'different read-only object length'):
            self.assertEqual(report.classification(reason), 'missing proof')

    def test_changed_population_cannot_be_compared_to_the_baseline(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            def write(name, rows):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open('w', newline='') as stream:
                    writer = csv.DictWriter(stream, list(rows[0]))
                    writer.writeheader()
                    writer.writerows(rows)
            key = dict(address='0x1000', server='0x2000', basis='flow')
            write('tools/tracks/fixtures/twin-operand-scope.csv', [key])
            write('tools/tracks/fixtures/twin-export-pass-scope.csv', [key])
            write('docs/tracks/client/twin-operand-recheck.csv',
                  [dict(key, route=r, reason='') for r in ('flow', 'exported-ranges')])
            write('tools/tracks/fixtures/twin-proof-baseline.csv',
                  [dict(route='exported-ranges', population_sha256=hashlib.sha256(b'other').hexdigest(),
                        cause='', count='1')])
            with self.assertRaisesRegex(ValueError, 'stale twin proof baseline'):
                report.generate(root)


if __name__ == '__main__':
    unittest.main()
