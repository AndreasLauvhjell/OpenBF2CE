"""Controls for diagnostic caller/data and bounded-run choices."""
import unittest
import copy
import os
from pathlib import Path

from order_pair_resolution import select, run_choice, literal_constraints, cstring, inspected_pairings
from pe_flow import Body
from pe_ledger import Image as PEImage
from test_twin_operands import Image


class CandidateChoices(unittest.TestCase):
    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail images not configured')
    def test_inspected_slot_correction_refuses_foreign_method_or_changed_constructor_or_caller(self):
        game = Path(os.environ['BF2_RETAIL_GAME_DIR'])
        originals = [PEImage(game / name) for name in ('BF2.exe', 'bf2_w32ded.exe')]
        self.assertEqual(inspected_pairings(originals)['0x0067CBC0']['server'], 0x620750)
        for address, code in ((0x7eb59c, (0x621120).to_bytes(4, 'little')),
                (0x621202, b'\x91'), (0x563420, b'\xe9'), (0x7eb5a0, b'\x01'),
                (0x6211e0, b'\x33'), (0x62076f, b'\x08')):
            images = [originals[0], copy.copy(originals[1])]
            images[1].data = bytearray(images[1].data)
            offset = images[1].off(address)
            images[1].data[offset:offset+len(code)] = code
            with self.subTest(address=address), self.assertRaises(ValueError):
                inspected_pairings(images)

    def test_operand_constraints_keep_the_last_character_and_missing_reference_count(self):
        images = [Image(0x1000), Image(0x10000)]
        bodies = []
        for pe in images:
            target, entry = pe.base+0x1000, pe.base+0x100
            raw = b'\x68'+target.to_bytes(4, 'little')
            pe.data[0x100:0x105] = raw
            pe.data[0x1000:0x1006] = b'hello\0'
            pe.relocations = [entry+1]
            pe.dword = lambda address, pe=pe: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
            bodies.append(Body(entry, {entry: (raw, 'push literal')}, [(entry, 5)], [], []))
        facts, error = literal_constraints(images, bodies)
        self.assertFalse(error)
        self.assertTrue(facts[0]['equal'])
        images[1].data[0x1004] = ord('!')
        facts, error = literal_constraints(images, bodies)
        self.assertFalse(facts[0]['equal'])
        images[1].relocations = []
        self.assertEqual(literal_constraints(images, bodies)[1], 'different relocated operand count')
        images[0].data[0x1fff:0x2003] = b'ab\0x'
        self.assertIsNone(cstring(images[0], images[0].base+0x1fff))

    def test_shape_alone_or_conflicting_callers_never_select_a_pair(self):
        self.assertIsNone(select({10, 20}, []))
        self.assertIsNone(select({10}, []))
        self.assertIsNone(select({10, 20}, [{10}, {20}]))
        self.assertIsNone(select({10, 20}, [{30}]))
        self.assertIsNone(select({10, 20}, [{10, 20}]))
        self.assertEqual(select({10, 20}, [{10}]), 10)
        self.assertEqual(select({10, 20, 30}, [{10, 20}, {20, 30}]), 20)

    def test_run_requires_both_unique_anchors_and_every_position(self):
        self.assertEqual(run_choice((0, 10), (4, 14), 2, {11, 12, 13}, [True]*5), 12)
        for left, right, candidates, steps in ((None, (4, 14), {12}, [True]*5),
                ((0, 10), None, {12}, [True]*5), ((0, 10), (4, 15), {12}, [True]*5),
                ((0, 10), (4, 14), {11, 13}, [True]*5), ((0, 10), (4, 14), {12}, [True]*4),
                ((0, 10), (4, 14), {12}, [True, False, True, True, True])):
            with self.subTest(left=left, right=right, candidates=candidates, steps=steps):
                self.assertIsNone(run_choice(left, right, 2, candidates, steps))


if __name__ == '__main__':
    unittest.main()
