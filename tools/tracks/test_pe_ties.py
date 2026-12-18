"""Offline fixtures for image-local generic attribution and ambiguity rules."""
import collections
import types
import unittest
from unittest import mock

import pe_ties as pt
from test_audio_ties import definition, instruction


class GenericTies(unittest.TestCase):
    def test_comments_and_character_literals_cannot_supply_string_evidence(self):
        body = '// "comment diagnostic"\n/* "block diagnostic" */\nchar quote = \'"\'; log("real diagnostic");'
        self.assertEqual(pt.literal_values(body), ['real diagnostic'])

    def candidates(self, defs, ins, strings, imports=None, image='Memory.dll'):
        funcs = {int(r['entry'], 16): dict(thunk=False) for r in ins}
        cs, _ = pt.unique_candidates(image, types.SimpleNamespace(imports=imports or {}),
                                     ins, strings, dict(defs=defs), funcs)
        return pt.finish(image, cs, funcs)

    def test_escaped_literal_and_address_only_output(self):
        ds = [definition('f', r'{ log("unique\nmessage"); }')]
        ties, _ = self.candidates(ds, [instruction(0x1000, 0x4000)],
                                 [dict(address='0x4000', value=r'unique\nmessage')])
        self.assertEqual(ties[0]['evidence'], 'string')
        self.assertNotIn('message', ties[0]['detail'])

    def test_uniqueness_includes_duplicate_storage_and_all_bodies(self):
        ds = [definition('f', '{ log("same literal"); }')]
        strings = [dict(address=hex(a), value='same literal') for a in (0x4000, 0x5000)]
        self.assertFalse(self.candidates(ds, [instruction(0x1000, 0x4000), instruction(0x2000, 0x5000)], strings)[0])
        self.assertFalse(self.candidates(ds * 2, [instruction(0x1000, 0x4000)], strings)[0])

    def test_each_image_requires_its_own_literal_reference(self):
        ds = [definition('f', '{ log("unique literal"); }')]
        strings = [dict(address='0x4000', value='unique literal')]
        self.assertEqual(len(self.candidates(ds, [instruction(0x1000, 0x4000)], strings)[0]), 1)
        self.assertFalse(self.candidates(ds, [instruction(0x2000, 0x5000)], strings,
                                         image='BF2VoipServer.exe')[0])

    def test_complete_import_sequence_and_register_load_veto(self):
        ds = [definition('f', '{ Foo(); Bar(); }')]
        ins = [dict(entry='0x1000', address=hex(0x1000 + i), instruction=t, references='') for i, t in enumerate([
            'CALL dword ptr [0x4000]', 'CALL dword ptr [0x4004]'])]
        imports = {0x4000: 'system!Foo', 0x4004: 'system!Bar'}
        self.assertEqual(self.candidates(ds, ins, [], imports)[0][0]['evidence'], 'imports')
        ins.append(dict(ins[0], address='0x1002', instruction='MOV EAX,[0x4004]'))
        self.assertFalse(self.candidates(ds, ins, [], imports)[0])
        self.assertFalse(self.candidates(ds, ins[:1], [], imports)[0])

    def test_table_needs_complete_count_anchor_and_stack_cleanup(self):
        d = definition('f', '{ log("anchor literal"); }')
        d.update(comps=['K', 'f'])
        declaration = dict(d, types=(), const=False)
        result = dict(defs=[d], decls=[declaration])
        funcs = {0x1000: dict(thunk=False)}
        pe = types.SimpleNamespace(dword=lambda a: 0x1000, section=lambda a: '.text')
        by = {0x1000: [dict(instruction='RET')]}
        with mock.patch.dict(pt.TABLES, {'fixture': ((0x4000, 'K', 'K', ('K',), 1),)}, clear=True), \
                mock.patch.object(pt.audio_ties, 'virtuals', return_value=[declaration]):
            cs = collections.defaultdict(list)
            pt.table_candidates('fixture', pe, result, cs, by, funcs)
            self.assertFalse(pt.finish('fixture', cs, funcs)[0])
            cs[0x1000].append((d, 'string', 'literal address'))
            pt.table_candidates('fixture', pe, result, cs, by, funcs)
            self.assertEqual(cs[0x1000][-1][1], 'vtable')
            cs[0x1000] = cs[0x1000][:1]
            by[0x1000][0]['instruction'] = 'RET 0x4'
            pt.table_candidates('fixture', pe, result, cs, by, funcs)
            self.assertEqual(len(cs[0x1000]), 1)


if __name__ == '__main__':
    unittest.main()
