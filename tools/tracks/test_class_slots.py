"""Synthetic inventories distinguish unnamed functions from unavailable bodies."""
import unittest

import class_slots as slots


class ClassSlots(unittest.TestCase):
    def fixture(self):
        evidence = dict(windows=[("BF2.exe", 100, [1, 2, 3, 4]),
                                 ("BF2.exe", 200, [1, 2, 3, 4]),
                                 ("Bf2_w32ded.exe", 300, [5])],
                        slot_audit=[dict(image="BF2.exe", address=1, reason="tiny body")])
        ledger = [dict(address=f"0x{a:08X}", kind="same" if a < 5 else "diff") for a in range(1, 6)]
        bodies = [dict(address=r["address"], body="done" if i == 3 else "") for i, r in enumerate(ledger)]
        return evidence, ledger, bodies, [dict(address="0x00000002")]

    def test_same_remainder_counts_functions_once_and_separates_named_open_body(self):
        report = slots.analyze(*self.fixture())
        self.assertEqual(report["untied_same_in_tables"], 3)
        self.assertEqual(report["untied_same_in_tables_by_reason"], {
            "tiny body": 1, "named; Linux source body unavailable": 1, "no established table": 1})
        self.assertEqual(report["kinds"]["same"], dict(tied=1, untied=3))
        self.assertEqual(report["body_status"], dict(done=1, untied=4))

    def test_every_eligible_omission_is_an_error_in_either_image(self):
        evidence, *rest = self.fixture()
        evidence["slot_audit"].append(dict(image="Bf2_w32ded.exe", address=5, reason="eligible omission"))
        with self.assertRaisesRegex(ValueError, "eligible unnamed slots"):
            slots.analyze(evidence, *rest)

    def test_conflicting_reason_is_not_silently_overwritten(self):
        evidence, *rest = self.fixture()
        evidence["slot_audit"].append(dict(image="BF2.exe", address=1, reason="folded"))
        with self.assertRaisesRegex(ValueError, "inconsistent"):
            slots.analyze(evidence, *rest)

    def test_diagnostic_fits_and_disabled_shared_rule_are_not_eligible(self):
        evidence, *rest = self.fixture()
        evidence["slot_audit"] += [
            dict(image="BF2.exe", address=3, reason="eligible omission", admitted_layout=False),
            dict(image="Bf2_w32ded.exe", address=5, reason="eligible omission",
                 admitted_layout=True, shared_excluded=True)]
        report = slots.analyze(evidence, *rest)
        self.assertEqual(report["untied_same_in_tables_by_reason"]["table layout not reconciled"], 1)
        self.assertEqual({r["reason"] for r in slots.inventory(evidence)},
                         {"tiny body", "table layout not reconciled", "shared-slot rule not admitted"})

    def test_admitted_layout_still_rejects_a_real_naming_omission(self):
        evidence, *rest = self.fixture()
        evidence["slot_audit"].append(dict(image="BF2.exe", address=3, reason="eligible omission",
                                           admitted_layout=True, shared_excluded=False))
        with self.assertRaisesRegex(ValueError, "1 eligible unnamed slots"):
            slots.analyze(evidence, *rest)

    def test_unreconciled_peer_does_not_hide_an_admitted_omission(self):
        evidence, *rest = self.fixture()
        evidence["slot_audit"] += [dict(image="BF2.exe", address=3, reason="eligible omission",
                                         admitted_layout=admitted, shared_excluded=False)
                                   for admitted in (True, False)]
        with self.assertRaisesRegex(ValueError, "2 eligible unnamed slots"):
            slots.analyze(evidence, *rest)


if __name__ == "__main__":
    unittest.main()
