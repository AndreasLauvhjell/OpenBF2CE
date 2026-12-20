"""Read-only retail certificates and private-copy SEH ownership controls."""
import copy
import unittest

from input_paths import input_path
from pe_ledger import Image
from pe_flow import Flow
from seh_scope import paired


class ArrayUnwindScopes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            game = input_path(None, 'BF2_RETAIL_GAME_DIR')
            cls.flows = [Flow(game / name, Image(game / name), {})
                         for name in ('BF2.exe', 'bf2_w32ded.exe')]
        except (OSError, ValueError) as error:
            raise unittest.SkipTest(str(error))

    def mutate(self, address, raw):
        flows = copy.deepcopy(self.flows)
        pe = flows[1].pe
        pe.data = bytearray(pe.data)
        offset = pe.off(address)
        pe.data[offset:offset + len(raw)] = raw
        return flows

    def test_filter_and_handler_have_complete_owning_context(self):
        for entries, sizes in (((0x83da7d, 0x756c0e), [42, 42]),
                               ((0x83daa1, 0x756c32), [17, 17])):
            records = paired(self.flows, entries)
            self.assertEqual([r.body.size for r in records], sizes)
            self.assertEqual([r.parent.size for r in records], [94, 94])

    def test_operand_proof_consumes_the_context_certificate(self):
        from twin_operands import Operands
        flows = copy.deepcopy(self.flows)
        ops = Operands([f.pe for f in flows], [{}, {}], [{}, {}], flows, [], None)
        for entries in ((0x83da7d, 0x756c0e), (0x83daa1, 0x756c32)):
            ops.begin()
            ops.target(*entries, 'flow', 0)
            self.assertIn(('seh3-context', 'flow', 0x94f860, 0x815cc8, 0), ops.events)

    def test_handler_owned_by_another_parent_refuses(self):
        flows = self.mutate(0x815cd0, (0x756b67).to_bytes(4, 'little'))
        with self.assertRaisesRegex(ValueError, 'another parent'):
            paired(flows, (0x83da7d, 0x756c0e))

    def test_continuation_shared_by_two_parents_refuses(self):
        # A second prolog publishes the same scope, hence the same handler and
        # continuation. A shape match cannot choose one frame owner.
        flows = self.mutate(0x756b00, bytes.fromhex('6a1468c85c8100'))
        flows[1].pe.relocations.append(0x756b03)
        with self.assertRaisesRegex(ValueError, 'one owning parent'):
            paired(flows, (0x83daa1, 0x756c32))

    def test_one_scope_field_difference_refuses(self):
        flows = self.mutate(0x815cc8, (0xfffffffe).to_bytes(4, 'little'))
        with self.assertRaisesRegex(ValueError, 'missing in one image'):
            paired(flows, (0x83da7d, 0x756c0e))

    def test_arbitrary_instruction_or_data_referrer_shape_refuses(self):
        for address in (0x401001, 0x815c00):
            for target in (0x815cc8, 0x756c0e, 0x756c32):
                flows = self.mutate(address, target.to_bytes(4, 'little'))
                flows[1].pe.relocations.append(address)
                with self.subTest(address=address, target=target), self.assertRaisesRegex(ValueError, 'one owning parent'):
                    paired(flows, (0x83da7d, 0x756c0e))

    def test_changed_exception_code_or_saved_frame_or_return_refuses(self):
        for address, raw in ((0x756c21, b'\x62'), (0x756c34, b'\xe4'), (0x756c0c, b'\x0c')):
            with self.subTest(address=address), self.assertRaisesRegex(ValueError, 'differs'):
                paired(self.mutate(address, raw), (0x83da7d, 0x756c0e))

    def test_filter_cannot_be_paired_with_the_handler(self):
        with self.assertRaisesRegex(ValueError, 'different SEH role'):
            paired(self.flows, (0x83da7d, 0x756c32))


if __name__ == '__main__':
    unittest.main()
