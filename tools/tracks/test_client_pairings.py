"""Controls for candidate corrections, without source or body admissions."""
import copy
from pathlib import Path
import unittest
from unittest.mock import patch

from client_pairings import corrected, validate
from input_paths import input_path
from pe_ledger import Image


class CandidateCorrections(unittest.TestCase):
    def test_only_the_attested_candidate_is_corrected(self):
        row = dict(address='0x00446B10', server='0x00423640', kind='diff', size='11')
        result = corrected(row)
        self.assertEqual(result['server'], '0x00423630')
        self.assertEqual({k: result[k] for k in ('kind', 'size')}, dict(kind='diff', size='11'))
        self.assertEqual(row['server'], '0x00423640')
        self.assertEqual(corrected(result), result)
        with self.assertRaisesRegex(ValueError, 'unrecognized corrected candidate'):
            corrected(dict(row, server='0x00423650'))
        other = dict(row, address='0x00446B20')
        self.assertEqual(corrected(other), other)

    def test_complete_bodies_and_aligned_calls_are_required(self):
        try:
            game = input_path(None, 'BF2_RETAIL_GAME_DIR')
            images = [Image(game / name) for name in ('BF2.exe', 'bf2_w32ded.exe')]
        except (OSError, ValueError) as error:
            self.skipTest(str(error))
        with patch('client_pairings.Image', side_effect=images):
            validate(Path('unused'))
        for side, address, value in ((1, 0x42363e, 0x14), (0, 0x4453a8, 0x65),
                                     (1, 0x42364a, 0x10)):
            mutated = copy.deepcopy(images)
            pe = mutated[side]
            pe.data = bytearray(pe.data)
            pe.data[pe.off(address)] = value
            with self.subTest(address=address), patch('client_pairings.Image', side_effect=mutated):
                with self.assertRaisesRegex(ValueError, 'instruction changed'):
                    validate(Path('unused'))


if __name__ == '__main__':
    unittest.main()
