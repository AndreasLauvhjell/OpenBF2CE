"""Hold-out and individual-record rejection contracts, without original images."""
import csv
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch
from types import SimpleNamespace

import client_classify
import twin_routes
import twin_operands
import console_bindings
from test_server_twins import Image
from pe_flow import Body


def write(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w', newline='') as stream:
        writer = csv.DictWriter(stream, list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


class TwinRoutes(unittest.TestCase):
    def test_decode_refusal_cannot_inherit_the_previous_rows_failure_witness(self):
        images = [Image(0x1000, b'\xc3'), Image(0x2000, b'\xc3')]
        for image in images:
            image.imports = {}
        ranges, instructions = ({}, {}), ({}, {})
        flows = [SimpleNamespace(entries=set(), body=Mock(side_effect=ValueError('invalid flow instruction')))
                 for _ in images]
        ops = twin_operands.Operands(images, ranges, instructions, flows, [], None)
        ops.refusal_witness = ('callee', 'flow', 0x9999, 0xaaaa)
        row = dict(address='0x1000', server='0x2000', size='1', kind='diff')
        with patch.object(twin_routes, 'verify_delete_wrappers'), \
                patch.object(twin_routes.compiler_variants, 'protection'):
            records = twin_routes.inspect([row], images, ranges, instructions, (), [], operands=ops,
                legacy_results={('0x1000', '0x2000', '1'): 'different function extents'})
        self.assertEqual(records[0]['reason'], 'invalid flow instruction')
        self.assertIsNone(ops.audit[-1]['witness'])

    def test_disproved_score_setter_pair_cannot_prove_a_callee(self):
        rows = [dict(address='0x005C94E0', server='0x00569910', kind='same'),
                dict(address='0x00401000', server='0x00402000', kind='same'),
                dict(address='0x00401010', server='', kind='same'),
                dict(address='0x00401020', server='0x00402020', kind='diff'),
                dict(address='0x00401030', server='0x00402030', kind='minor')]
        self.assertEqual(twin_routes.callee_twins(rows), {0x401000: 0x402000})
        # A later corrected ledger is not the disproved cross-slot pair.
        rows[0]['server'] = '0x00579450'
        self.assertEqual(twin_routes.callee_twins(rows)[0x5c94e0], 0x579450)

    def test_folded_console_diagnostics_keep_bounded_cells_and_exact_counts(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'docs/tracks/client').mkdir(parents=True)
            record = dict(address='0x00401000', server='0x00501000', size='1', legacy='different',
                          route='', basis='', reason='different', client_ranges=[], dedicated_ranges=[],
                          client_tables=[], dedicated_tables=[], slots=[], residual_kind='')
            bindings = [dict(image=console_bindings.CLIENT, initializer='0x00402000',
                             constructor=record['address'], slots='', source_reason='no invocation',
                             console_name=f'Owner{i}') for i in range(5000)]
            twin_routes.publish(root, [record], bindings)
            with (root / 'docs/tracks/client/twin-routes.csv').open() as stream:
                row = next(csv.DictReader(stream))
            self.assertIn('5000 owners', row['console_evidence'])
            self.assertLess(len(row['console_evidence']), 2048)

    def test_switch_case_order_cannot_be_hidden_by_equal_reachable_bytes(self):
        a = Body(0x1000, {}, [(0x1000, 32)], [], [(0x3000, [0x1010, 0x1018])])
        b = Body(0x2000, {}, [(0x2000, 32)], [], [(0x4000, [0x2010, 0x2018])])
        self.assertTrue(twin_routes.matching_switches(a, b))
        b.tables = [(0x4000, [0x2018, 0x2010])]
        self.assertFalse(twin_routes.matching_switches(a, b))

    def test_delete_wrappers_require_returning_free_import_and_exact_bytes(self):
        images = []
        for base, slot, module in ((0x402d10, 0x87f660, 'Memory.dll'),
                                   (0x402390, 0x783568, 'Memory_w32ded.dll')):
            code = bytes.fromhex('558bec5dff25') + slot.to_bytes(4, 'little')
            pe = Image(base, code + b'\xcc' * 6 + code)
            pe.imports = {slot: module + '!?bf_free@memory@hfe@dice@@YAXPAX@Z'}
            images.append(pe)
        twin_routes.verify_delete_wrappers(images)
        images[0].imports[0x87f660] = 'Other.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z'
        with self.assertRaisesRegex(ValueError, 'no longer imports bf_free'):
            twin_routes.verify_delete_wrappers(images)
        images[0].imports[0x87f660] = 'ExitProcess'
        with self.assertRaisesRegex(ValueError, 'no longer imports bf_free'):
            twin_routes.verify_delete_wrappers(images)
        images[0].imports[0x87f660] = 'Memory.dll!?bf_free@memory@hfe@dice@@YAXPAX@Z'
        images[1].data = images[1].data[:-1] + bytes([images[1].data[-1] ^ 1])
        with self.assertRaisesRegex(ValueError, 'wrapper changed'):
            twin_routes.verify_delete_wrappers(images)

    def test_wrong_stale_or_accepted_control_stops_the_route(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            fixture = root / 'tools/tracks/fixtures'
            records, reviews = [], []
            for group, (basis, seed) in enumerate(twin_routes.HOLDOUT_SEEDS.items()):
                population = [f'0x{0x401000 + group * 0x1000 + i * 16:08X}' for i in range(30)]
                digest = hashlib.sha256('\n'.join(population).encode()).hexdigest()
                records += [dict(address=a, basis=basis, route='server-twin', reason='') for a in population]
                reviews += [dict(address=a, basis=basis, seed=seed, population_sha256=digest,
                                 judgment='right', detail='Synthetic instruction judgment') for a in population]
            controls = [dict(address=f'0x{0x501000 + i * 16:08X}') for i in range(10)]
            records += [dict(address=r['address'], basis='', route='', reason='different operand') for r in controls]
            write(fixture / 'twin-route-holdout.csv', reviews)
            write(fixture / 'twin-route-controls.csv', controls)
            twin_routes.verify_holdouts(root, records)
            write(fixture / 'twin-operand-scope.csv',
                  [dict(address=r['address'], basis=r['basis']) for r in reviews])
            refused = [dict(r, basis='', route='', reason='missing proof') for r in records]
            # Tightening may leave fewer than thirty current passes, even zero.
            # It validates the frozen judgments without sampling a new cohort.
            twin_routes.verify_holdouts(root, refused, tightened=True)
            reviews[0]['judgment'] = 'wrong'
            write(fixture / 'twin-route-holdout.csv', reviews)
            with self.assertRaisesRegex(ValueError, 'wrong or stale'):
                twin_routes.verify_holdouts(root, records)
            reviews[0]['judgment'] = 'right'
            write(fixture / 'twin-route-holdout.csv', reviews)
            records.append(dict(address='0x00403000', basis='flow', route='server-twin', reason=''))
            with self.assertRaisesRegex(ValueError, 'wrong or stale'):
                twin_routes.verify_holdouts(root, records)
            records.pop()
            records[-1]['route'] = 'compiler-variant-twin'
            with self.assertRaisesRegex(ValueError, 'negative control accepted'):
                twin_routes.verify_holdouts(root, records)

    def test_individual_identity_requires_image_bytes_and_imported_key(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / 'tools/tracks/fixtures/client-individual-bodies.csv'
            pe = Image(0x401000, b'\xc3')
            digest = hashlib.sha256(pe.data).hexdigest()
            row = dict(address='0x00401000', size='7', body='library', library='MSVC CRT',
                       span='1', sha256=digest, detail='Synthetic irregular inventory entry')
            write(path, [row])
            with patch.object(client_classify, 'REVIEWED_SHA256', digest), \
                    patch.object(client_classify.client, 'load_ledger', return_value=[dict(address=row['address'], size='7')]):
                self.assertEqual(client_classify.individual_inventory(root, pe)[0]['body'], 'library')
                row['sha256'] = '0' * 64
                write(path, [row])
                with self.assertRaisesRegex(ValueError, 'bytes mismatch'):
                    client_classify.individual_inventory(root, pe)
                row['sha256'] = digest
                row['size'] = '8'
                write(path, [row])
                with self.assertRaisesRegex(ValueError, 'key mismatch'):
                    client_classify.individual_inventory(root, pe)


if __name__ == '__main__':
    unittest.main()
