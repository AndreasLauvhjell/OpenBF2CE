"""Offline evidence-rule fixtures; no game content or disassembler required."""
import types
import unittest
from unittest import mock

import audio_ties as at


def definition(name, body):
    return dict(file="Code/BF2/Sound/SoundEngine/A.cpp", line=1, comps=[name],
                namespaces=["dice", "hfe"], types=(), nparams=0, const=False,
                body=body, code=body, head="void " + name + "()", comment="")


def instruction(entry, target):
    return dict(entry=hex(entry), address=hex(entry), instruction="PUSH 0x%x" % target,
                references="DATA:%08x" % target)


class EvidenceRules(unittest.TestCase):
    def candidates(self, definitions, instructions, strings):
        functions = {int(i["entry"], 16): dict(thunk=False) for i in instructions}
        with mock.patch.object(at, "TABLES", ()), mock.patch.object(at.pl.mc, "read", return_value=""):
            return at.candidate_ties(types.SimpleNamespace(exports={}), instructions, strings,
                                     dict(defs=definitions, decls=[]), functions)

    def test_unique_literal_ties_definition_and_retains_only_address(self):
        ties, ambiguous = self.candidates([definition("f", '{ log("unique literal"); }')],
            [instruction(0x10001000, 0x10004000)], [dict(address="0x10004000", value="unique literal")])
        self.assertEqual(len(ties), 1)
        self.assertEqual(ties[0]["symbol"], "dice::hfe::f()")
        self.assertNotIn("unique literal", ties[0]["detail"])
        self.assertFalse(ambiguous)

    def test_multiple_source_owners_or_binary_owners_do_not_tie(self):
        ds = [definition(n, '{ log("shared literal"); }') for n in ("a", "b")]
        strings = [dict(address="0x10004000", value="shared literal")]
        self.assertFalse(self.candidates(ds, [instruction(0x10001000, 0x10004000)], strings)[0])
        self.assertFalse(self.candidates(ds[:1], [instruction(a, 0x10004000)
                                               for a in (0x10001000, 0x10002000)], strings)[0])

    def test_duplicate_literal_storage_does_not_fake_uniqueness(self):
        ties, _ = self.candidates([definition("f", '{ log("same literal"); }')],
            [instruction(0x10001000, 0x10004000), instruction(0x10002000, 0x10005000)],
            [dict(address=hex(a), value="same literal") for a in (0x10004000, 0x10005000)])
        self.assertFalse(ties)

    def test_two_distinct_definitions_in_one_original_remain_ambiguous(self):
        ds = [definition("a", '{ log("first literal"); }'), definition("b", '{ log("second literal"); }')]
        ties, ambiguous = self.candidates(ds,
            [instruction(0x10001000, a) for a in (0x10004000, 0x10005000)],
            [dict(address="0x10004000", value="first literal"), dict(address="0x10005000", value="second literal")])
        self.assertFalse(ties)
        self.assertEqual(len(ambiguous), 2)

    def test_ordered_openal_sequence_requires_uniqueness_on_both_sides(self):
        def call(a):
            return dict(entry=hex(a), address=hex(a), instruction="CALL dword ptr [0x10046390]", references="READ:10046390")
        ds = [definition("f", "{ al_Listenerf(0, 1); }")]
        with mock.patch.object(at, "TABLES", ()), mock.patch.object(at.pl.mc, "read", return_value=
                "extern PFN_alListenerf al_Listenerf; // ds:10046390"):
            result = dict(defs=ds, decls=[])
            pe = types.SimpleNamespace(exports={})
            funcs = {a: dict(thunk=False) for a in (0x10001000, 0x10002000)}
            ties, _ = at.candidate_ties(pe, [call(0x10001000)], [], result, funcs)
            self.assertEqual(ties[0]["evidence"], "imports")
            self.assertFalse(at.candidate_ties(pe, [call(a) for a in funcs], [], result, funcs)[0])
            ds.append(definition("g", "{ al_Listenerf(0, 1); }"))
            self.assertFalse(at.candidate_ties(pe, [call(0x10001000)], [], result, funcs)[0])

    def test_unhandled_register_loaded_openal_pointer_refuses_partial_sequence(self):
        load = dict(entry="0x10001000", address="0x10001000",
                    instruction="MOV EBX,[0x10046390]", references="READ:10046390")
        with mock.patch.object(at, "TABLES", ()), mock.patch.object(at.pl.mc, "read", return_value=
                "extern PFN_alListenerf al_Listenerf; // ds:10046390"):
            with self.assertRaisesRegex(ValueError, "unhandled register-loaded"):
                at.candidate_ties(types.SimpleNamespace(exports={}), [load], [],
                                  dict(defs=[], decls=[]), {0x10001000: dict(thunk=False)})

    def test_one_definition_in_two_originals_remains_ambiguous(self):
        ds = [definition("a", '{ log("first literal"); log("second literal"); }')]
        ties, ambiguous = self.candidates(ds,
            [instruction(0x10001000, 0x10004000), instruction(0x10002000, 0x10005000)],
            [dict(address="0x10004000", value="first literal"), dict(address="0x10005000", value="second literal")])
        self.assertFalse(ties)
        self.assertEqual(len(ambiguous), 2)


if __name__ == "__main__":
    unittest.main()
