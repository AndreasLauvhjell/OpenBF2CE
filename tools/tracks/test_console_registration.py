"""Adversarial registration proofs; no game startup or hold-out judgments."""
import copy
import unittest
import os
from pathlib import Path

import console_bindings as c
import console_registration as r


class RegistrationControls(unittest.TestCase):
    def setUp(self):
        self.site = dict(prefix='fixture', declared_prefix='Fixture', name='value', dynamic='0',
            shape=('1', '0', '1'), access='2', category='0', macro='BF2_CONSOLE_PROPERTY_STATIC',
            args=['value', 'bool', 'Owner::value', '[](bool v) { Owner::value = v; }', 'fixture'],
            list_tag='fixture', definitions={'BF2_CONSOLE_PROPERTY_STATIC':
                '#define BF2_CONSOLE_PROPERTY_STATIC(fn, T, get, set, tag) m_functionName = #fn; '
                'm_type=1; m_minNoArgs=0; m_maxNoArgs=1; m_isDynamic=false; m_returnType=#T; m_argTypes[0]=#T;'},
            file='Code/BF2/Fixture.cpp', line=1)
        self.row = dict(console_name='Fixture.value', type=1, min_args=0, max_args=1, dynamic=0,
            access=2, category=0, return_type='bool', argument_types=('bool',),
            initializer='0x10', constructor='0x20', instance='0x30', vtable='0x40',
            modules={('FixtureModule', 100, 104)}, lists={(200, 204)})
        self.ownership = {'fixture': {('FixtureModule',)}}

    def test_exact_static_prefix_and_dynamic_first_character(self):
        self.assertEqual(r.registered_name(self.site), 'Fixture.value')
        dynamic = dict(self.site, dynamic='1')
        self.assertEqual(r.registered_name(dynamic), 'fixture.value')
        r.metadata(self.row, self.site, self.ownership)

    def test_same_named_binding_in_another_module_refuses(self):
        with self.assertRaisesRegex(ValueError, 'list/module'):
            r.metadata(self.row, self.site, {'fixture': {('AnotherModule',)}})

    def test_wrong_argument_type_refuses(self):
        with self.assertRaisesRegex(ValueError, 'argument types'):
            r.metadata(dict(self.row, argument_types=('int',)), self.site, self.ownership)

    def test_wrong_static_dynamic_kind_refuses(self):
        with self.assertRaisesRegex(ValueError, 'dynamic'):
            r.metadata(dict(self.row, dynamic=1), self.site, self.ownership)
        with self.assertRaisesRegex(ValueError, 'type'):
            r.metadata(dict(self.row, type=0), self.site, self.ownership)

    def test_wrong_return_type_and_access_refuse(self):
        for key, value in [('return_type', 'int'), ('access', 1), ('category', 3)]:
            with self.assertRaises(ValueError):
                r.metadata(dict(self.row, **{key: value}), self.site, self.ownership)

    def test_handler_different_target_or_field_refuses(self):
        # A direct call replacing the named static-field operation is an
        # observable extra effect, never a permitted template substitution.
        insns = [c.Insn(100, 'CALL', ('0x200',)), c.Insn(105, 'RET', ())]
        with self.assertRaisesRegex(ValueError, 'executor instructions'):
            r.scalar_property(insns, 0x300, 'bool')
        with self.assertRaisesRegex(ValueError, 'source setter'):
            r.field_identity(dict(self.site, args=['value', 'bool', 'Owner::value',
                '[](bool v) { Owner::other = v; }', 'fixture']))

    def test_folded_body_requires_every_owner(self):
        good, bad = dict(self.row), dict(self.row, argument_types=('int',))
        with self.assertRaisesRegex(ValueError, 'argument types'):
            r.folded([(good, 'hook'), (bad, 'hook')],
                     lambda row, _: r.metadata(row, self.site, self.ownership))

    def test_changed_source_generator_and_local_argument_override_refuse(self):
        root = Path(__file__).resolve().parents[2]
        raw = (root / 'Code/BF2/Core/ConsoleObjectMacro.h').read_text()
        definitions = c.macro_definitions(raw)
        site = dict(self.site, definitions=definitions)
        # A changed production header stays refused until separately inspected.
        import hashlib
        from unittest.mock import patch
        current = hashlib.sha256(raw.encode()).hexdigest()
        self.assertEqual(r.generator_matches(raw, site), current == r.GENERATOR_SHA256)
        # Exercise the local-override and changed-input controls independently
        # of whether the current production header has that inspection.
        with patch.object(r, 'GENERATOR_SHA256', current):
            self.assertTrue(r.generator_matches(raw, site))
            changed = dict(site, definitions=dict(definitions, BF2_CC_ARG='#define BF2_CC_ARG(T, index) wrongField'))
            self.assertFalse(r.generator_matches(raw, changed))
            self.assertFalse(r.generator_matches(raw + '\n// changed generator\n', site))

    def test_holdout_preserves_existing_judgments_and_only_appends_new_rows(self):
        prior = [dict(address='old', judgment='pending', proof='original')]
        current = [dict(address='old', accepted='1', proof='current'), dict(address='new', accepted='1')]
        result = r.holdout_rows(prior, current)
        self.assertEqual(result[0], prior[0])
        self.assertEqual(result[1]['judgment'], 'pending')
        self.assertEqual(r.holdout_rows(result, current), result)
        revoked = r.holdout_rows(prior, [dict(address='old', accepted='0', cause='identity unproved')])
        self.assertEqual(revoked[0]['judgment'], 'pending')
        self.assertEqual(revoked[0]['accepted'], '0')
        self.assertEqual(revoked[0]['cause'], 'identity unproved')
        self.assertEqual(revoked[0]['proof'], '')

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_complete_scalar_image_templates_and_changed_operations(self):
        root = Path(__file__).resolve().parents[2]
        export = root / 'out/name-map/exports/BF2exe/console-instructions.tsv'
        funcs = c.instructions(export)
        pe = c.PE(Path(os.environ['BF2_RETAIL_GAME_DIR']) / c.CLIENT)
        r.conversion_index(funcs, pe)
        changed = copy.copy(funcs)
        changed[0x40fe9c] = funcs[0x40fe9c][:-1]
        with self.assertRaisesRegex(ValueError, 'conversion-index instructions'):
            r.conversion_index(changed, pe)
        for executor, converter, formatter, field, typ in (
                (0x50ac6d, 0x50ac20, 0x7611c7, 0x9f4a04, 'bool'),
                (0x50ae55, 0x50ae08, 0x439a64, 0x9f4a08, 'int')):
            slots = ['0x0'] * len(c.SLOTS)
            slots[23:26] = list(map(c.hx, (executor, formatter, converter)))
            row = dict(slots=';'.join(slots))
            r.scalar_property(funcs[executor], field, typ)
            r.scalar_converter(row, typ, funcs, pe)
            r.scalar_formatter(row, typ, funcs)
            with self.assertRaisesRegex(ValueError, 'executor instructions'):
                r.scalar_property(funcs[executor], field + 4, typ)
            other = 'int' if typ == 'bool' else 'bool'
            with self.assertRaisesRegex(ValueError, 'conversion instructions'):
                r.scalar_converter(row, other, funcs, pe)
            with self.assertRaisesRegex(ValueError, 'formatting instructions'):
                r.scalar_formatter(row, other, funcs)

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_method_constructor_families_with_adversarial_owner_and_body_changes(self):
        import csv
        import client_console_links as links
        from callee_correspondence import Correspondence
        root = Path(__file__).resolve().parents[2]
        pe = c.PE(Path(os.environ['BF2_RETAIL_GAME_DIR']) / c.CLIENT)
        bindings, funcs, _ = c.decode(c.CLIENT, Path(os.environ['BF2_RETAIL_GAME_DIR']) / c.CLIENT,
                                       root / 'out/name-map/exports/BF2exe')
        sites = c.source_sites(root)
        ownership, modules, _, raw = links.source_models(root, sites)
        links.binary_ownership(pe, funcs, bindings, modules)
        r.complete_ownership(bindings, funcs, sites, ownership, raw)
        generator = (root/'Code/BF2/Core/ConsoleObjectMacro.h').read_text()
        for site in sites:
            site['generator_proven'] = r.generator_matches(generator, site) if site.get('definitions') else False
        co = Correspondence([])
        with (root/'docs/tracks/client/bodies.csv').open() as stream:
            co.load_sources(root, list(csv.DictReader(stream)))
        checked, families = set(), set()
        # Exercise every independently provable constructor in the fixed scope,
        # not just one favourable exemplar selected from a generated hold-out.
        with (root/'tools/tracks/fixtures/console-registration-scope.csv').open() as stream:
            scope = {x['address'] for x in csv.DictReader(stream) if x['kind']=='constructor'}
        for row in bindings:
            if row['image'] != c.CLIENT or row['constructor'] not in scope:
                continue
            for site in sites:
                if not site.get('definitions') or site.get('dynamic') is None or site['macro'] not in r.CONSTRUCTOR_MACROS:
                    continue
                if r.registered_name(site) != row['console_name']:
                    continue
                try:
                    r.prove_owner(row, site, 'ConsoleClass', funcs, ownership, pe, co)
                except ValueError:
                    continue
                checked.add(row['constructor'])
                families.add(site['macro'])
                def refuse(changed_row=row, changed_site=site, changed_funcs=funcs, changed_ownership=ownership):
                    with self.assertRaises(ValueError):
                        r.prove_owner(changed_row, changed_site, 'ConsoleClass', changed_funcs, changed_ownership, pe, co)
                with self.subTest(address=row['constructor'], macro=site['macro']):
                    refuse(changed_row=dict(row, argument_types=('wrong-type',)))
                    refuse(changed_row=dict(row, type=1))
                    refuse(changed_row=dict(row, modules={('WrongModule',0,0)}))
                    args = list(site['args']); args[1] = 'wrongOperation'
                    refuse(changed_site=dict(site,args=args))
                    body = list(funcs[int(row['constructor'],16)])
                    index = next(n for n,i in enumerate(body) if i.mnemonic=='MOV' and i.ops[0]=='dword ptr [ESI + 0x8]')
                    original = body[index]
                    body[index] = c.Insn(original.address,original.mnemonic,('dword ptr [ESI + 0x18]',original.ops[1]))
                    changed = dict(funcs)
                    changed[int(row['constructor'],16)] = body
                    refuse(changed_funcs=changed)
                    body = list(funcs[int(row['constructor'],16)])
                    index = next(n for n,i in enumerate(body) if any(i.address==pc for _,pc in row['lists']))
                    original = body[index]
                    body[index] = c.Insn(original.address,original.mnemonic,('0x0040fe9c',))
                    changed = dict(funcs)
                    changed[int(row['constructor'],16)] = body
                    refuse(changed_funcs=changed)
                    with self.assertRaises(ValueError):
                        r.folded([(row,'ConsoleClass'),(dict(row,type=1),'ConsoleClass')],
                            lambda owner,method:r.prove_owner(owner,site,method,funcs,ownership,pe,co))
        self.assertGreater(len(checked), 0, 'no method constructor controls were exercised')
        print('method constructor controls:', len(checked), 'bodies;', len(families), 'macro families')
        # The optional integer converter uses the same complete scalar input
        # template, including persistent storage/initial-value/owner checks.
        integer = next(row for row in bindings if row['constructor']=='0x0071A3C7')
        site = next(s for s in sites if s.get('definitions') and s.get('dynamic') is not None
                    and r.registered_name(s)==integer['console_name'])
        r.prove_owner(integer,site,'setArgFromString',funcs,ownership,pe,co)
        for mutation in (dict(integer,argument_types=('bool',)), dict(integer,type=1),
                         dict(integer,modules={('WrongModule',0,0)})):
            with self.assertRaises(ValueError):
                r.prove_owner(mutation,site,'setArgFromString',funcs,ownership,pe,co)
        args = list(site['args']);args[1]='wrongOperation'
        with self.assertRaises(ValueError):
            r.prove_owner(integer,dict(site,args=args),'setArgFromString',funcs,ownership,pe,co)
        bad = list(funcs[0x71a43b])
        index = next(n for n,i in enumerate(bad) if i.ops==('dword ptr [EDI + 0x24]','ESI'))
        original = bad[index]
        bad[index] = c.Insn(original.address,original.mnemonic,('dword ptr [EDI + 0x28]','ESI'))
        changed = dict(funcs);changed[0x71a43b] = bad
        with self.assertRaises(ValueError):
            r.prove_owner(integer,site,'setArgFromString',changed,ownership,pe,co)
        with self.assertRaises(ValueError):
            r.folded([(integer,'setArgFromString'),(dict(integer,type=1),'setArgFromString')],
                lambda owner,method:r.prove_owner(owner,site,method,funcs,ownership,pe,co))


if __name__ == '__main__':
    unittest.main()
