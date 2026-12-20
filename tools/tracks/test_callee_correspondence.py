"""Synthetic counterpart controls; no source or image recovery claims."""
import unittest
import csv
import json
import tempfile
from pathlib import Path

from callee_correspondence import Correspondence, signature_types, comments
import test_twin_operands as fixtures


class Counterparts(unittest.TestCase):
    def test_comment_scanner_respects_strings_characters_and_raw_strings(self):
        source = ('const char* s = "/*"; // BF2.exe 0x005B37C0\n'
                  '// */ dedicated PE 0x0054AC20\n'
                  'auto q = R"tag(// 0x00123456 /*)tag";\n'
                  'auto c = \'/\'; auto d = "escaped \\\" // 0x00654321";\n'
                  '/* 0x00876543 */')
        found = list(comments(source))
        self.assertEqual(len(found), 3)
        self.assertIn('0x005B37C0', found[0])
        self.assertIn('0x0054AC20', found[1])
        self.assertIn('0x00876543', found[2])
    def test_dependency_report_revisits_invalidated_failure_certificates(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        calls = []
        def target(a, b, route, depth):
            calls.append(a)
            if a == 3 and calls.count(3) == 1:
                ops.cache.clear()
            reason = 'unproven' if a == 1 else ''
            ops.cache['callee', route, a, b] = reason, ()
            if reason:
                raise ValueError(reason)
        ops.target = target
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            scope = root / 'tools/tracks/fixtures/twin-callee-scope.csv'
            scope.parent.mkdir(parents=True)
            (root / 'docs/tracks/client').mkdir(parents=True)
            with scope.open('w') as stream:
                writer = csv.DictWriter(stream, ('address', 'server', 'route', 'callee', 'callee_server'))
                writer.writeheader()
                writer.writerows(dict(address=hex(a), server=hex(a+1), route='flow',
                                      callee=hex(a), callee_server=hex(a+1)) for a in (1, 3))
            ops.recheck_dependencies(root, [dict(address=hex(a), basis='', route='', reason='open')
                                           for a in (1, 3)])
            with (root / 'docs/tracks/client/twin-callee-cascade.csv').open() as stream:
                rows = list(csv.DictReader(stream))
            self.assertEqual([r['callee_reason'] for r in rows], ['unproven', ''])
            self.assertEqual(calls, [1, 3, 1])

    def test_signatures_normalize_cv_spelling_without_merging_qualified_types(self):
        import client_bodies
        bl = client_bodies.console.be.srv.bl
        left = signature_types(bl, 'const char* name, const A::Thing& value, A* const ptr', True)
        right = signature_types(bl, 'char const*, A::Thing const&, A*', False)
        self.assertEqual(left, right)
        self.assertNotEqual(left, signature_types(bl, 'char const*, B::Thing const&, A*', False))
        self.assertNotEqual(signature_types(bl, 'char* const&', False), signature_types(bl, 'char const*&', False))
        self.assertEqual(signature_types(bl, 'std::pair<char const*, A::Thing const>', False),
                         signature_types(bl, 'std::pair<const char*, const A::Thing>', False))
        self.assertNotEqual(signature_types(bl, 'const X(*)(int)', False),
                            signature_types(bl, 'X(*)(int)', False))
        self.assertEqual(signature_types(bl, 'const A::Thing', True),
                         signature_types(bl, 'A::Thing', False))
        self.assertNotEqual(signature_types(bl, 'const Thing', True),
                            signature_types(bl, 'const Other', True))
        self.assertNotEqual(signature_types(bl, 'struct Thing', True),
                            signature_types(bl, 'struct Other', True))
    def test_source_join_disambiguates_overloads_and_keeps_namespace_types(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            file = 'Code/BF2/F.cpp'
            path = root / file
            path.parent.mkdir(parents=True)
            path.write_text('namespace dice { void f(int x) {} void f(float x) {} }')
            elf_path = root / 'docs/tracks/bf2/ledger.csv'
            elf_path.parent.mkdir(parents=True)
            known_path = root / 'out/name-map/class-evidence.json'
            known_path.parent.mkdir(parents=True)
            known_path.write_text(json.dumps(dict(known=[dict(image='Bf2_w32ded.exe', address=2, elf=3, evidence='citation')])))
            def ledger(symbol):
                with elf_path.open('w') as stream:
                    writer = csv.DictWriter(stream, ('address', 'status', 'file', 'symbol'))
                    writer.writeheader()
                    writer.writerow(dict(address='0x3', status='done', file=file, symbol=symbol))
            bodies = [dict(address='0x1', body='done', evidence='pe-citation', file=file, symbol='dice::f(int)')]
            ledger('dice::f(float)')
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertIsNone(c.alternative(1, 2))
            ledger('dice::f(int)')
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertEqual(c.alternative(1, 2)[0], 'b')
            for evidence in ('server-symbol', 'ded-citation'):
                bodies[0]['evidence'] = evidence
                c = Correspondence([])
                c.load_sources(root, bodies)
                self.assertNotIn(1, c.sources[0])
            bodies[0]['evidence'] = 'pe-citation'
            path.write_text('// BF2.exe 0x000001; dedicated PE 0x000002 (wrong peer)\n'
                            'namespace dice { void f(int x) {} void f(float x) {} }')
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertIsNone(c.alternative(1, 2))
            for comment in ('/* client 0x000001 */ // dedicated 0x000002\n',
                            '// client FUN_00000001, dedicated FUN_00000002\n'):
                path.write_text(comment + 'namespace dice { void f(int x) {} }')
                c = Correspondence([])
                c.load_sources(root, bodies)
                self.assertIsNone(c.alternative(1, 2))
            header = 'Code/BF2/F.h'
            (root / header).write_text('// dedicated 0x000002\n')
            path.write_text('// client 0x000001\nnamespace dice { void f(int x) {} }')
            known_path.write_text(json.dumps(dict(known=[dict(image='Bf2_w32ded.exe',
                address=2, elf=3, evidence='citation', via=header + ':1')])))
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertIsNone(c.alternative(1, 2))
            known_path.write_text(json.dumps(dict(known=[
                dict(image='Bf2_w32ded.exe', address=2, elf=3, evidence='citation', via=file + ':1'),
                dict(image='BF2.exe', address=1, evidence='citation', via=header + ':1')])))
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertIsNone(c.alternative(1, 2))
            path.write_text('namespace dice { void f(int x) {} }')
            bodies[0]['evidence'] = 'name-map'
            names_path = root / 'docs/tracks/client/names.csv'
            names_path.parent.mkdir(parents=True)
            for kind in ('ledger', 'pair', 'string', 'console', 'citation', 'slots'):
                names_path.write_text('image,address,evidence\nBF2.exe,0x1,' + kind + '\n')
                c = Correspondence([])
                c.load_sources(root, bodies)
                self.assertEqual(c.alternative(1, 2) is not None,
                                 kind in ('string', 'console', 'citation', 'slots'))
            path.write_text('// client 0x000001\nnamespace dice { void f(int x) {} }')
            known_path.write_text(json.dumps(dict(known=[dict(image='Bf2_w32ded.exe',
                address=2, elf=3, evidence='citation', via=file + ':1')])))
            names_path.write_text('image,address,evidence,via\nBF2.exe,0x1,string,' + header + ':1\n')
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertIsNone(c.alternative(1, 2))
            bodies[0]['evidence'] = 'pe-citation'
            for first, second in (('ledger', 'string'), ('string', 'ledger')):
                names_path.write_text(f'image,address,evidence\nBF2.exe,0x1,{first}\nBF2.exe,0x1,{second}\n')
                with self.assertRaisesRegex(ValueError, 'duplicate client'):
                    Correspondence([]).load_sources(root, bodies)
            names_path.write_text('image,address,evidence\n')
            path.write_text('namespace dice { void f(int x) {} }')
            for location in ('Code/BF2/F.h', 'Code/BF2/Unrelated.cpp'):
                citation = root / location
                citation.write_text('// BF2.exe 0x000001; dedicated PE 0x000002\nvoid f(int);')
                known_path.write_text(json.dumps(dict(known=[dict(image='Bf2_w32ded.exe',
                    address=2, elf=3, evidence='citation', via=file+':1')])))
                self.assertIsNone(self.loaded(root, bodies).alternative(1, 2))
                known_path.write_text(json.dumps(dict(known=[dict(image='Bf2_w32ded.exe',
                    address=2, elf=3, evidence='citation')])))
                self.assertIsNone(self.loaded(root, bodies).alternative(1, 2))
                citation.write_text('')
            outside = root / 'Evidence.h'
            outside.write_text('// BF2.exe 0x000001; dedicated PE 0x000002\n')
            names_path.write_text('image,address,evidence,via\nBF2.exe,0x777,string,Evidence.h:1\n')
            self.assertIsNone(self.loaded(root, bodies).alternative(1, 2))
            outside.write_text('')
            names_path.write_text('image,address,evidence\n')
            path.write_text('const char* s = "/*"; // BF2.exe 0x000001\n'
                            '// */ dedicated PE 0x000002\nnamespace dice { void f(int x) {} }')
            self.assertIsNone(self.loaded(root, bodies).alternative(1, 2))
            path.write_text('namespace dice { void f(int x) {} void f(float x) {} }')
            bodies[0]['symbol'] = 'f'
            c = Correspondence([])
            c.load_sources(root, bodies)
            self.assertNotIn(1, c.sources[0])

    def loaded(self, root, bodies):
        result = Correspondence([])
        result.load_sources(root, bodies)
        return result

    def test_source_tie_requires_exact_file_qualified_name_and_signature(self):
        c = Correspondence([])
        c.sources[0][1] = ('Code/BF2/A.cpp', 'dice::A::run', ('int',), True)
        for key in [('Code/BF2/B.cpp', 'dice::A::run', ('int',), True),
                    ('Code/BF2/A.cpp', 'dice::B::run', ('int',), True),
                    ('Code/BF2/A.cpp', 'dice::A::run', ('float',), True),
                    ('Code/BF2/A.cpp', 'dice::A::run', ('int',), False)]:
            c.sources[1][2] = key
            self.assertIsNone(c.alternative(1, 2))
        c.sources[1][2] = c.sources[0][1]
        self.assertEqual(c.alternative(1, 2)[0], 'b')

    def test_unique_pair_needs_two_independent_callers(self):
        c = Correspondence([dict(address='0x1', server='0x2', kind='diff')])
        c.corroborate((1, 2), [(1, 2)], ())
        self.assertIsNone(c.alternative(1, 2))
        c.corroborate((10, 20), [(1, 2), (1, 2)], ())
        self.assertIsNone(c.alternative(1, 2))
        self.assertIsNone(c.alternative(1, 2, excluded={(10, 20)}))
        c.corroborate((11, 21), [(1, 2)], ())
        self.assertEqual(c.alternative(1, 2)[0], 'd')
        self.assertIsNone(c.alternative(1, 2, excluded={(10, 20)}))
        c.corroborate((12, 22), [(3, 2)], ())
        self.assertIsNone(c.alternative(1, 2))

    def test_ledger_alone_never_supplies_target_uniqueness(self):
        c = Correspondence([])
        c.corroborate((10, 20), [(1, 2)], ())
        c.corroborate((11, 21), [(1, 2)], ())
        self.assertEqual(c.alternative(1, 2)[0], 'd')

    def inline_callers(self, different_targets):
        from pe_flow import Body
        from unittest.mock import Mock
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        callers = ((0x1200, 0x10200), (0x1300, 0x10300))
        pairs = ((0x1100, 0x10100), *callers) if different_targets else callers
        ledger = [dict(address=hex(a), server=hex(b), kind='same') for a, b in pairs]
        ops.correspondence = c = Correspondence(ledger)
        for a, b in callers:
            c.sources[0][a] = c.sources[1][b] = ('F.cpp', 'f' + hex(a), (), False)
        for side, image in enumerate(fixture.images):
            bodies = {}
            target = image.base + 0x100
            value = side + 1 if different_targets else 1
            raw = b'\xb8' + value.to_bytes(4, 'little') + b'\xc3'
            for offset in (0x100, 0x200, 0x300):
                entry = image.base + offset
                code = raw if offset == 0x100 else b'\xe8' + (target-entry-5).to_bytes(4, 'little', signed=True) + b'\xc3'
                image.data[offset:offset+6] = code
                text = 'mov eax, ' + hex(value) if offset == 0x100 else 'call ' + hex(target)
                bodies[entry] = Body(entry, {entry: (code[:5], text), entry+5: (b'\xc3', 'ret')},
                                     [(entry, 6)], [], [])
            ops.flows[side] = Mock(body=Mock(side_effect=lambda entry, budget, bodies=bodies: bodies[entry]),
                                   return_cleanup=Mock(return_value=None))
        for a, b in callers:
            ops.begin()
            ops.target(a, b, 'flow', 0)
        return ops, c, callers

    def test_completed_caller_operands_seed_positions_without_a_target_ledger_pair(self):
        ops, c, callers = self.inline_callers(False)
        for a, b in callers:
            proof = ops.cache['callee', 'flow', a, b]
            self.assertFalse(proof[0])
            self.assertIn(('callee-body', 'flow', a, b, 0), proof[1])
        c.seed(ops)
        self.assertEqual(c.callers[0x1100, 0x10100], set(callers))
        self.assertFalse(c.forward[0x1100])
        self.assertEqual(c.alternative(0x1100, 0x10100)[0], 'd')

    def test_inlined_platform_choice_cannot_seed_from_two_caller_shapes(self):
        ops, c, callers = self.inline_callers(True)
        for a, b in callers:
            # Both source identities survive, but the different inline target
            # operands prevent either caller from completing its body proof.
            proof = ops.cache['callee', 'flow', a, b]
            self.assertFalse(proof[0])
            self.assertIn(('counterpart-b', 'flow', a, b, 0), proof[1])
            self.assertNotIn(('callee-body', 'flow', a, b, 0), proof[1])
        c.seed(ops)
        self.assertFalse(c.callers[0x1100, 0x10100])
        self.assertIsNone(c.alternative(0x1100, 0x10100))

    def test_root_is_excluded_from_its_own_witnesses(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        c = ops.correspondence
        c.corroborate((0x1100, 0x10100), [(0x1200, 0x10200)], ())
        c.corroborate((0x1300, 0x10300), [(0x1200, 0x10200)], ())
        def callee(route, a, b):
            if a == 0x1100:
                ops.target(0x1200, 0x10200, route, 0)
            else:
                raise ValueError('different body')
        ops.callee = callee
        with self.assertRaisesRegex(ValueError, 'unproven callee counterpart'):
            ops.target(0x1100, 0x10100, 'flow', 0)

    def test_import_call_prefix_is_not_a_complete_thunk(self):
        import pe_flow
        from pe_flow import Body
        for prefix in (b'', bytes.fromhex('558bec5d')):
            for raw, expected in ((prefix + bytes.fromhex('ff2500300000'), 0x3000),
                                  (prefix + bytes.fromhex('ff1500300000c3'), None),
                                  (prefix + bytes.fromhex('ff250030000090'), None)):
                body = Body(0x1100, {0x1100: (raw, '')}, [(0x1100, len(raw))], [], [])
                self.assertEqual(pe_flow.import_thunk(body), expected)

    def test_same_import_prefix_does_not_hide_a_changed_continuation(self):
        from pe_flow import Body
        from unittest.mock import Mock
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        for side, image in enumerate(fixture.images):
            entry, slot = image.base+0x100, image.base+0x1000
            image.imports[slot] = 'example.dll!X'
            call = b'\xff\x15'+slot.to_bytes(4, 'little')
            value = b'\xb8'+(side+1).to_bytes(4, 'little')
            image.data[0x100:0x10c] = call + value + b'\xc3'
            body = Body(entry, {entry: (call, 'call dword ptr ['+hex(slot)+']'),
                entry+6: (value, 'mov eax, '+hex(side+1)), entry+11: (b'\xc3', 'ret')},
                [(entry, 12)], [], [])
            ops.flows[side] = Mock(body=Mock(return_value=body), return_cleanup=Mock(return_value=0))
        with self.assertRaisesRegex(ValueError, 'unproven callee counterpart'):
            ops.target(0x1100, 0x10100, 'flow', 0)

    def test_table_identity_requires_a_completed_caller_proof(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        for side, image in enumerate(fixture.images):
            table, target = image.base + 0x1000, image.base + 0x100
            image.data[0x1000:0x1004] = target.to_bytes(4, 'little')
            image.relocations.append(table)
            image.vtable_heads.add(table)
        ops.vtable_extent = lambda side, table: 4
        record = dict(address='0x1200', server='0x10200', route='',
                      dependencies=[('vtable-object', 'flow', 0x2000, 0x11000, 0)])
        ops.correspondence.establish_tables(ops, [record])
        self.assertIsNone(ops.correspondence.alternative(0x1100, 0x10100))
        record['route'] = 'server-twin'
        ops.correspondence.establish_tables(ops, [record])
        self.assertEqual(ops.correspondence.alternative(0x1100, 0x10100)[0], 'c')

    def test_body_equality_precedes_source_and_body_failure_does_not_veto_source(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        c = ops.correspondence
        c.sources[0][0x1100] = c.sources[1][0x10100] = ('A.cpp', 'A::f', (), False)
        ops.target(0x1100, 0x10100, 'flow', 0)
        self.assertTrue(any(e[0] == 'callee-body' for e in ops.events))
        self.assertFalse(any(e[0] == 'counterpart-b' for e in ops.events))
        ops.cache.clear()
        ops.callee = lambda *args: (_ for _ in ()).throw(ValueError('different body'))
        ops.begin()
        ops.target(0x1100, 0x10100, 'flow', 0)
        self.assertEqual([e[0] for e in ops.events], ['counterpart-b'])
        c.sources[1][0x10200] = ('A.cpp', 'A::different', (), False)
        with self.assertRaisesRegex(ValueError, 'unproven callee counterpart'):
            ops.target(0x1100, 0x10200, 'flow', 0)

    def test_fallback_breaks_failed_body_cycle_without_proving_the_body(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        def body(route, a, b):
            if a == 0x1100:
                ops.target(0x1200, 0x10200, route, 0)
            else:
                ops.target(0x1100, 0x10100, route, 0)
                raise ValueError('different body')
        ops.callee = body
        ops.correspondence.sources[0][0x1200] = ops.correspondence.sources[1][0x10200] = ('A.cpp', 'A::g', (), False)
        ops.target(0x1100, 0x10100, 'flow', 0)
        self.assertTrue(any(e[0] == 'counterpart-b' for e in ops.events))
        self.assertFalse(ops.graph['callee', 'flow', 0x1200, 0x10200]['edges'])

    def test_difference_inside_callee_is_missing_counterpart_proof_for_pointer_owner(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        def object_body(a, b, route):
            if a == 0x2000:
                ops.target(0x1200, 0x10200, route, 0)
            else:
                raise ValueError('different read-only object bytes')
        ops.object = object_body
        ops.callee = lambda route, a, b: ops.prove(('object', route, 0x2010, 0x11010), 0)
        with self.assertRaisesRegex(ValueError, '^unproven callee counterpart'):
            ops.prove(('object', 'flow', 0x2000, 0x11000), 0)


if __name__ == '__main__':
    unittest.main()
