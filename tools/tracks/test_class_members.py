"""Synthetic class/caller evidence and independent admission gates."""
import unittest
from collections import OrderedDict
from unittest.mock import patch
from types import SimpleNamespace

import class_members as cm
import class_tables as ct
import name_map as n
from test_name_map import pair


class ClassMembers(unittest.TestCase):
    def test_scope_preserves_exact_anonymous_namespace_identity(self):
        self.assertEqual(cm.scope("Outer::(anonymous namespace)::Fixture::f()"),
                         "Outer::(anonymous namespace)::Fixture")
        self.assertEqual(cm.scope("int Outer::Fixture::f<int>()"), "")

    def test_colliding_pretty_names_do_not_merge_class_ownership(self):
        m, e = self.fixture()
        m.tables["Fixture", 3000] = m.tables["Fixture", 2000]
        e = cm.Evidence(m, e.names, [], {}, {"Derived": {"Fixture"}},
                        class_ids={("Fixture", 2000): 9000, ("Fixture", 3000): 9001})
        self.assertIn("Fixture", e.ambiguous)
        self.assertFalse(e.scopes[101])
        self.assertFalse(e.parents)

    def test_class_ids_group_secondary_tables_and_require_attested_null_rtti_owner(self):
        elf = SimpleNamespace(symbols=[("_ZTV1A", 100, 64, 0, 1)],
                              word={104: 900, 124: 900, 144: 0}.get)
        self.assertEqual(cm.identities(elf, [("A", 100), ("A", 120), ("B", 140)]),
                         {("A", 100): 900, ("A", 120): 900, ("B", 140): 100})
        with self.assertRaises(ValueError):
            cm.identities(elf, [("Missing", 200)])

    def fixture(self, extra=()):
        linux = {"Fixture": [(2000, [(101, "Fixture::a()", "function"),
                                     (102, "Fixture::b()", "function"),
                                     (103, "Fixture::c()", "function")])]}
        windows = {n.CLIENT: [(1000, [1, 2, 3], {10}), *extra]}
        m = ct.Matcher(windows, linux, {}, sizes={(n.CLIENT, a): 32 for a in range(1, 20)}, minimum=16)
        e = cm.Evidence(m, {101: "Fixture::a()", 102: "Fixture::b()", 103: "Fixture::c()",
                             104: "Fixture::d()", 105: "Fixture::e()"}, [], {})
        return m, e

    def test_slots_require_two_functions_and_exclude_all_shared_code(self):
        m, e = self.fixture([(1100, [1, 8, 9], {11})])
        known = n.resolve([pair(1, 101), pair(2, 102)])[0]
        self.assertFalse(e.pairs(known, {"slots"}))
        m, e = self.fixture()
        self.assertEqual({p.address for p in e.pairs(known, {"slots"})}, {1, 2, 3})
        self.assertFalse(e.pairs(n.resolve([pair(1, 101), pair(10, 999)])[0], {"slots"}))

    def test_propagated_contradictions_are_not_ignored(self):
        _, e = self.fixture()
        known = n.resolve([pair(1, 101), pair(2, 102), pair(3, 999, "vtable")])[0]
        self.assertFalse(e.pairs(known, {"slots"}))

    def test_registry_identity_vetoes_other_class_without_supplying_slot_answers(self):
        m, _ = self.fixture()
        m.registry[n.CLIENT, 1000] = ("Other", 3000)
        e = cm.Evidence(m, {}, [], {})
        self.assertFalse(e.pairs(n.resolve([pair(1, 101), pair(2, 102)])[0], {"slots"}))

    def test_members_require_exact_receiver_and_all_direct_caller_sets(self):
        m, e = self.fixture()
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        e.receiver = {n.CLIENT: ({1: {4}, 2: {4}}, {}, {}, {}, {1: {4}, 2: {4}}),
                      "bf2": ({101: {104}, 102: {104}}, {}, {}, {}, {101: {104}, 102: {104}})}
        known = n.resolve([pair(1, 101), pair(2, 102)])[0]
        ps = e.pairs(known, {"members"})
        self.assertEqual({(p.address, p.elf) for p in ps}, {(4, 104)})
        e.receiver[n.CLIENT][4][9] = {4}  # Extra caller, even without proved receiver.
        self.assertFalse(e.pairs(known, {"members"}))
        e.receiver[n.CLIENT][4].pop(9)
        e.receiver["bf2"][0][101].add(105)
        e.receiver["bf2"][0][102].add(105)
        e.receiver["bf2"][4][101].add(105)
        e.receiver["bf2"][4][102].add(105)
        self.assertFalse(e.pairs(known, {"members"}))  # Two identical caller shapes.

    def test_member_gate_counts_distinct_keys_not_repeated_trials(self):
        ms = n.Measurements()
        ms.extend((trial, "members", 100, 30, 30) for trial in ("ledger", "citation", "console", "fifth"))
        ms.checks["members"].update((n.CLIENT, a) for a in range(30))
        self.assertFalse(n.precision_gate(ms, {"members"}))
        ms.checks["members"].update((n.CLIENT, a) for a in range(100))
        self.assertEqual(n.precision_gate(ms, {"members"}), {"members"})
        ms.append(("ledger / dedicated", "members", 10, 10, 9))
        self.assertFalse(n.precision_gate(ms, {"members"}))

    def test_lifetime_gate_needs_thirty_distinct_checks_and_every_trial_passes(self):
        ms = n.Measurements()
        ms.extend((trial, "lifetime", 50, 20, 20) for trial in ("ledger", "citation", "fifth"))
        ms.checks["lifetime"].update((n.CLIENT, a) for a in range(29))
        self.assertFalse(n.precision_gate(ms, {"lifetime"}))
        ms.checks["lifetime"].add((n.DED, 0))
        self.assertEqual(n.precision_gate(ms, {"lifetime"}), {"lifetime"})
        ms.append(("fifth / dedicated", "lifetime", 10, 10, 9))
        self.assertFalse(n.precision_gate(ms, {"lifetime"}))

    def test_shared_rule_names_inherited_body_and_rebuilds_when_held_out(self):
        m, e = self.fixture([(1100, [1, 2, 4], {11})])
        m.tables["Derived", 3000] = ((101, "Fixture::a()", "function"),
                                    (102, "Fixture::b()", "function"),
                                    (104, "Derived::d()", "function"))
        for pos, a in enumerate((101, 102, 104)):
            m.index[3, pos, a].add(("Derived", 3000))
        seeds = [pair(1, 101), pair(3, 103), pair(4, 104), pair(99, 199), pair(99, 299)]
        enabled = {"slots", "shared"}
        trace = []
        known, _, _ = n.infer(seeds, [], {}, {}, {}, {}, enabled, members=e, trace=trace)
        self.assertEqual(known[n.CLIENT, 2].elf, 102)
        self.assertEqual(known[n.CLIENT, 2].evidence, "shared")
        self.assertEqual(len(e.tied), 2)
        self.assertFalse(e.slot_audit(known))
        self.assertEqual(trace[-1]["names"][n.CLIENT], len(known))
        stats = n.measure(seeds, [], {}, {}, {}, {}, enabled, members=e)
        self.assertIn(("ledger", "shared", 0, 0, 0), stats)
        self.assertGreaterEqual(len(trace), 2)

    def test_slot_audit_counts_occurrences_and_tiny_fold_reasons(self):
        m, e = self.fixture([(1100, [1, 2, 3], {11})])
        m.registry.update({(n.CLIENT, va): ("Fixture", 2000) for va in (1000, 1100)})
        m.sizes[n.CLIENT, 3] = 4
        e.pairs(n.resolve([pair(1, 101), pair(2, 102)])[0], {"slots", "shared"})
        audit = e.slot_audit(n.resolve([pair(1, 101), pair(2, 102)])[0])
        self.assertEqual(len(audit), 2)
        self.assertEqual({r["reason"] for r in audit}, {"tiny body"})

    def test_slot_inventory_distinguishes_diagnostic_fits_from_admitted_layouts(self):
        m, e = self.fixture()
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        # A diagnostic registry fit needs no slot anchors. The admitted slot
        # rule still needs two, so the fit must not enter its inventory.
        m.pairs({})
        self.assertTrue(m.tied)
        e.pairs({}, {"slots"})
        audit = e.slot_audit({}, {"slots"})
        self.assertEqual({r["reason"] for r in audit}, {"eligible omission"})
        self.assertFalse(any(r["admitted_layout"] for r in audit))
        known = n.resolve([pair(1, 101), pair(2, 102)])[0]
        e.pairs(known, {"slots"})
        self.assertTrue(all(r["admitted_layout"] for r in e.slot_audit(known, {"slots"})))

    def test_slot_inventory_records_disabled_shared_filter(self):
        m, e = self.fixture([(1100, [1, 8, 9], {11})])
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        e.pairs({}, {"slots"})
        audit = e.slot_audit({}, {"slots"})
        self.assertEqual({r["address"] for r in audit if r["shared_excluded"]}, {1})

    def test_late_fold_rebuild_keeps_the_surviving_table_identity(self):
        class LateFold:
            tied = [(n.CLIENT, 1000, ("Fixture", 2000), "slots")]
            rejected = []
            disagreements = []
            def pairs(self, known, enabled, forbidden):
                self.assert_not_forbidden = (n.CLIENT, 1000, 2000) not in forbidden
                self.disagreements = []
                ps = {pair(4, 104, "slots", via="Fixture;0x000003E8;0x000007D0")}
                if (n.CLIENT, 5) in known:
                    self.disagreements = [dict(image=n.CLIENT, address=3, reason="folded")]
                elif (n.CLIENT, 3) not in self.consensus_vetoes:
                    ps.add(pair(3, 103, "slots", via="Fixture;0x000003E8;0x000007D0"))
                return ps
        e = LateFold()
        calls = {n.CLIENT: {4: [5]}, "bf2": {104: [105]}}
        known, _, _ = n.infer([pair(1, 101)], [], calls, {}, {}, {}, {"slots", "calls"}, members=e)
        self.assertNotIn((n.CLIENT, 3), known)
        self.assertIn((n.CLIENT, 5), known)
        self.assertTrue(e.assert_not_forbidden)

    def test_registry_class_identity_is_not_an_unchecked_slot_correspondence(self):
        m, e = self.fixture()
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        known = n.resolve([pair(1, 999)])[0]
        self.assertFalse(e.pairs(known, {"slots", "shared"}))
        self.assertEqual(len(e.tied), 1)  # Numeric registry still proves the class.
        self.assertEqual({r["reason"] for r in e.slot_audit(known)}, {"table layout not reconciled"})
        e.consensus_vetoes[n.CLIENT, 3] = "folded"
        self.assertEqual(next(r["reason"] for r in e.slot_audit(known) if r["address"] == 3), "folded")

    def test_shared_growth_registry_identity_does_not_bypass_two_named_functions(self):
        m, e = self.fixture([(1100, [1, 8, 9], {11})])
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        self.assertFalse(e.pairs(n.resolve([pair(1, 101)])[0], {"slots", "shared"}))
        ps = e.pairs(n.resolve([pair(1, 101), pair(2, 102)])[0], {"slots", "shared"})
        self.assertEqual({p.address for p in ps}, {1, 2, 3})

    def test_live_table_withdrawal_retires_the_old_proof_before_rebuild(self):
        class ChangingProof:
            tied = [(n.CLIENT, 1000, ("Fixture", 2000), "slots")]
            rejected, disagreements = [], []
            calls = 0
            def pairs(self, known, enabled, forbidden):
                self.calls += 1
                if self.calls > 20:
                    raise RuntimeError("the same slot proof was rebuilt repeatedly")
                rule = "slots" if (n.CLIENT, 5) in known else "inheritance"
                return {pair(3, 103, rule, via="Fixture;0x000003E8;0x000007D0"),
                        pair(4, 104, "slots", via="Fixture;0x000003E8;0x000007D0")}
        e = ChangingProof()
        calls = {n.CLIENT: {4: [5]}, "bf2": {104: [105]}}
        known, _, _ = n.infer([pair(1, 101)], [], calls, {}, {}, {},
                               {"slots", "inheritance", "calls"}, members=e)
        self.assertEqual(known[n.CLIENT, 3].evidence, "slots")
        self.assertEqual(known[n.CLIENT, 5].elf, 105)

    def test_lifetime_needs_unique_default_shape_and_verified_install(self):
        m, e = self.fixture()
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        e.registry = [dict(image=n.CLIENT, constructor=n.hx(10), **{"class": "Fixture"})]
        e.ctors["Fixture"].add(110)
        e.receiver[n.CLIENT] = ({}, {10: 1000}, {}, {10: 0}, {})
        ps = e.pairs({}, {"lifetime"})
        self.assertEqual({(p.address, p.elf) for p in ps}, {(10, 110)})
        e.ctors["Fixture"].add(111)
        self.assertFalse(e.pairs({}, {"lifetime"}))
        e.ctors["Fixture"] = {110}
        e.receiver[n.CLIENT][3][10] = 4
        self.assertFalse(e.pairs({}, {"lifetime"}))

    def test_typeinfo_requires_runtime_type_and_public_zero_offset_base(self):
        symbols = [("_ZTI1A", 100, 12, 0, 1), ("_ZTI1B", 200, 8, 0, 1),
                   ("_ZTVN10__cxxabiv120__si_class_type_infoE", 300, 44, 0, 1)]
        words = {100: 308, 108: 200}
        elf = SimpleNamespace(symbols=symbols, word=words.get)
        self.assertEqual(cm.bases(elf, lambda ns: ["typeinfo for A", "typeinfo for B"]), {"A": {"B"}})
        words[100] = 999
        self.assertFalse(cm.bases(elf, lambda ns: ["typeinfo for A", "typeinfo for B"]))

    def test_inheritance_needs_base_call_before_store_unique_layout_and_prefix(self):
        m, e = self.fixture([(1100, [4, 5, 6, 7], {11})])
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        m.tables["Derived", 3000] = ((104, "Derived::a()", "function"),
                                     (105, "Derived::b()", "function"),
                                     (106, "Derived::c()", "function"),
                                     (107, "Derived::d()", "function"))
        e.parents = {"Derived": {"Fixture"}}
        e.registry = [dict(image=n.CLIENT, constructor=n.hx(10), **{"class": "Fixture"})]
        e.receiver[n.CLIENT] = ({11: {10}}, {10: 1000, 11: 1100},
                                {11: ([(1, 10)], [(2, 1100)])}, {10: 0, 11: 4}, {})
        ps = e.pairs({}, {"inheritance"})
        self.assertEqual({p.address for p in ps}, {4, 5, 6, 7})
        e.receiver[n.CLIENT][2][11] = ([(3, 10)], [(2, 1100)])
        self.assertFalse(e.pairs({}, {"inheritance"}))
        e.receiver[n.CLIENT][2][11] = ([(1, 10)], [(2, 1100)])
        e.parents["Other"] = {"Fixture"}
        m.tables["Other", 4000] = m.tables["Derived", 3000]
        self.assertFalse(e.pairs({}, {"inheritance"}))

    def test_holdouts_rebuild_class_identity_and_do_not_reuse_a_full_run(self):
        m, e = self.fixture()
        seeds = [pair(1, 101), pair(2, 102)]
        k, _, _ = n.infer(seeds, [], {}, {}, {}, {}, {"slots"}, members=e)
        self.assertEqual(k[n.CLIENT, 3].elf, 103)
        stats = n.measure(seeds, [], {}, {}, {}, {}, {"slots"}, members=e)
        self.assertIn(("ledger", "slots", 0, 0, 0), stats)
        self.assertEqual(n.infer(seeds, [], {}, {}, {}, {}, members=e)[0][n.CLIENT, 3].elf, 103)

    def test_exact_fit_cache_restores_views_and_does_not_reuse_withheld_anchors(self):
        _, e = self.fixture()
        known = n.resolve([pair(1, 101), pair(2, 102)])[0]
        cache = OrderedDict()
        with patch.object(e, "pairs", wraps=e.pairs) as calls:
            expected = e.cached_pairs(known, {"slots"}, set(), cache)
            tied = list(e.tied)
            self.assertFalse(e.cached_pairs({}, {"slots"}, set(), cache))
            self.assertFalse(e.tied)
            self.assertEqual(e.cached_pairs(known, {"slots"}, set(), cache), expected)
            self.assertEqual(e.tied, tied)
            self.assertEqual(calls.call_count, 2)
            self.assertFalse(e.cached_pairs(known, {"slots"}, {(n.CLIENT, 1000, 2000)}, cache))
            self.assertEqual(calls.call_count, 3)
        for a in range(20):
            e.cached_pairs(n.resolve([pair(a + 100, a + 200)])[0], {"slots"}, set(), cache)
        self.assertLessEqual(len(cache), 8)

    def test_only_reporting_inference_retains_disagreement_history(self):
        m, e = self.fixture([(1100, [4, 5, 3], {11})])
        m.tables["Other", 3000] = ((104, "Other::a()", "function"),
                                  (105, "Other::b()", "function"),
                                  (999, "Other::c()", "function"))
        for pos, a in enumerate((104, 105, 999)):
            m.index[3, pos, a].add(("Other", 3000))
        seeds = [pair(1, 101), pair(2, 102), pair(4, 104), pair(5, 105)]
        args = (seeds, [], {}, {}, {}, {}, {"slots", "shared"})
        plain = n.infer(*args, members=e)[0]
        self.assertFalse(e.disagreement_history)
        self.assertFalse(e.rejection_history)
        recorded = n.infer(*args, members=e, trace=[])[0]
        self.assertEqual(plain, recorded)
        self.assertTrue(e.disagreement_history)
        self.assertTrue(e.rejection_history)
        # An older provisional registry name cannot survive the contradiction.
        known = n.infer([*seeds, pair(3, 103, "vtable")], *args[1:], members=e)[0]
        self.assertNotIn((n.CLIENT, 3), known)

    def test_proved_fold_removes_a_seed_name_and_its_call_descendants(self):
        m, e = self.fixture()
        e.slot_matcher.folded.add((n.CLIENT, 3))
        calls = {n.CLIENT: {3: [4]}, "bf2": {103: [104]}}
        known, _, proposals = n.infer([pair(1, 101), pair(2, 102), pair(3, 103)], [],
                                      calls, {}, {}, {}, {"slots", "shared", "calls"}, members=e)
        self.assertNotIn((n.CLIENT, 3), known)
        self.assertNotIn((n.CLIENT, 4), known)
        self.assertFalse(any(p.address == 4 for p in proposals))

    def test_fold_veto_survives_when_its_table_stops_supplying_a_slot(self):
        class EarlierFold:
            tied, rejected, disagreements, unnamed = [], [], [], {}
            first = True
            def pairs(self, known, enabled, forbidden):
                self.disagreements = ([dict(image=n.CLIENT, address=3, reason="folded")]
                                      if self.first else [])
                self.first = False
                return {pair(4, 104, "members")}
        calls = {n.CLIENT: {4: [3], 3: [5]}, "bf2": {104: [103], 103: [105]}}
        known, _, _ = n.infer([pair(1, 101)], [], calls, {}, {}, {},
                               {"slots", "shared", "calls"}, members=EarlierFold())
        self.assertNotIn((n.CLIENT, 3), known)
        self.assertNotIn((n.CLIENT, 5), known)

    def test_bridge_veto_needs_disjoint_slots_and_actual_alternative_peers(self):
        m, e = self.fixture()
        m.windows[n.DED] = [(1200, [11, 12, 13], {19})]
        m.sizes.update({(n.DED, p): 32 for p in (11, 12, 13)})
        m.registry.update({(n.CLIENT, 1000): ("Fixture", 2000), (n.DED, 1200): ("Fixture", 2000)})
        e.pairs({}, set())
        rows = [dict(address=n.hx(1), server=n.hx(12), kind="same"),
                dict(address=n.hx(2), server=n.hx(12), kind="same")]
        excluded, audit = e.bridge_exclusions(rows)
        self.assertEqual(excluded, {1})
        self.assertEqual(len(audit), 1)
        m.windows.pop(n.DED)
        self.assertFalse(e.bridge_exclusions(rows)[0])

    def test_inheritance_does_not_turn_every_table_writer_into_a_constructor(self):
        m, e = self.fixture([(1100, [4, 5, 6, 7], {11, 12})])
        m.registry[n.CLIENT, 1000] = ("Fixture", 2000)
        m.tables["Derived", 3000] = tuple((104 + i, "Derived::f()", "function") for i in range(4))
        e.parents = {"Derived": {"Fixture"}}
        e.registry = [dict(image=n.CLIENT, constructor=n.hx(10), **{"class": "Fixture"})]
        e.ctors["Derived"] = {110}
        e.receiver[n.CLIENT] = ({11: {10}, 12: {10}}, {10: 1000, 11: 1100, 12: 1100},
                                {11: ([(1, 10)], [(2, 1100)]),
                                 12: ([(2, 10)], [(1, 1100)])}, {10: 0, 11: 0, 12: 0}, {})
        ps = e.pairs({}, {"inheritance", "lifetime"})
        self.assertEqual({p.address for p in ps if p.evidence == "lifetime"}, {11})

    def test_reach_uses_frozen_untied_same_subset_without_classifying_remainder(self):
        _, e = self.fixture()
        rows = [dict(address=n.hx(a), kind="same" if a <= 4 else "diff") for a in range(1, 6)]
        baseline = [dict(address=n.hx(a), body="done" if a == 1 else "") for a in range(1, 6)]
        counts = n.class_reach(e, rows, {(n.CLIENT, 3), (n.CLIENT, 4), (n.CLIENT, 5)}, baseline)
        self.assertEqual(counts, dict(same=3, virtual=2, receiver=2, overlap=1, remainder=0))


if __name__ == "__main__":
    unittest.main()
