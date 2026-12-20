"""Synthetic PE/source fixtures for exact client console disambiguation."""
import collections
import copy
import csv
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import client_console_links as l
import console_bindings as c
from test_console_bindings import binding, site, ins


def row(n, name='fixture.run', declaration=100):
    r = binding(name, base=n * 1000)
    r.update(initializer=c.hx(n * 10), declaration=declaration, file='',
             modules={('FixtureModule', 300, 310)}, lists={(200, 210)})
    return r


def source(line, **extras):
    s = site()
    s.update(line=line, block=('Code/BF2/Fixture.cpp', 1), list_tag='fixture',
             args=['run', 'object->run', 'int', 'fixture'], receiver='Fixture',
             cids=set(), targets=set(), field_offsets=set(), dynamic='1')
    s.update(extras)
    return s


OWNED = {'fixture': {('FixtureModule', 'source', 1, 'accessor', 2)}}


class ClientConsoleLinks(unittest.TestCase):
    def test_dedicated_receiver_requires_exact_known_unique_source_cid(self):
        r = row(1)
        r['image'] = c.DED
        a, b = source(10, cids={0x9483}), source(20, cids={0x9480})
        with patch.object(l, 'receiver_evidence', return_value=({0x9483}, set(), set())):
            l.dedicated_receivers(None, {}, [r], [a, b])
        self.assertEqual((10, 'receiver-cid'), (r['line'], r['source_rule']))
        r = row(1)
        r['image'] = c.DED
        b['cids'] = set()
        with patch.object(l, 'receiver_evidence', return_value=({0x9483}, set(), set())):
            l.dedicated_receivers(None, {}, [r], [a, b])
        self.assertFalse(r['file'])

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_console_function_fixture_has_primary_source_claims(self):
        """96 physical functions with repeated public names keep their source ties."""
        root = Path(__file__).resolve().parents[2]
        if not (root / 'out/name-map/exports/BF2exe/console-instructions.tsv').exists():
            self.skipTest('primary instruction exports unavailable')
        claims, bindings, _ = c.source_claims(root)
        with (root / 'tools/tracks/fixtures/client-console-ties.csv').open() as f:
            expected = list(csv.DictReader(f))
        self.assertEqual(len(expected), 96)
        for r in expected:
            self.assertIn(r['file'], {file for _, file, _ in claims.get(int(r['address'], 16), [])}, r['address'])
        by_constructor = {r['constructor']: r for r in bindings if r['image'] == c.CLIENT}
        # Both listTemplates invocations now exist: Base list 0x009C8498 and
        # Vehicle list 0x009DEB30 (PE insert 0x0057DD04, register 0x00576C2F).
        with (root / 'tools/tracks/fixtures/client-console-exceptions.csv').open() as f:
            for expected in csv.DictReader(f):
                r = by_constructor[expected['constructor']]
                self.assertEqual(r['console_name'], expected['console_name'])
                self.assertEqual(bool(r['file']), expected['source'] == 'tied')
                self.assertEqual(r['source_rule'] if r['file'] else r['source_reason'], expected['reason'])

    def resolve(self, rows, sites, facts=None, owned=None, funcs=None):
        for r in rows:
            c.tie_source(r, c.source_index(sites))
        l.resolve(rows, sites, OWNED if owned is None else owned,
                  facts or {int(r['instance'], 16): (set(), set(), set()) for r in rows}, funcs or {})

    def test_list_and_metadata_are_joint_requirements(self):
        r = row(1)
        a, b = source(10), source(20)
        b['list_tag'] = 'other'
        self.resolve([r], [a, b])
        self.assertEqual((r['line'], r['source_rule']), (10, 'list'))
        r = row(1)
        self.resolve([r], [a, b], owned={})
        self.assertFalse(r['file'])
        self.assertIn('list/module', r['source_reason'])
        a['shape'] = ('0', '0', '0')
        r = row(1)
        self.resolve([r], [a, b])
        self.assertFalse(r['file'])  # Matching module with incompatible constructor.
        a['shape'] = ('0', '1', '1')
        a['dynamic'] = '0'
        r = row(1)
        self.resolve([r], [a, b])
        self.assertFalse(r['file'])
        a['dynamic'] = None
        r = row(1)
        self.resolve([r], [a, b])
        self.assertFalse(r['file'])  # Missing constructor metadata cannot disambiguate.

    def test_one_invocation_cannot_credit_two_image_registrations(self):
        a, b = row(1), row(2)
        self.resolve([a, b], [source(10)])
        self.assertFalse(a['file'] or b['file'])
        self.assertTrue(all('multiplicity disagreement' in r['source_reason'] for r in (a, b)))

    def test_cid_veto_precedes_positive_target_or_field(self):
        r = row(1)
        a, b = source(10, cids={10}, targets={99}), source(20, cids={20})
        facts = {int(r['instance'], 16): ({20}, set(), {99})}
        self.resolve([r], [a, b], facts)
        self.assertEqual((r['line'], r['source_rule']), (20, 'receiver-cid'))
        for rule, key, observed in (('target', 'targets', (set(), set(), {99})),
                                    ('field', 'field_offsets', (set(), {64}, set()))):
            a, b = source(10), source(20)
            a[key] = {99 if rule == 'target' else 64}
            r = row(1)
            self.resolve([r], [a, b], {int(r['instance'], 16): observed})
            self.assertEqual((r['line'], r['source_rule']), (10, rule))

    def test_order_is_within_two_monotone_anchors_and_independent_blocks(self):
        a, mid, z = row(1, 'fixture.first'), row(2), row(3, 'fixture.last')
        first, last = source(10), source(40)
        first['name'], last['name'] = 'first', 'last'
        x, y = source(20), source(50)
        self.resolve([a, mid, z], [first, x, last, y])
        self.assertEqual((mid['line'], mid['source_rule']), (20, 'declaration-order'))
        for change in ('reordered', 'other-block', 'one-anchor'):
            aa, mm, zz = row(1, 'fixture.first'), row(2), row(3, 'fixture.last')
            ff, xx, ll, yy = copy.deepcopy([first, x, last, y])
            if change == 'reordered':
                ff['line'], ll['line'] = 40, 10
            elif change == 'other-block':
                xx['block'] = ('different.cpp', 1)
            else:
                ll['name'] = 'absent'
            self.resolve([aa, mm, zz], [ff, xx, ll, yy])
            self.assertFalse(mm['file'], change)

    def test_identical_multiplicity_checks_entire_hooks_metadata_and_source(self):
        def fixture():
            rows = [row(1), row(2)]
            sites = [source(10), source(20)]
            for s in sites:
                s['anchor_declarations'] = {100}
            funcs = {int(a, 16): [ins('RET')] for r in rows
                     for a in [r['constructor'], *r['slots'].split(';')]}
            return rows, sites, funcs
        rows, sites, funcs = fixture()
        l.resolve_identical([(r, sites) for r in rows], funcs)
        self.assertEqual([r['line'] for r in rows], [10, 20])
        self.assertTrue(all(r['source_rule'] == 'identical-multiplicity' for r in rows))
        for change in ('extra-source', 'source-tokens', 'metadata', 'hook', 'no-anchor'):
            rows, sites, funcs = fixture()
            if change == 'extra-source': sites.append(source(30))
            if change == 'source-tokens': sites[1]['args'][1] = 'other->run'
            if change == 'metadata': rows[1]['dynamic'] = 0
            if change == 'hook': funcs[int(rows[1]['slots'].split(';')[28], 16)] = [ins('NOP'), ins('RET')]
            if change == 'no-anchor': sites[0]['anchor_declarations'] = set()
            l.resolve_identical([(r, sites) for r in rows], funcs)
            self.assertFalse(any(r['file'] for r in rows), change)
        rows, sites, funcs = fixture()
        l.resolve_identical([(r, sites) for r in rows], funcs, {(sites[0]['file'], sites[0]['line'])})
        self.assertFalse(any(r['file'] for r in rows))

    def test_primary_list_wrapper_does_not_accept_proximity_or_wrong_value(self):
        class PE:
            def section(self, a): return '.data' if 0x1000 <= a < 0x2000 else '.text'
        body = [ins('PUSH', 'EBP'), ins('MOV', 'EBP', 'ESP'),
                ins('LEA', 'EAX', '[EBP + 0x8]'), ins('PUSH', 'EAX'),
                ins('PUSH', 'dword ptr [0x1004]'), ins('MOV', 'ECX', '0x1000'),
                ins('CALL', '0x00410fff'), ins('POP', 'EBP'), ins('RET', '0x4')]
        self.assertEqual(l.list_helpers(PE(), {10: body}), {10: 0x1000})
        frameless = [ins('LEA', 'EAX', '[ESP + 0x4]'), *body[3:7], body[-1]]
        self.assertEqual(l.list_helpers(PE(), {10: frameless}), {10: 0x1000})
        for index, replacement in ((2, ins('LEA', 'EAX', '[EBP + 0xc]')),
                                   (4, ins('PUSH', 'dword ptr [0x1008]')),
                                   (6, ins('CALL', '0x00411000'))):
            bad = list(body)
            bad[index] = replacement
            self.assertFalse(l.list_helpers(PE(), {10: bad}))

    def test_module_identity_requires_complete_literals_installed_table_and_registration(self):
        class PE:
            sections = [('.rdata', 0x1000, 32, 0, 32)]
            def section(self, a):
                return '.data' if a == 0x3000 else '.rdata' if a in (0x1000, 0x2000, 0x2004) else '.text'
            def dword(self, a): return dict(zip(range(0x1000, 0x1020, 4), range(10, 18))).get(a)
            def cstr(self, a): return {0x2000: 'dice.hfe.Fixture', 0x2004: 'dice.hfe.Unknown'}.get(a)
        fs = {a: [ins('RET')] for a in range(10, 18)}
        fs[14] = [ins('PUSH', '0x2000'), ins('RET')]
        fs[16] = [ins('PUSH', '0x3000'), ins('CALL', '0x004c4030')]
        fs[20] = [ins('MOV', 'dword ptr [EAX]', '0x1000')]
        modules = {'FixtureModule': frozenset({'dice.hfe.Fixture'})}
        self.assertEqual(l.module_lists(PE(), fs, modules)[0x3000], {('FixtureModule', 16, 1)})
        for change in ('extra-name', 'no-install', 'wrong-slot', 'wrong-register', 'ambiguous-source'):
            bad = copy.deepcopy(fs)
            mods = dict(modules)
            if change == 'extra-name': bad[14].insert(0, ins('PUSH', '0x2004'))
            if change == 'no-install': bad.pop(20)
            if change == 'wrong-slot': bad[16], bad[17] = bad[17], bad[16]
            if change == 'wrong-register': bad[16][-1] = ins('CALL', '0x004c4031')
            if change == 'ambiguous-source': mods['AnotherModule'] = mods['FixtureModule']
            self.assertFalse(l.module_lists(PE(), bad, mods), change)

    def test_receiver_cid_load_and_fields_require_proved_receiver(self):
        class PE:
            def dword(self, a): return 123 if a == 0x1000 else None
        r = row(1)
        a = int(r['slots'].split(';')[23], 16)
        body = [ins('MOV', 'ESI', 'ECX'), ins('MOV', 'ECX', 'dword ptr [0x1000]'),
                ins('CALL', '0x0071d140'), ins('MOV', 'EDX', 'dword ptr [EAX + 0x40]'),
                ins('MOV', 'EAX', 'dword ptr [ESI + 0x20]'),
                ins('MOV', 'EAX', 'dword ptr [EAX + 0x50]')]
        self.assertEqual(l.receiver_evidence(PE(), {a: body}, r), ({123}, {64}, {0x71d140}))

    def test_disabled_component_query_cannot_match_an_indirect_call(self):
        r = row(1)
        a = int(r['slots'].split(';')[23], 16)
        body = [ins('MOV', 'EDX', '123'), ins('CALL', 'dword ptr [EAX + 0x40]'),
                ins('MOV', 'EDX', 'dword ptr [EAX + 0x50]')]
        self.assertEqual(l.receiver_evidence(None, {a: body}, r,
                                            active_template=0x6db3e0, active_component=None),
                         (set(), set(), set()))

    def test_list_argument_cannot_survive_an_intervening_call(self):
        r = row(1)
        ctor = int(r['constructor'], 16)
        prefix = [ins('MOV', 'ESI', 'ECX'), ins('PUSH', 'ESI')]
        body = [*prefix, ins('CALL', '0x63'), ins('CALL', '0x14')]
        with patch.object(l, 'list_helpers', return_value={20: 0x1000}), \
             patch.object(l, 'module_lists', return_value={0x1000: {('FixtureModule', 30, 31)}}):
            l.binary_ownership(None, {ctor: body}, [r], {})
            self.assertFalse(r['lists'])
            body.insert(-1, ins('PUSH', 'ESI'))
            l.binary_ownership(None, {ctor: body}, [r], {})
            self.assertEqual(r['lists'], {(0x1000, 1)})

    def test_target_requires_the_receiver_and_not_an_unrelated_leaf_name(self):
        a, b = source(10), source(20)
        a.update(macro='BF2_CONSOLE_METHOD_1', args=['run', 'Other::run', 'int', 'fixture'], receiver='')
        b.update(macro='BF2_CONSOLE_METHOD_1', args=['run', 'object->run', 'int', 'fixture'], receiver='Fixture')
        path = a['file']
        parsed = {path: ([dict(comps=['Fixture', 'run'], comment='// BF2.exe 0x00401000.', body='{}')], [])}
        l.target_evidence(Path('.'), {0x401000: []}, parsed, {path: '// BF2.exe'}, [a, b])
        self.assertFalse(a['targets'])
        self.assertEqual(b['targets'], {0x401000})

    def test_source_fixture_preserves_literal_module_tags_cids_and_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            p = root / 'Code/BF2/Fixture.cpp'
            p.parent.mkdir(parents=True)
            p.write_text('''const unsigned int CID_Fixture = 123;
// const unsigned int CID_CommentOnly = 456;
class Fixture { /* ELF +0x30 / PE +0x40 */ int value;
/* +0x50 */ int unqualified; };
struct Selectors {
static Fixture* active() { /* CID_CommentOnly */ return static_cast<Fixture*>(getActiveTemplate(CID_Fixture)); }
};
std::list<ConsoleObject*>& bindings() { return consoleBindingList("fixture"); }
bool FixtureModule::init() { registerConsoleObjects(bindings()); return true; }
BF2_CONSOLE_OBJECT("Fixture", 2, 0)
BF2_CONSOLE_FIELD(run, int, Selectors::active(), value, "fixture")
''')
            s = source(11)
            s.update(macro='BF2_CONSOLE_FIELD', args=['run', 'int', 'Selectors::active()', 'value', '"fixture"'])
            owned, _, _, _ = l.source_models(root, [s])
            self.assertEqual({r[0] for r in owned['fixture']}, {'FixtureModule'})
            self.assertEqual((s['receiver'], s['cids'], s['field_offsets']), ('Fixture', {123}, {64}))
            s['args'][3] = 'unqualified'
            l.source_models(root, [s])
            self.assertFalse(s['field_offsets'])


if __name__ == '__main__':
    unittest.main()
