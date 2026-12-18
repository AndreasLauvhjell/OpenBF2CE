#!/usr/bin/env python3
"""Synthetic class tables exercise constraints, never retail image literals."""
import unittest

import class_tables as ct
import name_map as nm
from test_name_map import pair


def slot(a, name=None, kind="function"):
    return a, name or f"Fixture::f{a}()", kind


class ClassTables(unittest.TestCase):
    def test_folding_signature_normalizes_only_internal_branch_destinations(self):
        a = [(100, "TEST", "EAX;EAX"), (102, "JZ", "0x68"), (104, "RET", "")]
        b = [(200, "TEST", "EAX;EAX"), (202, "JZ", "0xcc"), (204, "RET", "")]
        self.assertEqual(ct.instruction_signature(a), ct.instruction_signature(b))
        for changed in ([(200, "TEST", "ECX;ECX"), *b[1:]],
                        [b[0], (202, "JZ", "0x500"), b[2]],
                        [(200, "MOV", "EAX;0x64"), *b[1:]], b[:-1]):
            self.assertNotEqual(ct.instruction_signature(a), ct.instruction_signature(changed))
        self.assertNotEqual(ct.instruction_signature([(100, "CALL", "0x64"), (104, "RET", "")]),
                            ct.instruction_signature([(200, "CALL", "0xc8"), (204, "RET", "")]))
    def test_field_setter_filter_requires_the_entire_fixed_pattern(self):
        body = [("PUSH", ["EBP"]), ("MOV", ["EBP", "ESP"]),
                ("MOV", ["EAX", "dword ptr [EBP + 0x8]"]),
                ("MOV", ["dword ptr [ECX + 0x14c]", "EAX"]),
                ("POP", ["EBP"]), ("RET", ["0x4"])]
        self.assertTrue(ct.field_setter(body))
        body[3] = ("ADD", ["dword ptr [ECX + 0x14c]", "EAX"])
        self.assertFalse(ct.field_setter(body))
        body[3] = ("MOV", ["dword ptr [ECX + 0x14c]", "EAX"])
        self.assertFalse(ct.field_setter([*body, ("NOP", [])]))

    def matcher(self, linux=None, windows=None, **kw):
        return ct.Matcher(windows or {nm.CLIENT: [(1000, [1, 2, 3], {10})]},
                          linux or {"Fixture": [(2000, [slot(101), slot(102), slot(103)])]},
                          kw.pop("owners", {}), **kw)

    def known(self, *ps):
        return nm.resolve(ps)[0]

    def test_two_anchors_unique_table_and_no_contradiction(self):
        m = self.matcher()
        self.assertEqual(m.pairs(self.known(pair(1, 101))), set())
        ps = m.pairs(self.known(pair(1, 101), pair(2, 102)))
        self.assertEqual({(p.address, p.elf) for p in ps}, {(1, 101), (2, 102), (3, 103)})
        self.assertEqual(m.pairs(self.known(pair(1, 101), pair(2, 102), pair(3, 999))), set())
        m.tables["Other", 3000] = m.tables["Fixture", 2000]
        for pos, a in enumerate((101, 102, 103)):
            m.index[3, pos, a].add(("Other", 3000))
        self.assertEqual(m.pairs(self.known(pair(1, 101), pair(2, 102))), set())

    def test_constructor_must_be_tied_to_exact_class(self):
        m = self.matcher(owners={110: {"Fixture"}})
        self.assertTrue(m.pairs(self.known(pair(1, 101), pair(10, 110))))
        self.assertFalse(m.pairs(self.known(pair(1, 101), pair(10, 999))))

    def test_slot_count_and_folded_anchor_abstention(self):
        m = self.matcher(windows={nm.CLIENT: [(1000, [1, 1, 3], {})]},
                         linux={"Fixture": [(2000, [slot(101), slot(101), slot(103)])]})
        self.assertFalse(m.pairs(self.known(pair(1, 101))))
        m = self.matcher(windows={nm.CLIENT: [(1000, [1, 2], {})]})
        self.assertFalse(m.pairs(self.known(pair(1, 101), pair(2, 102))))

    def test_destructors_overloads_and_purecall(self):
        linux = {"Fixture": [(2000, [slot(90, "Fixture::~Fixture()", "destructor"),
                                      slot(91, "Fixture::~Fixture()", "destructor"),
                                      slot(101, "Fixture::f(int)"), slot(102, "Fixture::f(float)"),
                                      slot(0, "", "pure")])]}
        m = self.matcher(linux=linux, windows={nm.CLIENT: [(1000, [9, 2, 1, 8], {})]},
                         pure={(nm.CLIENT, 8)})
        ps = m.pairs(self.known(pair(1, 101), pair(2, 102)))
        self.assertEqual({p.address for p in ps}, {1, 2})
        self.assertFalse(m.pairs(self.known(pair(1, 101), pair(2, 102), pair(8, 999))))
        m.pure.clear()
        self.assertFalse(m.pairs(self.known(pair(1, 101), pair(2, 102))))

    def test_thunk_needs_same_adjustment_and_established_target(self):
        m = self.matcher(linux={"Fixture": [(2000, [slot(101), slot(102), slot(103, kind="thunk")])]},
                         thunks={(nm.CLIENT, 3): (-4, 4), ("bf2", 103): (-4, 104)})
        k = self.known(pair(1, 101), pair(2, 102), pair(4, 104))
        self.assertEqual({p.address for p in m.pairs(k)}, {1, 2})
        self.assertFalse(m.pairs({**k, (nm.CLIENT, 3): pair(3, 999)}))
        m.thunks[nm.CLIENT, 3] = (-8, 4)
        self.assertFalse(m.pairs(k))

    def test_shared_slot_revokes_whole_weaker_table(self):
        windows = {nm.CLIENT: [(1000, [1, 2, 3], {}), (1004, [4, 5, 3], {})]}
        linux = {"Fixture": [(2000, [slot(101), slot(102), slot(103)])],
                 "Other": [(3000, [slot(104), slot(105), slot(999)])]}
        m = self.matcher(windows=windows, linux=linux)
        k = self.known(pair(1, 101), pair(2, 102), pair(4, 104, "string"), pair(5, 105, "string"))
        ps = m.pairs(k)
        self.assertEqual({p.address for p in ps}, {1, 2, 3})
        self.assertEqual(m.rejected[0][3], "shared-slot")
        k = self.known(pair(1, 101), pair(2, 102), pair(4, 104), pair(5, 105))
        self.assertFalse(m.pairs(k))

    def test_fixed_point_and_holdout_do_not_reuse_hidden_anchors(self):
        m = self.matcher()
        seeds = [pair(1, 101), pair(2, 102)]
        known, _, _ = nm.infer(seeds, [], {}, {}, {}, {}, {"vtable"}, vtables=m)
        self.assertEqual(known[nm.CLIENT, 3].elf, 103)
        stats = nm.measure(seeds, [], {}, {}, {}, {}, {"vtable"}, vtables=m)
        self.assertIn(("ledger", "vtable", 0, 0, 0), stats)

    def test_later_independent_table_can_revoke_a_provisional_slot(self):
        windows = {nm.CLIENT: [(1000, [1, 2, 3], {}), (1004, [4, 5, 3], {})]}
        linux = {"Fixture": [(2000, [slot(101), slot(102), slot(103)])],
                 "Other": [(3000, [slot(104), slot(105), slot(999)])]}
        m = self.matcher(windows=windows, linux=linux)
        k = self.known(pair(1, 101, "string"), pair(2, 102, "string"), pair(3, 103, "vtable"),
                       pair(4, 104), pair(5, 105))
        self.assertEqual({(p.address, p.elf) for p in m.pairs(k)}, {(4, 104), (5, 105), (3, 999)})

    def test_withdrawn_table_rebuilds_and_removes_transitive_descendants(self):
        class Changing:
            rejected, tied = [], []
            def pairs(self, known, forbidden=()):
                if (nm.CLIENT, 4) in known:
                    return {pair(3, 999, "vtable", via="Other;0x00001004;0x00003000")}
                if (nm.CLIENT, 1000, 2000) in forbidden:
                    return set()
                return {pair(7, 107, "vtable", via="Fixture;0x000003E8;0x000007D0")}
        calls = {nm.CLIENT: {5: [6], 6: [4], 7: [8]}, "bf2": {105: [106], 106: [104], 107: [108]}}
        known, _, _ = nm.infer([pair(5, 105)], [], calls, {}, {}, {}, {"calls", "vtable"}, vtables=Changing())
        self.assertEqual(known[nm.CLIENT, 3].elf, 999)
        self.assertNotIn((nm.CLIENT, 7), known)
        self.assertNotIn((nm.CLIENT, 8), known)

    def consensus_fixture(self, second=103):
        m = self.matcher(
            windows={nm.CLIENT: [(1000, [1, 2, 3, 6], {}), (1100, [4, 5, 3, 7], {})]},
            linux={"Fixture": [(2000, [slot(101), slot(102), slot(103), slot(106)])],
                   "Derived": [(2100, [slot(104), slot(105), slot(second), slot(107)])]})
        m.consensus = True
        return m, self.known(pair(1, 101), pair(2, 102), pair(4, 104), pair(5, 105))

    def test_consensus_shared_address_and_same_address_aliases(self):
        m, known = self.consensus_fixture()
        ps = m.pairs(known)
        self.assertEqual({p.elf for p in ps if p.address == 3}, {103})
        self.assertEqual(len(m.tied), 2)
        self.assertFalse(m.disagreements)

    def test_consensus_uses_named_slot_count_and_keeps_disagreement_unnamed(self):
        m, known = self.consensus_fixture(999)
        # Evidence precedence cannot outweigh an additional agreeing function.
        known[nm.CLIENT, 6] = pair(6, 106, "string")
        ps = m.pairs(known)
        self.assertEqual([va for _, va, *_ in m.tied], [1000])
        self.assertNotIn(3, {p.address for p in ps})
        self.assertEqual(m.unnamed[nm.CLIENT, 3], "disagreement")
        self.assertEqual([s["table"] for s in m.disagreements[0]["slots"] if s["removed"]], [1100])

    def test_consensus_equal_support_abstains_on_both_tables(self):
        m, known = self.consensus_fixture(999)
        self.assertFalse(m.pairs(known))
        self.assertFalse(m.tied)

    def test_consensus_fold_does_not_revoke_valid_tables(self):
        m, known = self.consensus_fixture(999)
        m.folded.add((nm.CLIENT, 3))
        ps = m.pairs(known)
        self.assertEqual(len(m.tied), 2)
        self.assertNotIn(3, {p.address for p in ps})
        self.assertEqual(m.disagreements[0]["reason"], "folded")

    def test_equal_complete_elf_code_explains_fold_without_choosing_a_name(self):
        m, known = self.consensus_fixture(999)
        m.code = {103: "identical-complete-code", 999: "identical-complete-code"}
        ps = m.pairs(known)
        self.assertEqual(len(m.tied), 2)
        self.assertNotIn(3, {p.address for p in ps})
        self.assertEqual(m.disagreements[0]["reason"], "folded")

    def test_consensus_repeated_slot_cannot_hide_within_table_fold(self):
        m = self.matcher(windows={nm.CLIENT: [(1000, [1, 2, 3, 3], {})]},
                         linux={"Fixture": [(2000, [slot(101), slot(102), slot(103), slot(999)])]})
        m.consensus = True
        self.assertEqual({p.address for p in m.pairs(self.known(pair(1, 101), pair(2, 102)))}, {1, 2})
        self.assertEqual(m.unnamed[nm.CLIENT, 3], "folded")
        self.assertEqual(len(m.tied), 1)

    def test_consensus_weak_symbol_supplies_no_name(self):
        m, known = self.consensus_fixture()
        m.weak.add(103)
        self.assertNotIn(3, {p.address for p in m.pairs(known)})
        self.assertEqual(m.unnamed[nm.CLIENT, 3], "Linux function is weak or has no symbol")

    def test_consensus_propagated_prediction_cannot_veto_a_stronger_independent_table(self):
        m, known = self.consensus_fixture(999)
        m.strict = True
        known[nm.CLIENT, 3] = pair(3, 103, "shared")
        known[nm.CLIENT, 7] = pair(7, 107)
        ps = m.pairs(known)
        self.assertEqual([va for _, va, *_ in m.tied], [1100])
        self.assertNotIn(3, {p.address for p in ps})

    def test_consensus_special_slot_veto_includes_every_occurrence(self):
        m, known = self.consensus_fixture()
        layout = list(m.tables["Derived", 2100])
        layout[2] = slot(103, kind="thunk")
        m.tables["Derived", 2100] = tuple(layout)
        m.thunks.update({("bf2", 103): (-4, 108), (nm.CLIENT, 3): (-4, 8)})
        known[nm.CLIENT, 8] = pair(8, 108)
        ps = m.pairs(known)
        self.assertNotIn(3, {p.address for p in ps})
        self.assertEqual(m.unnamed[nm.CLIENT, 3], "Linux slot is a thunk")


if __name__ == "__main__":
    unittest.main()
