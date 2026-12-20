"""Private-image controls for exception metadata; no parent admissions."""
import copy
from pathlib import Path
import tempfile
import unittest

from cpp_eh_context import paired, owned_body
from input_paths import input_path
from pe_ledger import Image
from pe_flow import Flow
import server_twins


class ExceptionMetadata(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            game = input_path(None, 'BF2_RETAIL_GAME_DIR')
            cls.game = game
            cls.images = [Image(game / name) for name in ('BF2.exe', 'bf2_w32ded.exe')]
        except (OSError, ValueError) as error:
            raise unittest.SkipTest(str(error))

    def changed(self, address, value):
        images = copy.deepcopy(self.images)
        pe = images[1]
        pe.data = bytearray(pe.data)
        offset = pe.off(address)
        pe.data[offset:offset+4] = value.to_bytes(4, 'little')
        return images

    def test_complete_chains_have_null_unwind_actions_and_catch_all_entries(self):
        for parents, states, catches in (((0x402530, 0x401f50), 2, 1), ((0x45b570, 0x45b1f0), 4, 2)):
            records = paired(self.images, parents)
            self.assertEqual([r['states'] for r in records], [states, states])
            self.assertEqual([len(r['catches']) for r in records], [catches, catches])
            self.assertTrue(all(not u['action'] for r in records for u in r['unwind']))

    def test_unwind_entry_differing_in_one_field_refuses(self):
        with self.assertRaisesRegex(ValueError, r'different consumed C\+\+ exception fields'):
            paired(self.changed(0x81697c, 0), (0x402530, 0x401f50))

    def test_changed_catch_flags_or_displacement_or_state_range_refuses(self):
        for address, value in ((0x81698c, 1), (0x816994, 4), (0x81699c+8, 0)):
            with self.subTest(address=address), self.assertRaisesRegex(ValueError, 'different consumed'):
                paired(self.changed(address, value), (0x402530, 0x401f50))

    def test_unrelocated_handler_target_or_wrong_parent_refuses(self):
        images = copy.deepcopy(self.images)
        images[1].relocations.remove(0x816998)
        with self.assertRaisesRegex(ValueError, r'unproved C\+\+ metadata pointer'):
            paired(images, (0x402530, 0x401f50))
        with self.assertRaisesRegex(ValueError, r'unproved C\+\+ frame owner'):
            paired(self.images, (0x402530, 0x401f51))

    def test_full_owned_bodies_include_the_continuation_and_rethrow_suffix(self):
        for parents, size in (((0x402530, 0x401f50), 509), ((0x45b570, 0x45b1f0), 551)):
            records = paired(self.images, parents)
            flows = [Flow(self.game/name, pe, {}) for name, pe in
                     zip(('BF2.exe', 'bf2_w32ded.exe'), self.images)]
            bodies = [owned_body(flow, record)[0] for flow, record in zip(flows, records)]
            self.assertEqual([b.size for b in bodies], [size, size])
            a, b = bodies
            reason = server_twins.compare(dict(address=hex(a.entry), server=hex(b.entry), size=str(a.size)),
                *self.images, {a.entry: a.ranges}, {b.entry: b.ranges},
                {pc: raw for pc, (raw, _) in a.instructions.items()},
                {pc: raw for pc, (raw, _) in b.instructions.items()})
            self.assertFalse(reason)

    def test_handler_shared_with_another_parent_refuses(self):
        # An existing catch-array relocation in another parent's metadata now
        # names this parent's handler. The local instruction shape is unchanged.
        images = self.changed(0x818ffc, 0x4020bc)
        with self.assertRaisesRegex(ValueError, 'ambiguous parent ownership'):
            paired(images, (0x402530, 0x401f50))

    def test_arbitrary_referrer_shape_cannot_escape_the_ownership_census(self):
        for value in (0x756e40, 0x8169b0, 0x81697c, 0x81699c, 0x81698c):
            images = self.changed(0x401001, value)
            images[1].relocations.append(0x401001)
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, 'ambiguous parent ownership'):
                paired(images, (0x402530, 0x401f50))

    def test_exported_continuation_requires_its_return_publisher_and_owning_join(self):
        records = paired(self.images, (0x402530, 0x401f50))
        for name, pe, record, continuation in zip(('BF2.exe', 'bf2_w32ded.exe'),
                self.images, records, (0x4026c2, 0x4020e2)):
            flow = Flow(self.game/name, pe, {continuation, continuation+3})
            body, joins = owned_body(flow, record)
            self.assertEqual(body.size, 509)
            self.assertIn(continuation, joins)

    def private_flow(self, temporary, site, raw):
        image = self.images[1]
        data = bytearray(image.data)
        offset = image.off(site)
        data[offset:offset+len(raw)] = raw
        path = Path(temporary) / 'dedicated.exe'
        path.write_bytes(data)
        return Flow(path, Image(path), {})

    def test_continuation_shared_by_two_parents_refuses(self):
        with tempfile.TemporaryDirectory() as temporary:
            for target in (0x4020e2, 0x4020e5):
                pc = 0x401000
                code = b'\xe9'+(target-pc-5).to_bytes(4, 'little', signed=True)
                flow = self.private_flow(temporary, pc, code)
                flow.entries.update((0x4020e2, 0x4020e5))
                record = paired([self.images[0], flow.pe], (0x402530, 0x401f50))[1]
                with self.subTest(target=target), self.assertRaisesRegex(ValueError, 'shared by different parents'):
                    owned_body(flow, record)

    def test_return_continuation_outside_the_parent_refuses(self):
        with tempfile.TemporaryDirectory() as temporary:
            flow = self.private_flow(temporary, 0x4020dd, (0x45b351).to_bytes(4, 'little'))
            record = paired([self.images[0], flow.pe], (0x402530, 0x401f50))[1]
            with self.assertRaisesRegex(ValueError, 'not an owning normal block'):
                owned_body(flow, record)

    def test_operand_proof_checks_the_complete_context_and_external_dependencies(self):
        from twin_operands import Operands
        flows = [Flow(self.game/name, pe, {}) for name, pe in
                 zip(('BF2.exe', 'bf2_w32ded.exe'), self.images)]
        ops = Operands(self.images, [{}, {}], [{}, {}], flows, [], None)
        ops.begin()
        ops.target(0x402530, 0x401f50, 'flow', 0)
        self.assertIn(('cpp-eh-context', 'flow', 0x950838, 0x8169b0, 0), ops.events)
        ops.begin()
        with self.assertRaisesRegex(ValueError, 'different import module or name'):
            ops.target(0x45b570, 0x45b1f0, 'flow', 0)


if __name__ == '__main__':
    unittest.main()
