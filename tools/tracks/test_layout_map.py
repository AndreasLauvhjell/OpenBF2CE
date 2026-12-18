#!/usr/bin/env python3
"""Synthetic layout fixtures; no retail image strings, code or binaries."""

from dataclasses import replace
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

import layout_map as lm


def fixture():
    windows = {a: lm.Function(a) for a in (10, 20, 30, 40, 70, 100)}
    linux = {a: lm.Function(a, "one.cpp") for a in (110, 120, 130, 140, 170, 200)}
    anchors = {10: 110, 40: 140, 70: 170, 100: 200}
    calls = ({a: set() for a in windows}, {a: set() for a in linux})
    strings = ({a: set() for a in windows}, {a: set() for a in linux})
    return lm.Model(windows, linux, anchors, set(), calls, strings, set(), {}, dict(anchors))


def predictions(model, **kwargs):
    return {a: p.elf for a, p in lm.infer_once(model, model.anchors, **kwargs)[0].items()}


class Ordering(unittest.TestCase):
    def test_console_slots_come_from_primary_exports_not_public_locators(self):
        rows = [{"image": lm.CLIENT, "slots": "0x1000"}]
        class ReachedConsoleAnchors(Exception):
            pass
        root, export = Path("/fixture"), Path("/fixture/exports")
        with patch.object(lm, "Elf", return_value=SimpleNamespace(symbols={})), \
                patch.object(lm, "read_table", return_value=[]), \
                patch.object(lm.console, "generate_rows", return_value=rows) as primary, \
                patch.object(lm, "console_anchors", side_effect=ReachedConsoleAnchors) as anchors:
            with self.assertRaises(ReachedConsoleAnchors):
                lm.load(root, export, root / "bf2", root / "BF2.exe", root / "ded.exe", root / "functions.tsv")
        primary.assert_called_once_with(root, export, root)
        self.assertEqual(anchors.call_args.args[0], rows)

    def test_strict_forward_reverse_mixed_and_folding(self):
        self.assertEqual(lm.monotonicity([(3, 30), (1, 10), (2, 20)]), "forward")
        self.assertEqual(lm.monotonicity([(1, 30), (2, 20), (3, 10)]), "reverse")
        self.assertEqual(lm.monotonicity([(1, 30), (2, 10), (3, 20)]), "mixed")
        self.assertEqual(lm.monotonicity([(1, 10), (2, 10)]), "mixed")
        self.assertEqual(lm.monotonicity([(1, 10)]), "insufficient")

    def test_four_anchors_required(self):
        m = fixture()
        m.anchors.pop(100)
        self.assertEqual(predictions(m), {})

    def test_every_anchor_not_just_interval_endpoints_must_agree(self):
        m = fixture()
        m.anchors[70], m.anchors[100] = 200, 170
        self.assertEqual(predictions(m), {})

    def test_anchor_missing_from_function_export_still_checks_order(self):
        m = fixture()
        m.functions.pop(100)
        m.anchors[70], m.anchors[100] = 200, 170
        self.assertEqual(predictions(m), {})

    def test_contiguity_reports_interleaving(self):
        m = fixture()
        m.linux[500] = lm.Function(500, "other.cpp")
        m.anchors[25] = 500
        m.functions[25] = lm.Function(25)
        r = lm.layout_facts(m)[0]
        self.assertEqual(r["order"], "forward")
        self.assertEqual(r["windows_foreign_anchors"], 1)
        self.assertEqual(r["linux_foreign_anchors"], 0)


class Intervals(unittest.TestCase):
    def test_equal_count_pairs_every_interior_in_order(self):
        m = fixture()
        result, stats = lm.infer_once(m, m.anchors)
        self.assertEqual({a: p.elf for a, p in result.items()}, {20: 120, 30: 130})
        self.assertEqual(result[20].length, 2)
        self.assertEqual((result[20].left, result[20].right), (10, 40))
        self.assertEqual(stats["length:2-4"], 1)
        self.assertEqual(stats["length:0"], 2)

    def test_exact_reverse_order(self):
        m = fixture()
        m.anchors = {10: 200, 40: 170, 70: 140, 100: 110}
        m.functions = {a: lm.Function(a) for a in (10, 40, 70, 80, 90, 100)}
        self.assertEqual(predictions(m), {80: 130, 90: 120})

    def test_unequal_counts_abstain(self):
        m = fixture()
        m.linux.pop(130)
        result, stats = lm.infer_once(m, m.anchors)
        self.assertEqual(result, {})
        self.assertEqual(stats["count-mismatch"], 1)
        self.assertEqual(stats["windows-more"], 1)

    def test_windows_anchors_must_be_globally_adjacent(self):
        m = fixture()
        m.linux[999] = lm.Function(999, "other.cpp")
        m.functions[25] = lm.Function(25)
        m.anchors[25] = 999
        self.assertEqual(predictions(m), {})

    def test_linux_anchors_must_be_globally_adjacent(self):
        m = fixture()
        m.linux[125] = lm.Function(125, "other.cpp")
        m.functions[900] = lm.Function(900)
        m.anchors[900] = 125
        result, stats = lm.infer_once(m, m.anchors)
        self.assertEqual(result, {})
        self.assertEqual(stats["elf-anchor-between"], 1)

    def test_foreign_and_unknown_linux_tus_cannot_be_filtered_away(self):
        for tu in ("", "other.cpp"):
            with self.subTest(tu=tu):
                m = fixture()
                m.linux[120] = lm.Function(120, tu)
                result, stats = lm.infer_once(m, m.anchors)
                self.assertEqual(result, {})
                self.assertEqual(stats["foreign-or-unknown-tu"], 1)

    def test_unestablished_entry_and_conflicting_evidence_are_barriers(self):
        for field in ("barriers", "conflicts"):
            m = fixture()
            getattr(m, field).add(25)
            self.assertEqual(predictions(m), {})

    def test_symmetric_exclusion_and_masked_weak_classification(self):
        m = fixture()
        m.functions[25] = lm.Function(25)
        m.linux[125] = lm.Function(125, "one.cpp", "weak")
        # The Linux symbol proves weak status independently. PE identity must
        # actually be established; an unknown body is never guessed weak.
        self.assertEqual(predictions(m), {})
        m.anchors[25] = 125
        self.assertEqual(predictions(m), {20: 120, 30: 130})
        masked = {a: e for a, e in m.anchors.items() if e != 125}
        self.assertEqual(lm.infer_once(m, masked)[0], {})

    def test_explicit_thunk_and_helper_exclusions(self):
        for category in ("thunk", "helper"):
            m = fixture()
            m.functions[25] = lm.Function(25, category=category)
            m.linux[125] = lm.Function(125, "one.cpp", category)
            self.assertEqual(predictions(m), {20: 120, 30: 130})

    def test_existing_contradiction_is_not_a_rank_prediction(self):
        m = fixture()
        m.anchors[20] = 130
        self.assertNotIn(30, predictions(m))


class Vetoes(unittest.TestCase):
    def test_strings_only_veto_never_make_an_interval(self):
        m = fixture()
        m.strings[0][20], m.strings[1][120] = {"first"}, {"second"}
        self.assertEqual(predictions(m), {20: 120, 30: 130})
        self.assertEqual(predictions(m, strings=True), {30: 130})
        m.linux.pop(130)
        self.assertEqual(predictions(m, strings=True), {})

    def test_empty_strings_match_missing_export_does_not(self):
        self.assertTrue(lm.string_veto(1, 2, ({1: set()}, {2: set()})))
        self.assertFalse(lm.string_veto(1, 2, ({}, {2: set()})))
        self.assertFalse(lm.string_veto(1, 2, ({1: {"x"}}, {2: set()})))

    def test_known_callees_must_agree_in_both_directions(self):
        anchors = {7: 107, 8: 108}
        self.assertTrue(lm.call_veto(1, 101, ({1: {7, 9}}, {101: {107, 109}}), anchors))
        self.assertFalse(lm.call_veto(1, 101, ({1: {7, 8}}, {101: {107}}), anchors))
        self.assertFalse(lm.call_veto(1, 101, ({1: {7}}, {101: {107, 108}}), anchors))
        self.assertFalse(lm.call_veto(1, 101, ({}, {101: set()}), anchors))

    def test_call_visibility_uses_only_unmasked_anchors(self):
        m = fixture()
        m.functions[700] = lm.Function(700)
        m.linux[900] = lm.Function(900)
        m.anchors[700] = 900
        m.calls[0][20] = {700}
        self.assertEqual(predictions(m, calls=True), {30: 130})
        masked = {a: e for a, e in m.anchors.items() if a != 700}
        self.assertEqual(set(lm.infer_once(m, masked, calls=True)[0]), {20, 30})

    def test_both_vetoes_are_independently_required(self):
        m = fixture()
        m.strings[0][20] = {"x"}
        m.calls[0][30] = {10}
        self.assertEqual(predictions(m, strings=True, calls=True), {})


class Validation(unittest.TestCase):
    def test_fixed_point_preserves_interval_provenance_and_converges(self):
        m = fixture()
        result, rounds = lm.fixed_point(m, m.anchors)
        self.assertEqual({a: p.elf for a, p in result.items()}, {20: 120, 30: 130})
        self.assertEqual(rounds, 2)
        self.assertEqual(result[20].length, 2)

    def test_fixed_point_revocation_discards_descendants(self):
        m = fixture()
        def fake(active, anchors, strings=False, calls=False):
            if 20 in active.conflicts:
                return {}, {}
            if 20 in anchors:
                return {30: lm.Prediction(30, 130, 1, 20, 40, "one.cpp")}, {}
            return {20: lm.Prediction(20, 120, 1, 10, 40, "one.cpp")}, {}
        # Once 30 is known, the two bodies at 20 disagree about calling it.
        m.calls[0][20] = {30}
        with patch.object(lm, "infer_once", side_effect=fake):
            result, rounds = lm.fixed_point(m, m.anchors, calls=True)
        self.assertEqual(result, {})
        self.assertEqual(rounds, 3)

    def test_transfer_kind_allowlist_minimum_body_and_many_clients(self):
        rows = [dict(address=lm.hx(i + 10), server=lm.hx(50), kind=k, size="16")
                for i, k in enumerate(("same", "layout", "minor", "diff", "stub", "ded-extra", "lib", "unmatched"))]
        rows += [dict(address=lm.hx(20), server=lm.hx(50), kind="same", size="15")]
        transfers = lm.transfer_index(rows)
        self.assertEqual(transfers, {50: {10, 11, 12}})
        m = fixture()
        m.transfer = transfers
        result = lm.transfer({50: lm.Prediction(50, 150, 1, 40, 70, "one.cpp")}, m)
        self.assertEqual({a: p.elf for a, p in result.items()}, {10: 150, 11: 150, 12: 150})
        self.assertTrue(all(p.windows == 50 for p in result.values()))

    def test_conflicts_never_select_a_representative(self):
        unique, conflicts = lm.unique_pairs([(1, 100), (1, 100), (2, 200), (2, 300)])
        self.assertEqual(unique, {1: 100})
        self.assertEqual(conflicts, {2})
        ps = [lm.Prediction(1, e, 1, 0, 2, "x") for e in (100, 200)]
        self.assertEqual(lm.resolve(ps, {}), {})

    def test_gate_needs_200_checks_and_99_percent_pooled(self):
        def row(n, ok):
            return dict(bucket="all", checked=n, agreeing=ok)
        self.assertFalse(lm.gate([row(199, 199)]))
        self.assertFalse(lm.gate([row(200, 197)]))
        self.assertTrue(lm.gate([row(200, 198)]))
        self.assertTrue(lm.gate([row(200, 200), row(1, 0)]))
        self.assertFalse(lm.gate([row(0, 0)]))

    def test_fixed_seed_masks_all_images_of_an_identity(self):
        m = fixture()
        m.anchors = {a: a + 100 for a in range(50)}
        other = replace(m, anchors={a + 1000: a + 100 for a in range(50)})
        first = lm.holdouts({lm.CLIENT: m, lm.DED: other})
        self.assertEqual(first, lm.holdouts({lm.DED: other, lm.CLIENT: m}))
        self.assertEqual(len(first), 5)
        self.assertTrue(all(len(s) == 10 for s in first))
        for hidden in first:
            for model in (m, other):
                remaining = {a: e for a, e in model.anchors.items() if e not in hidden}
                self.assertFalse(set(remaining.values()) & hidden)

    def test_holdout_truth_never_filters_predictions(self):
        m = fixture()
        m.truth = {20: 999, 30: 130}
        measurements = lm.measure(m, [{999, 130}], "client", False, False)
        result = next(r for r in measurements if r["bucket"] == "all")
        self.assertEqual((result["produced"], result["checked"], result["agreeing"]), (2, 2, 1))

    def test_csv_is_repeatable_and_uses_names_schema(self):
        row = dict(zip(lm.NAME_FIELDS, (lm.CLIENT, lm.hx(1), "synthetic::f(int, int)", lm.hx(2), "layout", "fixture")))
        first = lm.csv_text(lm.NAME_FIELDS, [row])
        self.assertEqual(first, lm.csv_text(lm.NAME_FIELDS, [row]))
        self.assertTrue(first.startswith("image,address,symbol,elf_address,evidence,via\n"))

    def test_incomplete_or_wrong_architecture_exports_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "BF2exe"
            path.mkdir()
            (path / "image.tsv").write_text("image\tlanguage\tbase\nBF2.exe\tx86:LE:64:default\t0x00400000\n")
            with self.assertRaises(ValueError):
                lm.load_features(Path(tmp), lm.CLIENT)


if __name__ == "__main__":
    unittest.main()
