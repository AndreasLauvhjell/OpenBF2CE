"""Synthetic provider controls; these records never admit a retail function."""
import unittest
import os
import copy
import csv
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

from memory_library_pair import (Candidate, MODULES, StrictOperands, StateOperands, LibraryState,
                                 provider_source, reusable_dry_run, same_provider_decisions, own_provider_reference,
                                 INPUT_IMAGES, verification_candidate)
import test_twin_operands as fixtures
import pe_flow
import server_twins


def candidate(records=(), *, enabled=False, certificate_result='equal'):
    """Scaffolding for a certificate and four inputs, never a production proof."""
    hashes = {name: hashlib.sha256(name.encode()).hexdigest() for name in INPUT_IMAGES}
    certificate = dict(result=certificate_result, input_image_sha256=hashes,
                       image_sha256=[hashes[n] for n in MODULES])
    return Candidate(records, enabled=enabled, certificate=certificate, image_sha256=hashes)


class MemoryProviders(unittest.TestCase):
    def test_failed_whole_certificate_never_falls_back_to_per_export_witnesses(self):
        record = dict(symbol='export', result='equal', certificate_result='not established',
                      client_address='0x1000', dedicated_address='0x1000')
        pair = [(module, 'export') for module in MODULES]
        self.assertFalse(candidate([record], enabled=True).allows(*pair))
        record['certificate_result'] = 'equal'
        self.assertFalse(candidate([record], enabled=True, certificate_result='not established').allows(*pair))
        self.assertFalse(Candidate([record], enabled=True).allows(*pair))

    def test_live_policy_binds_all_four_saved_and_loaded_image_hashes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            directory = root / 'docs/tracks/client'
            directory.mkdir(parents=True)
            payloads = [name.encode() for name in INPUT_IMAGES]
            for name, data in zip(INPUT_IMAGES, payloads):
                (root / name).write_bytes(data)
            hashes = {name: hashlib.sha256(data).hexdigest() for name, data in zip(INPUT_IMAGES, payloads)}
            inputs = dict(image_sha256=hashes, candidate_enabled=False)
            certificate = dict(result='equal', image_sha256=[hashes[n] for n in MODULES], input_image_sha256=hashes)
            records = [dict(symbol='export', result='equal', certificate_result='equal',
                            client_address='0x1000', dedicated_address='0x1000')]
            loaded = [SimpleNamespace(data=data) for data in payloads[2:]]
            def compare(game, *, proof_context):
                proof_context.update(certificate=certificate, image_sha256=hashes)
                return records, {}
            def live(saved_inputs=inputs, saved_certificate=certificate, images=loaded):
                (directory / 'memory-library-inputs.json').write_text(json.dumps(saved_inputs))
                (directory / 'memory-library-certificate.json').write_text(json.dumps(saved_certificate))
                return Candidate.live(root, root, images)
            pair = [(module, 'export') for module in MODULES]
            with patch('memory_library_pair.compare', side_effect=compare) as comparison:
                policy = live()
                self.assertTrue(policy.allows(*pair))
                comparison.assert_called_once()
                self.assertTrue(policy.matches_images(loaded))
                with patch.object(Candidate, 'live', return_value=policy) as live_comparison:
                    self.assertIsNone(verification_candidate(root, root, loaded))
                    live_comparison.assert_not_called()
                    (directory / 'memory-library-inputs.json').write_text(json.dumps(dict(inputs, candidate_enabled=True)))
                    self.assertIs(verification_candidate(root, root, loaded), policy)
                    live_comparison.assert_called_once_with(root, root, loaded)
                    live_comparison.reset_mock()
                    self.assertIs(verification_candidate(root, root, loaded, policy), policy)
                    live_comparison.assert_called_once_with(root, root, loaded, enabled=True)
                    wrong = [SimpleNamespace(data=b'changed'), loaded[1]]
                    self.assertIsNone(verification_candidate(root, root, wrong, policy))
                for name in INPUT_IMAGES:
                    altered = dict(inputs, image_sha256=dict(hashes, **{name: '0'*64}))
                    with self.subTest(saved=name):
                        self.assertFalse(live(saved_inputs=altered).allows(*pair))
                    path = root / name
                    original = path.read_bytes()
                    path.write_bytes(original+b'changed')
                    with self.subTest(actual=name):
                        self.assertFalse(live().allows(*pair))
                    path.write_bytes(original)
                for side in range(2):
                    images = list(loaded)
                    images[side] = SimpleNamespace(data=b'changed')
                    with self.subTest(loaded=side):
                        self.assertFalse(live(images=images).allows(*pair))
                        self.assertFalse(policy.matches_images(images))
                for result in ('not established', 'differs'):
                    self.assertFalse(live(saved_certificate=dict(certificate, result=result)).allows(*pair))
                for name in INPUT_IMAGES:
                    stale = dict(certificate, input_image_sha256=dict(hashes, **{name: '0'*64}))
                    self.assertFalse(live(saved_certificate=stale).allows(*pair))
                with patch('memory_library_pair.compare', side_effect=lambda game, proof_context: (
                        proof_context.update(certificate=certificate, image_sha256={}) or (records, {}))):
                    self.assertFalse(live().allows(*pair))
    def test_direct_release_census_includes_register_loaded_imports(self):
        pe = fixtures.Image(0x1000)
        pe.dword = lambda address: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
        pe.imports[0x2040] = 'Memory.dll!entry'
        raw = bytes.fromhex('a140200000')
        pe.data[0x100:0x105] = raw
        pe.relocations = [0x1101]
        items = [(0x1100, raw, 'mov eax, dword ptr [0x2040]')]
        self.assertTrue(own_provider_reference(pe, items, 'Memory.dll'))
        self.assertFalse(own_provider_reference(pe, items, 'Other.dll'))
        self.assertFalse(own_provider_reference(pe, [(0x1200, b'\xc3', 'ret')], 'Memory.dll'))

    def test_policy_reuse_requires_the_complete_import_truth_table(self):
        def record(symbol, result='equal'):
            return dict(symbol=symbol, result=result, certificate_result='equal',
                        client_address='0x1000', dedicated_address='0x1000')
        old = [record('pure'), record('malloc', 'not established')]
        domains = [[(MODULES[0], 'pure'), (MODULES[0], 'malloc'), ('Other.dll', 'pure')],
                   [(MODULES[1], 'pure'), (MODULES[1], 'malloc'), ('Other.dll', 'pure')]]
        self.assertTrue(same_provider_decisions(old, old+[record('not imported')], domains))
        self.assertFalse(same_provider_decisions(old, [record('pure'), record('malloc')], domains))
        self.assertFalse(same_provider_decisions(old, [record('pure', 'not established')], domains))
        source = 'MODULES=("a", "b")\nclass Candidate:\n def allows(self):\n  return False\n'
        self.assertEqual(provider_source(source), provider_source('# comment\n'+source))
        self.assertNotEqual(provider_source(source), provider_source(source.replace('False', 'True')))
        self.assertNotEqual(provider_source(source), provider_source(source.replace('"a"', '"c"')))

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_reuse_refuses_changed_inputs_source_result_images_or_permissions(self):
        root = Path(__file__).resolve().parents[2]
        names = ('tools/tracks/memory_library_pair.py',
                 'docs/tracks/client/memory-library-dry-run.json',
                 'docs/tracks/client/memory-library-pair.csv',
                 'docs/tracks/client/memory-library-dry-run.csv',
                 'docs/tracks/client/memory-library-inputs.json')
        blobs = {name: subprocess.run(['git', 'show', 'HEAD:'+name], cwd=root,
                                      capture_output=True, text=True, check=True).stdout for name in names}
        blobs[names[0]] = (root / names[0]).read_text()
        summary = json.loads(blobs[names[1]])
        # Scaffolding for a self-consistent saved proof. The working commit may
        # deliberately contain newer provider evidence than its saved dry run;
        # that stale combination must not be assumed reusable by this control.
        summary.update(policy_sha256=hashlib.sha256(blobs[names[0]].encode()).hexdigest(),
            export_evidence_sha256=hashlib.sha256(blobs[names[2]].encode()).hexdigest(),
            result_sha256=hashlib.sha256(blobs[names[3]].encode()).hexdigest())
        blobs[names[1]] = json.dumps(summary)
        import io
        current = list(csv.DictReader(io.StringIO(blobs[names[2]])))
        def reuse(records=current, data=blobs, comparison=summary['comparison_sha256'], routes=summary['disabled_routes_sha256']):
            def git(args, **kwargs):
                return SimpleNamespace(stdout=data[args[2].removeprefix('HEAD:')])
            with patch('memory_library_pair.subprocess.run', side_effect=git):
                return reusable_dry_run(root, records, comparison, routes)
        self.assertIsNotNone(reuse())
        self.assertIsNone(reuse(comparison='changed'))
        self.assertIsNone(reuse(routes='changed'))
        self.assertIsNone(reuse(data=dict(blobs, **{names[3]: blobs[names[3]]+'\n'})))
        changed = copy.deepcopy(current)
        record = next(r for r in changed if r['symbol'].startswith('?bf_malloc@'))
        record['result'] = 'not established' if record['result'] == 'equal' else 'equal'
        self.assertIsNone(reuse(records=changed))
        for mutate in ('missing image', 'different image', 'count', 'candidate body'):
            data = dict(blobs)
            if mutate.endswith('image'):
                inputs = json.loads(data[names[4]])
                if mutate == 'missing image':
                    del inputs['image_sha256']['BF2.exe']
                else:
                    inputs['image_sha256']['BF2.exe'] = '0'*64
                data[names[4]] = json.dumps(inputs)
            elif mutate == 'count':
                changed_summary = dict(summary, candidate_passing=summary['candidate_passing']+1)
                data[names[1]] = json.dumps(changed_summary)
            else:
                data[names[0]] = data[names[0]].replace('self.enabled = enabled', 'self.enabled = not enabled', 1)
                changed_summary = dict(summary, policy_sha256=hashlib.sha256(data[names[0]].encode()).hexdigest())
                data[names[1]] = json.dumps(changed_summary)
            with self.subTest(mutate=mutate):
                self.assertIsNone(reuse(data=data))

    def state_fixture(self, *, extra=False, crosswise=False, changed=False, initial=False):
        images = [fixtures.Image(0x1000) for _ in range(2)]
        instructions, flows = [], []
        for side, pe in enumerate(images):
            pe.dword = lambda address, pe=pe: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
            ins = server_twins.Instructions()
            entries = {0x1100, 0x1120}
            for entry in (0x1100, 0x1120, 0x1140):
                if entry == 0x1140 and not (extra and side):
                    continue
                target = 0x3004 if crosswise and side and entry == 0x1120 else 0x3000
                raw = b'\xa1'+target.to_bytes(4, 'little')
                for pc, code, text in ((entry, raw, f'mov eax, dword ptr [{target:#x}]'),
                        (entry+5, b'\x40' if changed and side and entry == 0x1120 else b'\x90',
                         'inc eax' if changed and side and entry == 0x1120 else 'nop'),
                        (entry+6, b'\xc3', 'ret')):
                    pe.data[pe.off(pc):pe.off(pc)+len(code)] = code
                    ins[pc], ins.texts[pc] = code, text
                pe.relocations.append(entry+1)
            if initial and side:
                pe.data[pe.off(0x3000)] = 1
            instructions.append(ins)
            flows.append(pe_flow.Flow('unused', pe, entries, ins))
        ops = StateOperands(images, [{}, {}], instructions, flows, [], None)
        ops.library_state = LibraryState(ops)
        ops.begin()
        return ops

    def test_closed_reference_positions_require_every_proved_user(self):
        ops = self.state_fixture()
        ops.target(0x1100, 0x1100, 'flow', 0)
        self.assertTrue(any(e[0] == 'library-state-reference-set' for e in ops.events))
        for control in ('extra', 'crosswise', 'changed', 'initial'):
            with self.subTest(control=control):
                ops = self.state_fixture(**{control: True})
                with self.assertRaises(ValueError):
                    ops.target(0x1100, 0x1100, 'flow', 0)

    def test_interior_references_and_operand_positions_cannot_disappear(self):
        ops = self.state_fixture()
        state = ops.library_state
        state.references[1][0x3002] = {((), -1, -1, 0x1140)}
        with self.assertRaisesRegex(ValueError, 'complete library object reference sets'):
            state.object_users(0x3000, 0x3000, 4)
        ops = self.state_fixture()
        old = next(iter(ops.library_state.references[1][0x3000]))
        ops.library_state.references[1][0x3000].remove(old)
        ops.library_state.references[1][0x3000].add((old[0], old[1]+1, old[2], old[3]))
        with self.assertRaisesRegex(ValueError, 'instruction-position correspondence'):
            ops.library_state.identity(0x3000, 0x3000)

    def test_adjacent_boundary_requires_its_complete_initialization_proof(self):
        def fixture(changed=False):
            images = [fixtures.Image(0x1000) for _ in range(2)]
            instructions, flows = [], []
            for side, pe in enumerate(images):
                pe.dword = lambda address, pe=pe: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
                ins = server_twins.Instructions()
                for entry, code, text, relocation in (
                        (0x1100, bytes.fromhex('8b048500300000'), 'mov eax, dword ptr [eax*4 + 0x3000]', 3),
                        (0x1120, bytes.fromhex('a108300000'), 'mov eax, dword ptr [0x3008]', 1)):
                    for pc, raw, spelling in ((entry, code, text), (entry+len(code), b'\xc3', 'ret')):
                        pe.data[pe.off(pc):pe.off(pc)+len(raw)] = raw
                        ins[pc], ins.texts[pc] = raw, spelling
                    pe.relocations.append(entry+relocation)
                if side and changed:
                    pe.data[pe.off(0x3008)] = 1
                instructions.append(ins)
                flows.append(pe_flow.Flow('unused', pe, {0x1100, 0x1120}, ins))
            ops = StateOperands(images, [{}, {}], instructions, flows, [], None)
            ops.library_state = LibraryState(ops)
            ops.begin()
            return ops
        ops = fixture()
        ops.target(0x1100, 0x1100, 'flow', 0)
        ops.commit()
        self.assertTrue(any(e[0] == 'global-map' and e[2:4] == (0x3008, 0x3008) for e in ops.events))
        with self.assertRaisesRegex(ValueError, 'different library state initial bytes'):
            fixture(changed=True).target(0x1100, 0x1100, 'flow', 0)

    def string_fixture(self, symbol='sprintf', extra_argument=False, data_reference=False, module='MSVCR71.dll'):
        images = [fixtures.Image(0x1000) for _ in range(2)]
        instructions, flows = [], []
        for pe in images:
            pe.dword = lambda address, pe=pe: int.from_bytes(pe.data[pe.off(address):pe.off(address)+4], 'little')
            pe.data[0x1000:0x1005] = b'text\0'
            pe.imports[0x2040] = module+'!'+symbol
            items = [(b'\x68\x00\x20\x00\x00', 'push 0x2000'), (b'\x50', 'push eax')]
            if extra_argument:
                items.append((b'\x51', 'push ecx'))
            items.extend(((b'\xff\x15\x40\x20\x00\x00', 'call dword ptr [0x2040]'),
                          (b'\x83\xc4\x08', 'add esp, 0x8'), (b'\xc3', 'ret')))
            ins, pc = server_twins.Instructions(), 0x1100
            for raw, text in items:
                pe.data[pe.off(pc):pe.off(pc)+len(raw)] = raw
                ins[pc], ins.texts[pc] = raw, text
                if raw[:1] == b'\x68':
                    pe.relocations.append(pc+1)
                elif raw[:2] == b'\xff\x15':
                    pe.relocations.append(pc+2)
                pc += len(raw)
            if data_reference:
                pe.data[0x2000:0x2004] = (0x2000).to_bytes(4, 'little')
                pe.relocations.append(0x3000)
            instructions.append(ins)
            flows.append(pe_flow.Flow('unused', pe, {0x1100}, ins))
        ops = StateOperands(images, [{}, {}], instructions, flows, [], None)
        ops.library_state = LibraryState(ops)
        ops.begin()
        return ops

    def test_only_proved_c_string_consumers_supply_nul_bounds(self):
        ops = self.string_fixture()
        self.assertEqual(ops.library_state.cstring(0, 0x2000), b'text\0')
        ops.object(0x2000, 0x2000, 'flow')
        for kwargs in (dict(symbol='unknown'), dict(symbol='SPRINTF'), dict(module='Other.dll'),
                       dict(extra_argument=True), dict(data_reference=True)):
            with self.subTest(kwargs=kwargs):
                refused = self.string_fixture(**kwargs)
                self.assertIsNone(refused.library_state.cstring(0, 0x2000))
                with self.assertRaisesRegex(ValueError, 'unknown library read-only accessed width'):
                    refused.object(0x2000, 0x2000, 'flow')
        ops.images[1].data[0x1003] = ord('s')
        with self.assertRaisesRegex(ValueError, 'different library C-string bytes'):
            ops.object(0x2000, 0x2000, 'flow')

    def test_returned_pointer_cannot_borrow_a_printable_prefix_bound(self):
        # A zero-terminated, aligned object is insufficient when its only
        # consumer exposes a pointer and supplies no accessed-width contract.
        ops = self.string_fixture(symbol='unknown')
        ops.library_state.string_uses = [{}, {}]
        with self.assertRaisesRegex(ValueError, 'unknown library read-only accessed width'):
            ops.object(0x2000, 0x2000, 'flow')

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_instruction_bound_copy_sentinel_and_diagnostic_mutations_refuse(self):
        from input_paths import input_path
        from memory_library_pair import compare
        context = {}
        records, _ = compare(input_path(None, 'BF2_RETAIL_GAME_DIR'), proof_context=context)
        by_name = {r['symbol'].split('@')[0].removeprefix('?'): r for r in records}
        self.assertEqual(by_name['get_callstack_debug_str']['result'], 'equal')
        self.assertEqual(by_name['getStatus']['per_export_result'], 'not established')
        self.assertIn('unknown library read-only accessed width', by_name['getStatus']['per_export_reason'])
        for name in ('bf_malloc', 'bf_free'):
            self.assertEqual(by_name[name]['per_export_result'], 'not established')
        self.assertTrue(all(r['certificate_result'] == 'equal' and r['result'] == 'equal' and
                            r['equality_basis'] == 'whole-image certificate' for r in records))
        original = context['operands']
        original.object(0x10005664, 0x1000553c, 'flow')
        # The complete object still depends on all count users. The local
        # width/bytes certificate is available even when one user is refused.
        saved_building = original.building
        original.building = ('object', 'flow', 0x10005280, 0x100052a0)
        original.graph.setdefault(original.building, dict(edges=set(), events=[], reason=''))
        original.object(0x10005280, 0x100052a0, 'flow')
        original.building = saved_building
        self.assertTrue(original.library_state.diagnostic_string(0))
        self.assertTrue(original.library_state.diagnostic_string(1))
        self.assertEqual(original.library_state.cstring(0, 0x1000511c), b'all allocations\0')
        self.assertEqual(original.library_state.cstring(1, 0x10005258), b'all allocations\0')
        self.assertEqual(original.library_state.cstring(0, 0x100051d3), b'\0')
        for format_slot, source in ((0x10001162, 0x10005258), (0x1000121b, 0x100051ad)):
            ops = copy.deepcopy(original)
            pe = ops.images[1]
            pe.data = bytearray(pe.data)
            address = pe.dword(format_slot)
            offset = pe.off(address)
            position = bytes(pe.data[offset:offset+64]).index(b'%s')+1
            pe.data[offset+position] = ord('p')
            ops.library_state = LibraryState(ops)
            self.assertIsNone(ops.library_state.cstring(1, source))
        for address, value, pair, message in (
                (0x10002269, 6, (0x10005664, 0x1000553c), 'consumer width changed'),
                (0x1000553c+30, 1, (0x10005664, 0x1000553c), 'object bytes'),
                (0x100052a0+68, 0, (0x10005280, 0x100052a0), 'sentinel extent changed'),
                (0x10001b6f, 2, (0x10005280, 0x100052a0), 'sentinel walker changed'),
                (0x100018b4, 0x23, (0x10005280, 0x100052a0), 'complete consumer guards changed'),
                (0x10001cf2, 0x2d, (0x10005280, 0x100052a0), 'complete consumer guards changed'),
                (0x10001866, 1, (0x10005280, 0x100052a0), 'pool count writer')):
            with self.subTest(address=hex(address)):
                ops = copy.deepcopy(original)
                pe = ops.images[1]
                pe.data = bytearray(pe.data)
                pe.data[pe.off(address)] = value
                with self.assertRaisesRegex(ValueError, message):
                    ops.object(*pair, 'flow')
        for address in (0x10001dc5, 0x10001ef2, 0x100053ac):
            ops = copy.deepcopy(original)
            pe = ops.images[1]
            pe.data = bytearray(pe.data)
            pe.data[pe.off(address)] ^= 1
            self.assertFalse(ops.library_state.diagnostic_string(1))
        ops = copy.deepcopy(original)
        ops.images[1].imports[0x100050c0] = 'Other.dll!MessageBoxA'
        self.assertFalse(ops.library_state.diagnostic_string(1))
        ops = copy.deepcopy(original)
        pe = ops.images[1]
        pe.data = bytearray(pe.data)
        pe.data[pe.off(0x10007000):pe.off(0x10007000)+4] = (0x1000553c).to_bytes(4, 'little')
        pe.relocations.append(0x10007000)
        pe.relocations.sort()
        with self.assertRaisesRegex(ValueError, 'additional reference'):
            ops.object(0x10005664, 0x1000553c, 'flow')
        ops = copy.deepcopy(original)
        ops.library_state.references[1][0x100070fd] = {((), -1, -1, 0x10001000)}
        with self.assertRaisesRegex(ValueError, 'interior access'):
            ops.object(0x10005280, 0x100052a0, 'flow')
        for address, size in ((0x1011af74, 8196), (0x1011ef90, 1032), (0x1011ef94, 1028)):
            self.assertEqual(original.extent(0, address, indexed=True), size)
        ops = copy.deepcopy(original)
        ops.library_state.maps[0x1011f398].add(0x1011f399)
        with self.assertRaises(ValueError):
            ops.extent(0, 0x1011ef90, indexed=True)
        ops = copy.deepcopy(original)
        pe = ops.images[1]
        pe.data = bytearray(pe.data)
        pe.data[pe.off(0x10002cf8)] = 0
        with self.assertRaisesRegex(ValueError, 'one-based library pointer-table alias changed'):
            ops.global_object(0x1011af74, 0x1011af74, 'flow')

    def test_policy_is_disabled_by_default_and_requires_complete_equal_export(self):
        records = [dict(symbol=name, result=result, certificate_result='equal', client_address='0x1000', dedicated_address=peer)
                   for name, result, peer in (('equal', 'equal', '0x1000'),
                       ('differs', 'differs', '0x1000'), ('unknown', 'not established', '0x1000'),
                       ('missing', 'equal', ''), ('#7', 'equal', '0x1000'))]
        def pair(name, modules=MODULES):
            return [(module.lower(), name) for module in modules]
        self.assertFalse(candidate(records).allows(*pair('equal')))
        policy = candidate(records, enabled=True)
        self.assertTrue(policy.allows(*pair('equal')))
        for name in ('differs', 'unknown', 'missing', 'absent', '#7', 'Equal'):
            with self.subTest(name=name):
                self.assertFalse(policy.allows(*pair(name)))
        for modules in (('Other.dll', MODULES[1]), (MODULES[0], 'Other.dll'),
                        tuple(reversed(MODULES)), ('Other.dll', 'Other_ded.dll')):
            self.assertFalse(policy.allows(*pair('equal', modules)))
        self.assertFalse(policy.allows(pair('equal')[0], None))
        for result in ('equal', 'differs'):
            duplicate = dict(records[0], result=result)
            self.assertFalse(candidate([records[0], duplicate], enabled=True).allows(*pair('equal')))

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_duplicate_or_unsorted_export_names_refuse(self):
        from input_paths import input_path
        from pe_ledger import Image
        from twin_imports import Directory
        from memory_library_pair import exports
        pe = Image(input_path(None, 'BF2_RETAIL_GAME_DIR') / MODULES[0])
        pe.data = bytearray(pe.data)
        rva, _ = Directory(pe).directory(0)
        names = pe.base + pe.dword(pe.base+rva+32)
        first = pe.dword(names)
        second = pe.dword(names+4)
        offset = pe.off(names+4)
        pe.data[offset:offset+4] = first.to_bytes(4, 'little')
        with self.assertRaisesRegex(ValueError, 'ambiguous duplicate export name'):
            exports(pe)
        offset = pe.off(names)
        pe.data[offset:offset+8] = second.to_bytes(4, 'little') + first.to_bytes(4, 'little')
        with self.assertRaisesRegex(ValueError, 'unsorted export name table'):
            exports(pe)

    def test_candidate_is_used_at_operand_boundary_only_when_enabled(self):
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        for pe, module in zip(fixture.images, MODULES):
            pe.imports[pe.base+0x1000] = module+'!?equal@@'
        slots = [pe.base+0x1000 for pe in fixture.images]
        record = dict(symbol='?equal@@', result='equal', certificate_result='equal', client_address='0x1000', dedicated_address='0x1000')
        for enabled in (False, True):
            ops.memory_library_candidate = candidate([record], enabled=enabled)
            if enabled:
                ops.data(*slots, ('', ''), 'flow', 0)
            else:
                with self.assertRaisesRegex(ValueError, 'different import module or name'):
                    ops.data(*slots, ('', ''), 'flow', 0)

    def test_changed_body_cannot_acquire_export_name_identity(self):
        from pe_flow import Body
        fixture = fixtures.OperandControls()
        fixture.setUp()
        ops = fixture.ops
        ops.__class__ = StrictOperands
        for side, image in enumerate(fixture.images):
            entry, value = image.base+0x100, side+1
            raw = b'\xb8'+value.to_bytes(4, 'little')+b'\xc3'
            image.data[0x100:0x106] = raw
            body = Body(entry, {entry: (raw[:5], 'mov eax, '+hex(value)),
                                entry+5: (b'\xc3', 'ret')}, [(entry, 6)], [], [])
            ops.flows[side].body.side_effect = None
            ops.flows[side].body.return_value = body
        with self.assertRaisesRegex(ValueError, 'masked bytes or masks differ'):
            ops.target(0x1100, 0x10100, 'flow', 0)


if __name__ == '__main__':
    unittest.main()
