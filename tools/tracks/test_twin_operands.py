"""Synthetic adversarial controls for masked references; no engine fixtures."""
import unittest
from unittest.mock import Mock
import twin_operands as op
from pe_flow import Body


class Image:
    def __init__(self, base):
        self.base = base
        self.data = bytearray(0x4000)
        self.relocations = []
        self.imports = {}
        self.extents = {name: (base + offset, 0x1000, offset, 0x1000)
                        for name, offset in (('.text', 0), ('.rdata', 0x1000), ('.data', 0x2000))}

    def off(self, address):
        return address - self.base if self.base <= address < self.base + len(self.data) else None

    def section(self, address):
        if self.off(address) is None:
            return None
        return '.text' if address < self.base + 0x1000 else '.rdata' if address < self.base + 0x2000 else '.data'


class OperandControls(unittest.TestCase):
    def setUp(self):
        self.images = [Image(0x1000), Image(0x10000)]
        ledger = [dict(address='0x1100', server='0x10100', kind='same')]
        self.ops = op.Operands(self.images, ({}, {}), ({}, {}), (), ledger, None)
        bodies = []
        for image in self.images:
            image.data[0x100] = 0xc3
            entry = image.base + 0x100
            body = Body(entry, {entry: (b'\xc3', 'ret')}, [(entry, 1)], [], [])
            def decode(address, budget, body=body):
                if address != body.entry:
                    raise ValueError('unknown fixture callee')
                return body
            bodies.append(Mock(body=Mock(side_effect=decode)))
        self.ops.flows = bodies
        self.ops.begin()

    def globals_fixture(self):
        for side, image in enumerate(self.images):
            base, entry = image.base + 0x2000, image.base + 0x100
            self.ops.references_by_section[side]['.data'] = [base, base+4, base+8, base+16, base+20]
            self.ops.census.users[side][base] = {entry}
            self.ops.census.users[side][base+16] = {entry}
            image.data[0x2000:0x2004] = (123).to_bytes(4, 'little')
            image.data[0x2010:0x2014] = (456).to_bytes(4, 'little')
        self.ops.census.proposals[0x3000] = {0x12000}
        self.ops.census.reverse_proposals[0x12000] = {0x3000}

    def test_only_same_kind_supplies_identity(self):
        for kind in ('diff', 'minor', 'layout', 'lib', 'stub', 'unmatched'):
            self.assertEqual(op.callee_twins([dict(address='0x1100', server='0x10100', kind=kind)]), {})

    def test_same_ledger_pair_still_requires_its_body(self):
        self.images[1].data[0x100] = 0xcc
        with self.assertRaisesRegex(ValueError, 'incomplete disassembly'):
            self.ops.target(0x1100, 0x10100, 'flow', 0)

    def test_printable_prefixes_do_not_hide_numeric_or_record_tails(self):
        for prefix in (b' \0\0\0', b'ab\0\0'):
            for image, value in zip(self.images, (1, 2)):
                image.data[0x1000:0x1010] = prefix + b'\0' * 8 + value.to_bytes(4, 'little')
            self.ops.references_by_section = [{'.rdata': [0x2010]}, {'.rdata': [0x11010]}]
            self.ops.cache.clear()
            with self.assertRaisesRegex(ValueError, 'object bytes'):
                self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_one_character_strings_allow_only_bounded_zero_padding(self):
        for unit in (1, 2):
            for side, image in enumerate(self.images):
                raw = 'x'.encode('ascii' if unit == 1 else 'utf-16-le') + b'\0' * unit
                image.data[0x1000:0x1008] = raw + b'\0' * (4-len(raw)) + bytes([side+1])*4
                self.ops.references_by_section[side] = {'.rdata': [image.base+0x1004]}
            self.ops.cache.clear()
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
            self.assertTrue(any(e[0] == 'string-object' for e in self.ops.events))

    def test_indexed_base_ignores_same_user_interior_references(self):
        for side, image in enumerate(self.images):
            base = image.base+0x1000
            self.ops.census.indexed[side].add(base)
            self.ops.census.indexed[side].add(base+16)
            self.ops.census.sources[side][base] = {('code', image.base+0x100)}
            self.ops.census.sources[side][base+4] = {('code', image.base+0x100)}
            self.ops.census.sources[side][base+16] = {('code', image.base+0x200)}
            self.ops.references_by_section[side] = {'.rdata': [base+4, base+16]}
            image.data[0x1000:0x1010] = b' \0\0\0' + b'\x01' * 12
        self.assertEqual(self.ops.extent(0, 0x2000, indexed=True), 16)
        self.images[1].data[0x100c] = 2
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.ops.census.sources[1][0x11010] = {('code', 0x10100)}
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'unknown indexed object extent'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_single_user_global_needs_nonzero_initializer_or_neighbours(self):
        self.globals_fixture()
        for image in self.images:
            image.data[0x2000:0x2004] = b'\0' * 4
        with self.assertRaisesRegex(ValueError, 'unanchored single-user'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.ops.cache.clear()
        self.ops.census.users[1][0x12000] = {0x10200}
        with self.assertRaisesRegex(ValueError, 'reference identity'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_nonzero_global_initial_values_are_compared(self):
        self.globals_fixture()
        self.images[1].data[0x2003] = 1
        with self.assertRaisesRegex(ValueError, 'writable initial value'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_multi_user_global_cannot_establish_its_own_identity(self):
        self.globals_fixture()
        for image in self.images:
            image.data[0x2000:0x2004] = b'\0' * 4
        self.ops.census.users[0][0x3000].add(0x1200)
        self.ops.census.users[1][0x12000].add(0x10200)
        self.ops.census.pairs[0x1200] = 0x10200
        self.ops.callee = Mock(side_effect=lambda route, a, b:
            self.ops.data(0x3000, 0x12000, ('', ''), route, 0))
        with self.assertRaisesRegex(ValueError, 'unestablished writable global reference identities'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.assertNotIn(0x3000, self.ops.globals)

    def test_single_user_global_can_use_two_proved_positional_neighbours(self):
        self.globals_fixture()
        self.ops.initial_anchors = {0x3000: 0x12000, 0x3010: 0x12010}
        for side, image in enumerate(self.images):
            self.ops.census.users[side][image.base+0x2004] = {image.base+0x100}
        self.ops.data(0x3004, 0x12004, ('', ''), 'flow', 0)
        self.assertTrue({0x3000, 0x3004, 0x3010} <= self.ops.pending.keys())
        self.images[1].data[0x2013] = 1
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'writable initial value'):
            self.ops.data(0x3004, 0x12004, ('', ''), 'flow', 0)

    def test_later_conflicts_revoke_all_earlier_root_and_audit_passes(self):
        self.globals_fixture()
        self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.ops.commit()
        row = dict(address='0x1100', server='0x10100')
        self.ops.record(row, 'flow', '')
        records = [dict(row, route='server-twin', basis='flow', reason='', dependencies=list(self.ops.events))]
        self.ops.census.proposals[0x3000].add(0x12004)
        self.ops.settle_conflicts(records)
        self.assertFalse(records[0]['route'])
        self.assertIn('conflict', self.ops.audit[0]['reason'])
        self.assertNotIn(0x3000, self.ops.globals)
        with self.assertRaisesRegex(ValueError, 'conflict'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_global_targets_in_data_records_participate_in_conflicts(self):
        self.globals_fixture()
        self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        for image, target in zip(self.images, (0x3000, 0x12004)):
            image.data[0x1000:0x1004] = target.to_bytes(4, 'little')
            image.relocations = [image.base+0x1000]
        with self.assertRaisesRegex(ValueError, 'mapping conflict'):
            self.ops.object_bytes(0x2000, 0x11000, 4, 'flow', 0)
        with self.assertRaisesRegex(ValueError, 'mapping conflict'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_census_distinguishes_scalar_reads_from_indexed_and_escaped_bases(self):
        instructions, ranges = [], []
        for image in self.images:
            base, pc = image.base+0x1000, image.base+0x100
            ins = op.server_twins.Instructions()
            for prefix, offset, text in ((b'\xa1', 0, 'mov eax, dword ptr [0x{:x}]'),
                    (bytes.fromhex('8b0485'), 16, 'mov eax, dword ptr [eax*4 + 0x{:x}]'),
                    (b'\xb9', 32, 'mov ecx, 0x{:x}'),
                    (b'\x05', 48, 'add eax, 0x{:x}'),
                    (bytes.fromhex('ff35'), 64, 'push dword ptr [0x{:x}]')):
                raw = prefix+(base+offset).to_bytes(4, 'little')
                image.data[pc-image.base:pc-image.base+len(raw)] = raw
                image.relocations.append(pc+len(prefix))
                ins[pc], ins.texts[pc] = raw, text.format(base+offset)
                pc += len(raw)
            image.relocations.sort()
            instructions.append(ins)
            ranges.append({image.base+0x100: [(image.base+0x100, pc-image.base-0x100)]})
        ops = op.Operands(self.images, ranges, instructions, (), [], None)
        self.assertNotIn(0x2000, ops.census.indexed[0])
        self.assertIn(0x2010, ops.census.indexed[0])
        self.assertIn(0x2020, ops.census.indexed[0])
        self.assertIn(0x2030, ops.census.indexed[0])
        self.assertNotIn(0x2040, ops.census.indexed[0])

    def test_partial_writes_do_not_bound_an_escaped_static_object(self):
        instructions, ranges = [], []
        for image in self.images:
            base, entry = image.base+0x2000, image.base+0x100
            ins = op.server_twins.Instructions()
            pc = entry
            for offset in (0, 4):
                raw = bytes.fromhex('c705')+(base+offset).to_bytes(4, 'little')+b'\0'*4
                ins[pc], ins.texts[pc] = raw, f'mov dword ptr [{base+offset:#x}], 0x0'
                image.relocations.append(pc+2)
                pc += len(raw)
            ins[pc], ins.texts[pc] = b'\xb8'+base.to_bytes(4, 'little'), f'mov eax, {base:#x}'
            image.relocations.append(pc+1)
            ins[pc+5], ins.texts[pc+5] = b'\xc3', 'ret'
            for address, code in ins.items():
                image.data[address-image.base:address-image.base+len(code)] = code
            image.relocations.sort()
            instructions.append(ins)
            ranges.append({entry: [(entry, pc+6-entry)]})
        ops = op.Operands(self.images, ranges, instructions, (), [], None)
        with self.assertRaisesRegex(ValueError, 'unknown indexed object extent'):
            ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.assertFalse(ops.globals)
        # An independently materialized neighbour supplies a real bound. The
        # two writes above cannot make the escaped object eight bytes long.
        for side, image in enumerate(self.images):
            entry, neighbour = image.base+0x200, image.base+0x2010
            raw = b'\xb8'+neighbour.to_bytes(4, 'little')
            instructions[side][entry], instructions[side].texts[entry] = raw, f'mov eax, {neighbour:#x}'
            instructions[side][entry+5], instructions[side].texts[entry+5] = b'\xc3', 'ret'
            image.data[0x200:0x206] = raw+b'\xc3'
            image.relocations.append(entry+1)
            image.relocations.sort()
            ranges[side][entry] = [(entry, 6)]
        ops = op.Operands(self.images, ranges, instructions, (), [], None)
        self.assertEqual(ops.extent(0, 0x3000, indexed=True), 16)
        self.assertEqual(ops.extent(1, 0x12000, indexed=True), 16)

    def test_initialized_global_function_pointer_uses_target_rule(self):
        self.globals_fixture()
        for side, image in enumerate(self.images):
            image.data[0x2000:0x2004] = (image.base+0x100).to_bytes(4, 'little')
            image.relocations = [image.base+0x2000]
        self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.images[1].data[0x2000:0x2004] = (0x10200).to_bytes(4, 'little')
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'unknown fixture callee'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_self_pointer_initializer_is_not_independent_global_identity(self):
        self.globals_fixture()
        for image in self.images:
            address = image.base+0x2000
            image.data[0x2000:0x2004] = address.to_bytes(4, 'little')
            image.relocations = [address]
        with self.assertRaisesRegex(ValueError, 'unestablished writable global reference identities'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)

    def test_swapped_callee_and_delete_helper_refused(self):
        self.ops.target(0x1100, 0x10100, 'exported-ranges', 0)
        for route in ('exported-ranges', 'flow', 'compiler-variant-twin'):
            for target in (0x10200, 0x10300):
                with self.assertRaises(ValueError):
                    self.ops.target(0x1100, target, route, 0)

    def test_swapped_global_refused_and_failed_transaction_cannot_poison_mapping(self):
        self.globals_fixture()
        self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.ops.commit()
        self.ops.begin()
        self.ops.census.proposals[0x3000].add(0x12004)
        with self.assertRaisesRegex(ValueError, 'mapping conflict'):
            self.ops.data(0x3000, 0x12004, ('', ''), 'compiler-variant-twin', 0)
        # The genuine earlier root also refuses once both proposals are known.
        with self.assertRaisesRegex(ValueError, 'mapping conflict'):
            self.ops.data(0x3000, 0x12000, ('', ''), 'flow', 0)
        self.ops.data(0x3010, 0x12010, ('', ''), 'flow', 0)
        self.ops.begin()
        self.assertNotIn(0x3010, self.ops.globals)

    def test_swapped_string_and_constant_refused(self):
        for image in self.images:
            image.data[0x1000:0x1006] = b'alpha\0'
            image.data[0x1010:0x1015] = b'beta\0'
        self.ops.references_by_section = [{'.rdata': [0x2006, 0x2015]}, {'.rdata': [0x11006, 0x11015]}]
        self.ops.data(0x2000, 0x11000, ('push 0x2000', 'push 0x11000'), 'flow', 0)
        with self.assertRaisesRegex(ValueError, 'string bytes'):
            self.ops.data(0x2000, 0x11010, ('push 0x2000', 'push 0x11010'), 'compiler-variant-twin', 0)
        with self.assertRaisesRegex(ValueError, 'accessed bytes'):
            self.ops.data(0x2000, 0x11010, ('fld dword ptr [0x2000]', 'fld dword ptr [0x11010]'), 'flow', 0)

    def test_import_module_and_name_are_both_required(self):
        a, b = self.images
        a.imports[0x2000] = 'Memory.dll!free'
        b.imports[0x11000] = 'MEMORY.DLL!free'
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        for name in ('Other.dll!free', 'Memory.dll!delete'):
            b.imports[0x11000] = name
            with self.assertRaisesRegex(ValueError, 'import module or name'):
                self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_zero_leading_constants_are_not_empty_strings(self):
        self.images[0].data[0x1020:0x1028] = bytes.fromhex('0000803f00000000')
        self.images[1].data[0x1020:0x1028] = bytes.fromhex('0000004000000000')
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2020, 0x11020, ('push 0x2020', 'push 0x11020'), 'flow', 0)
        with self.assertRaisesRegex(ValueError, 'accessed bytes'):
            self.ops.data(0x2020, 0x11020,
                ('fld dword ptr [0x2020]', 'fld dword ptr [0x11020]'), 'flow', 0)

    def test_nonprintable_record_compares_the_complete_object(self):
        for image, flag in zip(self.images, (1, 2)):
            image.data[0x1000:0x1008] = (1).to_bytes(4, 'little') + flag.to_bytes(4, 'little')
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2000, 0x11000, ('push 0x2000', 'push 0x11000'), 'flow', 0)

    def test_vtable_and_function_pointer_use_target_rule(self):
        for image, table, target in zip(self.images, (0x2000, 0x11000), (0x1100, 0x10100)):
            image.data[0x1000:0x1004] = target.to_bytes(4, 'little')
            image.relocations.append(table)
            image.vtable_heads.add(table)
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.ops.references_by_section = [{'.rdata': [0x2004]}, {'.rdata': [0x11004]}]
        self.ops.data(0x2000, 0x11000, ('', ''), 'exported-ranges', 0)
        self.images[1].data[0x1000:0x1004] = (0x10200).to_bytes(4, 'little')
        self.ops.cache.clear()
        with self.assertRaises(ValueError):
            self.ops.data(0x2000, 0x11000, ('', ''), 'exported-ranges', 0)
        with self.assertRaises(ValueError):
            self.ops.data(0x1100, 0x10200, ('', ''), 'exported-ranges', 0)

    def test_pointer_record_cannot_discard_uncompared_tail_as_a_vtable(self):
        for image, table, target, flag in zip(self.images, (0x2000, 0x11000),
                                             (0x1100, 0x10100), (1, 2)):
            image.data[0x1000:0x1008] = target.to_bytes(4, 'little') + flag.to_bytes(4, 'little')
            image.relocations.append(table)
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.ops.references_by_section = [{'.rdata': [0x2008]}, {'.rdata': [0x11008]}]
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2000, 0x11000, ('push 0x2000', 'push 0x11000'), 'flow', 0)

    def test_coinductive_group_passes_only_if_every_body_passes(self):
        for bad in (False, True):
            self.ops.cache.clear()
            def callee(route, a, b):
                if a == 0x1200:
                    self.ops.target(0x1300, 0x10300, route, 0)
                    self.ops.target(0x1400, 0x10400, route, 0)
                elif a == 0x1300:
                    self.ops.target(0x1200, 0x10200, route, 0)
                elif bad:
                    raise ValueError('masked bytes or masks differ')
            self.ops.callee = Mock(side_effect=callee)
            if bad:
                for a, b in ((0x1200, 0x10200), (0x1300, 0x10300)):
                    with self.assertRaisesRegex(ValueError, 'masked bytes'):
                        self.ops.target(a, b, 'flow', 0)
                self.assertEqual(self.ops.callee.call_count, 4)
            else:
                self.ops.target(0x1200, 0x10200, 'flow', 0)
                self.assertTrue(any(e[0] == 'coinductive-group' for e in self.ops.events))
                self.ops.target(0x1300, 0x10300, 'flow', 0)
                self.assertEqual(self.ops.callee.call_count, 3)

    def test_long_acyclic_chain_is_memoised_without_a_depth_bound(self):
        def callee(route, a, b):
            if a < 0x1800:
                self.ops.target(a + 1, b + 1, route, 0)
        self.ops.callee = Mock(side_effect=callee)
        self.ops.target(0x1200, 0x10200, 'flow', 0)
        self.assertEqual(self.ops.callee.call_count, 1537)
        self.ops.target(0x1201, 0x10201, 'flow', 0)
        self.assertEqual(self.ops.callee.call_count, 1537)

    def test_cached_proof_rechecks_global_requirements(self):
        self.globals_fixture()
        def callee(route, a, b):
            self.ops.data(0x3000, 0x12000, ('', ''), route, 0)
        self.ops.callee = Mock(side_effect=callee)
        self.ops.target(0x1200, 0x10200, 'flow', 0)
        self.ops.begin()
        self.ops.census.proposals[0x3000].add(0x12004)
        with self.assertRaisesRegex(ValueError, 'mapping conflict'):
            self.ops.target(0x1200, 0x10200, 'flow', 0)
        self.assertEqual(self.ops.callee.call_count, 2)  # Root and independently checked census user.
        self.ops.begin()
        self.ops.census.proposals[0x3000].remove(0x12004)
        self.ops.target(0x1200, 0x10200, 'flow', 0)

    def test_callee_extents_are_decoded_even_with_wrong_or_missing_exports(self):
        for image in self.images:
            image.data[0x200] = 0xc3
        bodies = [Body(a, {a: (b'\xc3', 'ret')}, [(a, 1)], [], []) for a in (0x1200, 0x10200)]
        self.ops.flows = [Mock(body=Mock(return_value=body)) for body in bodies]
        self.ops.ranges = ({0x1200: [(0x1200, 99)]}, {})
        for route in ('exported-ranges', 'flow', 'compiler-variant-twin'):
            self.ops.target(0x1200, 0x10200, route, 0)
        for flow in self.ops.flows:
            self.assertEqual(flow.body.call_count, 3)
        self.images[1].data[0x200] = 0xcc
        bodies[1].instructions[0x10200] = b'\xcc', 'int3'
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'masked bytes or masks differ'):
            self.ops.target(0x1200, 0x10200, 'flow', 0)

    def test_call_evidence_establishes_a_missing_tail_entry_for_the_decoder(self):
        instructions, ranges, flows = [], [], []
        for image in self.images:
            ins = op.server_twins.Instructions()
            root, target, caller = (image.base + n for n in (0x100, 0x200, 0x50))
            for pc, opcode, dest, mnemonic in ((root, 0xe9, target, 'jmp'),
                                               (caller, 0xe8, target, 'call')):
                raw = bytes([opcode]) + (dest-pc-5).to_bytes(4, 'little', signed=True)
                image.data[pc-image.base:pc-image.base+5] = raw
                ins[pc], ins.texts[pc] = raw, f'{mnemonic} {dest:#x}'
            image.data[0x200] = 0xc3
            ins[target], ins.texts[target] = b'\xc3', 'ret'
            rs = {root: [(root, 5)]}  # The called tail entry has no exported range.
            instructions.append(ins)
            ranges.append(rs)
            flows.append(op.pe_flow.Flow(None, image, rs, ins))
        ops = op.Operands(self.images, ranges, instructions, flows, [], None)
        ops.begin()
        ops.target(0x1100, 0x10100, 'flow', 0)
        self.assertEqual({e[2] for e in ops.events if e[0] == 'callee-body'}, {0x1100, 0x1200})

    def test_strings_compare_last_character_and_ignore_different_neighbours(self):
        for unit in (1, 2):
            for different in (False, True):
                for image, text, neighbour in zip(self.images, ('alpha', 'alphb' if different else 'alpha'), (b'LEFT', b'RIGHT')):
                    raw = text.encode('ascii' if unit == 1 else 'utf-16-le') + b'\0' * unit + neighbour
                    image.data[0x1000:0x1000+len(raw)] = raw
                self.ops.cache.clear()
                length = 6 * unit
                self.ops.references_by_section = [{'.rdata': [0x2000+length]}, {'.rdata': [0x11000+length]}]
                if different:
                    with self.assertRaisesRegex(ValueError, 'string bytes'):
                        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
                else:
                    self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_pointer_table_swapped_entry_refuses_and_relocations_are_not_raw_bytes(self):
        self.ops.twins[0x1200] = 0x10200
        flows = []
        for image in self.images:
            bodies = {}
            for offset, value in ((0x100, 1), (0x200, 2)):
                entry = image.base + offset
                raw = b'\xb8' + value.to_bytes(4, 'little')
                image.data[offset:offset+6] = raw + b'\xc3'
                bodies[entry] = Body(entry, {entry: (raw, f'mov eax, {value:#x}'),
                                            entry + 5: (b'\xc3', 'ret')}, [(entry, 6)], [], [])
            flows.append(Mock(body=Mock(side_effect=lambda entry, budget, bs=bodies: bs[entry])))
        self.ops.flows = flows
        for side, (image, targets) in enumerate(zip(self.images, ((0x1100, 0x1200), (0x10100, 0x10200)))):
            image.data[0x1000:0x1008] = b''.join(x.to_bytes(4, 'little') for x in targets)
            base = image.base + 0x1000
            image.relocations = [base, base + 4]
            self.ops.references_by_section[side] = {'.rdata': [base + 8]}
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        image = self.images[1]
        image.data[0x1000:0x1008] = image.data[0x1004:0x1008] + image.data[0x1000:0x1004]
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'callee fallback: masked bytes or masks differ'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_nonprintable_wide_tail_cannot_fall_back_to_first_ascii_character(self):
        for image, text in zip(self.images, ('alpha', 'alph\x01')):
            raw = text.encode('utf-16-le') + b'\0\0'
            image.data[0x1000:0x1000+len(raw)] = raw
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_next_reference_and_section_end_bound_the_object(self):
        ins = [op.server_twins.Instructions(), op.server_twins.Instructions()]
        for side, image in enumerate(self.images):
            base = image.base + 0x1000
            image.relocations = [base + 0x100]
            image.data[0x1100:0x1104] = (base + 12).to_bytes(4, 'little')
            ins[side].texts[image.base] = f'push {base + 8:#x}'
        ops = op.Operands(self.images, ({}, {}), ins, (), [], None)
        self.assertEqual(ops.extent(0, 0x2000), 8)
        self.assertEqual(ops.extent(0, 0x2008), 4)
        self.assertEqual(ops.extent(0, 0x2ffc), 4)

    def test_vtable_interior_reference_does_not_end_slots(self):
        for side, (image, target) in enumerate(zip(self.images, (0x1100, 0x10100))):
            base = image.base + 0x1000
            image.data[0x1000:0x1008] = target.to_bytes(4, 'little') * 2
            image.relocations = [base, base + 4]
            image.vtable_heads = {base}
            self.ops.references_by_section[side] = {'.rdata': [base, base + 4]}
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.ops.cache.clear()
        self.ops.references_by_section[1] = {'.rdata': [0x11000, 0x11008]}
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.images[1].vtable_heads.add(0x11004)
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'adjacent head without RTTI'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_vtable_does_not_include_next_tables_rtti_locator(self):
        for side, (image, target) in enumerate(zip(self.images, (0x1100, 0x10100))):
            base = image.base + 0x1000
            image.data[0x1000:0x100c] = (target.to_bytes(4, 'little') +
                (base + 0x100).to_bytes(4, 'little') + target.to_bytes(4, 'little'))
            image.relocations = [base, base + 4, base + 8]
            image.vtable_heads = {base, base + 8}
            self.ops.references_by_section[side] = {'.rdata': [base + 8]}
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.assertEqual(self.ops.extent(0, 0x2000), 8)  # An arbitrary pointer is not RTTI.
        for side, image in enumerate(self.images):
            base = image.base + 0x1000
            image.data[0x110c:0x1110] = (base + 0x200).to_bytes(4, 'little')
            image.data[0x1208:0x1213] = b'.?AVTest@@\0'
            image.relocations.append(base + 0x10c)
            image.relocations.sort()
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        # A name/TD prefix alone is not a complete locator/hierarchy proof.
        self.assertEqual(self.ops.extent(0, 0x2000), 8)
        for image in self.images:
            base = image.base + 0x1000
            for offset, value in ((0x110, base+0x300), (0x200, base+8),
                                  (0x30c, base+0x340), (0x340, base+0x380), (0x380, base+0x200)):
                image.data[0x1000+offset:0x1004+offset] = value.to_bytes(4, 'little')
                image.relocations.append(base+offset)
            image.data[0x1308:0x130c] = (1).to_bytes(4, 'little')
            image.data[0x138c:0x1390] = (0xffffffff).to_bytes(4, 'little')
            image.relocations.sort()
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.assertEqual(self.ops.extent(0, 0x2000), 4)
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_vtable_ends_at_first_noncode_word_in_both_images(self):
        for side, (image, target) in enumerate(zip(self.images, (0x1100, 0x10100))):
            base = image.base + 0x1000
            image.data[0x1000:0x1008] = target.to_bytes(4, 'little') + b'\0' * 4
            image.relocations = [base]
            image.vtable_heads = {base}
            self.ops.references_by_section[side] = {'.rdata': [base + 8]}
        self.ops.relocations = [set(pe.relocations) for pe in self.images]
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.images[1].data[0x1004] = 1
        self.ops.cache.clear()
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.images[1].data[0x1004:0x1008] = (0x10100).to_bytes(4, 'little')
        self.images[1].relocations.append(0x11004)
        self.ops.relocations[1].add(0x11004)
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'unknown vtable extent'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_object_lengths_relocation_masks_and_partial_words_refuse(self):
        for image in self.images:
            image.data[0x1000:0x1008] = b'\x01' * 8
        self.ops.references_by_section = [{'.rdata': [0x2008]}, {'.rdata': [0x11004]}]
        with self.assertRaisesRegex(ValueError, 'object extent'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.ops.references_by_section[1] = {'.rdata': [0x11008]}
        self.ops.cache.clear()
        self.images[0].relocations = [0x2000]
        with self.assertRaisesRegex(ValueError, 'relocation masks'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.images[0].relocations = [0x2006]
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'partial read-only'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_readonly_pointer_cycles_compare_all_nonpointer_bytes(self):
        for side, image in enumerate(self.images):
            base = image.base + 0x1000
            image.data[0x1000:0x1008] = base.to_bytes(4, 'little') + b'\x01' * 4
            image.relocations = [base]
            self.ops.references_by_section[side] = {'.rdata': [base + 8]}
        self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)
        self.images[1].data[0x1007] = 2
        self.ops.cache.clear()
        with self.assertRaisesRegex(ValueError, 'object bytes'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)

    def test_terminator_outside_object_cannot_hide_differing_bytes(self):
        for image, tail in zip(self.images, (b'left', b'right')):
            image.data[0x1000:0x1006] = b'ab\0' + tail[:3]
        self.ops.references_by_section = [{'.rdata': [0x2002]}, {'.rdata': [0x11003]}]
        with self.assertRaisesRegex(ValueError, 'object extent'):
            self.ops.data(0x2000, 0x11000, ('', ''), 'flow', 0)


if __name__ == '__main__':
    unittest.main()
