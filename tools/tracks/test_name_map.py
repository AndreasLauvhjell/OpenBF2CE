#!/usr/bin/env python3
"""Synthetic name-evidence fixtures; no retail images or strings are used."""

import csv
import io
from pathlib import Path
import tempfile
import subprocess
import sys
import unittest
from unittest.mock import patch

import name_map as nm
from test_progress import row, write_csv


def pair(a, e, evidence="ledger", image=nm.CLIENT, via="fixture"):
    return nm.Pair(image, a, e, evidence, via)


class NameMap(unittest.TestCase):
    def test_command_line_helpers_share_pair_dataclass_identity(self):
        script = '''
import contextlib, importlib.util, io, sys
spec = importlib.util.spec_from_file_location("__main__", sys.argv[1])
module = importlib.util.module_from_spec(spec)
sys.modules["__main__"] = module
sys.path.insert(0, str(__import__("pathlib").Path(sys.argv[1]).parent))
sys.argv = [sys.argv[1], "--help"]
try:
    with contextlib.redirect_stdout(io.StringIO()):
        spec.loader.exec_module(module)
except SystemExit as result:
    assert result.code == 0
import name_map, class_tables
assert name_map is module
assert class_tables.Matcher({}, {}, {}).nm.Pair is module.Pair
'''
        subprocess.run([sys.executable, "-c", script, str(Path(nm.__file__).resolve())], check=True)

    def test_ledger_exact_names_and_aliases_only(self):
        elf = [dict(address="0x08001000", symbol="F::f() | F::alias()"),
               dict(address="0x08002000", symbol="F::g(int)")]
        rows = [dict(address="0x00401000", symbol="F::alias()"),
                dict(address="0x00402000", symbol="F::g(float)"),
                dict(address="0x00403000", symbol="")]
        result = nm.ledger_pairs(rows, elf)
        self.assertEqual([(p.address, p.elf) for p in result], [(0x401000, 0x8001000)])

    def test_sampled_unverified_names_are_neither_seeds_nor_truth(self):
        elf = [dict(address="0x08001000", symbol="F::f()")]
        rows = [dict(address="0x00401000", symbol="F::f()", status="skipped"),
                dict(address="0x00402000", symbol="F::f()", status="present")]
        self.assertEqual([p.address for p in nm.ledger_pairs(rows, elf)], [0x402000])

    def test_bound_target_check_separates_registrations_targets_and_folds(self):
        rels = [(nm.CLIENT, 10, 100, "fixture.a", "bound-target"),
                (nm.CLIENT, 10, 100, "fixture.b", "bound-target"),
                (nm.DED, 20, 200, "fixture.a", "bound-target")]
        truth = [pair(10, 100), pair(20, 200, "citation", nm.DED)]
        measured = nm.console_target_checks(rels, truth, {})
        self.assertIn((nm.CLIENT, "combined", 2, 1, 2, 1, 1), measured)
        self.assertIn((nm.DED, "combined", 1, 1, 1, 1, 1), measured)
        rels.append((nm.CLIENT, 10, 999, "fixture.folded", "getType"))
        self.assertIn((nm.CLIENT, "combined", 2, 1, 0, 0, 0), nm.console_target_checks(rels, truth, {}))

    def test_citation_parallel_lists_images_and_rejections(self):
        pools = {nm.CLIENT: {0x401000, 0x401010}, nm.DED: {0x501000}, "bf2": {0x8001000, 0x8001010}}
        text = "// ELF 0x8001000 / 0x8001010, client PE 0x401000 / 0x401010."
        self.assertEqual(nm.comment_pairs(text, pools),
                         [(nm.CLIENT, 0x401000, 0x8001000), (nm.CLIENT, 0x401010, 0x8001010)])
        self.assertEqual(nm.comment_pairs("// bf2_w32ded.exe 0x501000; ELF 0x8001000.", pools),
                         [(nm.DED, 0x501000, 0x8001000)])
        for text in ("// PE 0x401000; ELF 0x8001000.",
                     "// calls client PE 0x401000; ELF 0x8001000.",
                     "// client PE 0x401000 calls ELF 0x8001000.",
                     "// client PE 0x401000.\n// The enclosing constructor owns it (ELF 0x8001000).",
                     "// client PE +0x401000; ELF 0x8001000.",
                     "// client PE 0x401000..0x401010; ELF 0x8001000.",
                     "// client PE 0x401000; ELF 0x8001000 / 0x8001010."):
            with self.subTest(text=text):
                self.assertEqual(nm.comment_pairs(text, pools), [])

    def test_file_prefilter_does_not_combine_unrelated_comment_lists(self):
        pools = {nm.CLIENT: {0x401000, 0x401010}, nm.DED: set(),
                 'bf2': {0x8001000, 0x8001010, 0x8001020}}
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            path = root / 'Code/BF2/Fixture.cpp'
            path.parent.mkdir(parents=True)
            text = '''// BF2.exe 0x401000; ELF 0x8001000.
void first() {}
// ELF 0x8001020.
void unrelated() {}
// client PE 0x401010.
// ELF 0x8001010.
void second() {}
'''
            path.write_text(text)
            self.assertEqual(nm.comment_pairs(text, pools), [])  # Unequal file-wide counts.
            found = nm.citation_pairs(root, pools)
            self.assertEqual([(p.address, p.elf) for p in found],
                             [(0x401000, 0x8001000), (0x401010, 0x8001010)])

    def test_image_prefix_names_require_the_same_body_comparison(self):
        pools = {nm.CLIENT: {0x401000, 0x401010}, nm.DED: {0x501000},
                 'bf2': {0x8001000, 0x8001010}}
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rel = 'Code/BF2/Fixture.cpp'
            path = root / rel
            path.parent.mkdir(parents=True)
            path.write_text('''void Player::update() {
#if !DEDICATED
if (client()) {
#else
if (server()) {
#endif
tick();
} }
// BF2.exe 0x401000; bf2_w32ded.exe 0x501000; ELF 0x8001000.
void Player::checked() {}
// BF2.exe 0x401010; ELF 0x8001010.
void Player::other() {}
''')
            self.assertEqual(nm.citation_pairs(root, pools), [])
            write_csv(root / nm.client_bodies.IMAGE_PREFIX_BODIES,
                      ['address', 'server', 'file', 'symbol'],
                      [dict(address='0x401000', server='0x501000',
                            file=rel, symbol='Player::checked')])
            found = nm.citation_pairs(root, pools)
            self.assertEqual({(p.image, p.address, p.elf) for p in found},
                             {(nm.CLIENT, 0x401000, 0x8001000), (nm.DED, 0x501000, 0x8001000)})

    def test_rtti_destructor_pair_overload_reversal_and_whole_table(self):
        elf = [(100, "F::~F()", "destructor"), (101, "F::~F()", "destructor"),
               (102, "F::f(int)", "function"), (103, "F::f(float)", "function"),
               (104, "F::g()", "function")]
        pe = [10, 11, 12, 13]
        expected = [(11, 103), (12, 102), (13, 104)]
        self.assertEqual(nm.reconcile(pe, elf, {11: 103}), expected)
        self.assertEqual(nm.reconcile(pe, elf, {11: 102}), [])
        self.assertEqual(nm.reconcile(pe[:-1], elf, {}), [])
        self.assertEqual(nm.reconcile(pe, [*elf[:-1], (104, "thunk", "thunk")], {}), [])
        windows = {nm.CLIENT: {"F": [(1000, pe)]}}
        linux = {"F": [(2000, elf)]}
        self.assertEqual({(p.address, p.elf) for p in nm.rtti_pairs(windows, linux, {})}, set(expected))
        windows[nm.CLIENT]["F"].append((3000, pe))
        self.assertEqual(nm.rtti_pairs(windows, linux, {}), set())

    def test_strings_unique_per_image_not_reference_count(self):
        strings = {nm.CLIENT: {"a": {10}, "b": {11, 12}, "c": {13}},
                   nm.DED: {"a": {20}}, "bf2": {"a": {100}, "b": {101}, "c": {102, 103}}}
        self.assertEqual({(p.image, p.address, p.elf) for p in nm.string_pairs(strings, 1)},
                         {(nm.CLIENT, 10, 100), (nm.DED, 20, 100)})
        self.assertEqual(nm.string_pairs(strings), set())
        strings[nm.CLIENT]["d"] = {10}
        strings["bf2"]["d"] = {100}
        self.assertEqual({(p.image, p.address, p.elf) for p in nm.string_pairs(strings)},
                         {(nm.CLIENT, 10, 100)})

    def test_calls_order_agreement_count_and_fixed_point(self):
        calls = {nm.CLIENT: {1: [2, 3], 2: [4]}, "bf2": {101: [102, 103], 102: [104]}}
        result, conflicts, _ = nm.infer([pair(1, 101)], [], calls, {}, {}, {}, {"calls"})
        self.assertEqual({a: p.elf for (_, a), p in result.items()}, {1: 101, 2: 102, 3: 103, 4: 104})
        self.assertEqual(conflicts, {})
        self.assertEqual(nm.call_pairs(calls, nm.resolve([pair(1, 101), pair(2, 999)])[0]), set())
        self.assertEqual(nm.call_pairs({nm.CLIENT: {1: [2]}, "bf2": {101: [102, 103]}},
                                      nm.resolve([pair(1, 101)])[0]), set())

    def test_pair_only_allowlisted_kinds_and_records_origin(self):
        rows = [dict(address=nm.hx(10 + i), server=nm.hx(20), kind=kind)
                for i, kind in enumerate(("same", "layout", "minor", "diff", "stub", "lib", "ded-extra"))]
        known = nm.resolve([pair(20, 100, "citation", nm.DED)])[0]
        result = nm.transfer_pairs(rows, known)
        self.assertEqual({p.address for p in result}, {10, 11, 12})
        self.assertTrue(all(";citation;" in p.via for p in result))

    def test_conflict_suppresses_seed_and_revokes_descendants(self):
        seeds = [pair(1, 101), pair(5, 105), pair(6, 106)]
        calls = {nm.CLIENT: {1: [2], 2: [3], 5: [2]},
                 "bf2": {101: [102], 102: [103], 105: [999]}}
        known, conflicts, _ = nm.infer(seeds, [], calls, {}, {}, {}, {"calls"})
        self.assertNotIn((nm.CLIENT, 2), known)
        self.assertNotIn((nm.CLIENT, 3), known)
        self.assertIn((nm.CLIENT, 2), conflicts)
        chosen, clash = nm.resolve([pair(10, 100), pair(10, 200, "citation")])
        self.assertEqual(chosen, {})
        self.assertEqual(set(clash), {(nm.CLIENT, 10)})
        self.assertEqual(len(nm.resolve([pair(10, 100), pair(10, 100, "citation")])[0]), 1)

    def test_holdout_removes_overlaps_keeps_independent_server_evidence(self):
        truth = nm.resolve([pair(10, 100)])[0]
        rows = [dict(address=nm.hx(10), server=nm.hx(20), kind="same")]
        self.assertEqual(nm.holdout_keys(truth, rows), {(nm.CLIENT, 10)})
        self.assertEqual(nm.precision_gate([("ledger", "calls", 100, 100, 99)], {"calls"}), {"calls"})
        self.assertEqual(nm.precision_gate([("ledger", "calls", 100, 100, 98)], {"calls"}), set())
        self.assertEqual(nm.precision_gate([("ledger", "calls", 100, 0, 0)], {"calls"}), set())
        self.assertEqual(nm.precision_gate([("ledger", "calls", 100, 100, 100),
                                            ("citation", "calls", 100, 100, 98)], {"calls"}), set())

    def test_measure_scores_withheld_truth_and_fixed_random_seed(self):
        seeds = [pair(1, 101), pair(2, 102, "citation")]
        calls = {nm.CLIENT: {2: [1]}, "bf2": {102: [999]}}
        args = (seeds, [], calls, {}, {}, {}, {"calls"})
        measured = nm.measure(*args)
        self.assertEqual(measured, nm.measure(*args))
        self.assertIn(("ledger", "calls", 1, 1, 0), measured)

    def test_export_distinct_first_use_and_image_validation(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for image, sub in nm.SUBDIRS.items():
                folder = root / sub
                folder.mkdir()
                (folder / "image.tsv").write_text(f"image\tlanguage\tbase\n{image}\tx86:LE:32:default\t0x00400000\n")
                (folder / "calls.tsv").write_text("entry\tcallees\n0x10\t0x20,0x30,0x20\n")
                (folder / "strings.tsv").write_text("hash\tentry\n" + "a" * 64 + "\t0x10\n")
            calls, strings, counts = nm.load_exports(root)
            self.assertEqual(calls[nm.CLIENT][16], [32, 48])
            self.assertEqual(counts["bf2"], 1)
            (root / "bf2/image.tsv").write_text("image\tlanguage\tbase\nbf2\tx86:LE:64:default\t0x0\n")
            with self.assertRaises(ValueError):
                nm.load_exports(root)

    def test_deterministic_csv_contains_only_schema(self):
        pairs = [pair(20, 200, "string"), pair(10, 100)]
        a = nm.csv_text(pairs, {100: "F::f()", 200: "F::g()"})
        self.assertEqual(a, nm.csv_text(reversed(pairs), {100: "F::f()", 200: "F::g()"}))
        reader = csv.DictReader(io.StringIO(a))
        self.assertEqual(reader.fieldnames, nm.FIELDS)
        self.assertEqual([r["address"] for r in reader], [nm.hx(10), nm.hx(20)])

    def test_generation_gate_pair_holdout_and_byte_repeatability(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            rows = [row(nm.hx(10), size="32", kind="minor", symbol="", server=nm.hx(20)),
                    row(nm.hx(11), size="32", kind="minor", symbol="F::f()", server=nm.hx(20))]
            write_csv(root / "docs/tracks/client/ledger.csv", nm.client.FIELDS, rows)
            write_csv(root / "docs/tracks/bf2/ledger.csv", ["address", "symbol", "status", "evidence"],
                      [dict(address=nm.hx(100), symbol="F::f()", status="future-final", evidence="fixture")])
            exports = root / "exports"
            for image, sub in nm.SUBDIRS.items():
                folder = exports / sub
                folder.mkdir(parents=True)
                (folder / "image.tsv").write_text(f"image\tlanguage\tbase\n{image}\tx86:LE:32:default\t0x0\n")
                entries = [10, 11] if image == nm.CLIENT else [20] if image == nm.DED else [100]
                (folder / "calls.tsv").write_text("entry\tcallees\n" + "".join(f"{nm.hx(a)}\t\n" for a in entries))
                (folder / "strings.tsv").write_text("hash\tentry\n")
            functions = root / "functions.tsv"
            functions.write_text("entry\n" + nm.hx(10) + "\n" + nm.hx(11) + "\n")
            with patch.object(nm, "citation_pairs", return_value=[pair(20, 100, "citation", nm.DED)]), \
                 patch.object(nm, "Elf"), patch.object(nm, "elf_tables", return_value={}), \
                 patch.object(nm, "pe_tables", return_value={}), \
                 patch.object(nm.console, "read_rows", return_value=[]) as bindings:
                args = (root, exports, root / "client", root / "ded", root / "elf", functions)
                first = nm.generate(*args)
                bindings.assert_called_once_with(root, exports, root)
                self.assertEqual(first, nm.generate(*args))
                required = nm.generate(*args, growth_diagnostics=False)
                self.assertEqual(first["names.csv"], required["names.csv"])
                self.assertEqual(first["names-candidates.csv"], required["names-candidates.csv"])
                self.assertIn("--skip-growth-diagnostics", required["names-summary.md"])
                self.assertNotIn("single-string with final anchors", required["names-summary.md"])
            result = list(csv.DictReader(io.StringIO(first["names.csv"])))
            self.assertEqual([(r["address"], r["evidence"]) for r in result],
                             [(nm.hx(10), "pair"), (nm.hx(11), "ledger")])
            self.assertIn("| pair | ledger | pair | 2 | 1 | 1 | 100.000% |", first["names-summary.md"])

    def test_pair_tiny_body_filter_is_independent_of_names(self):
        rows = [dict(address=nm.hx(10 + i), size=str(size), server=nm.hx(20), kind="same")
                for i, size in enumerate((0, 4, 15, 16, 32))]
        known = nm.resolve([pair(20, 100, "citation", nm.DED)])[0]
        self.assertEqual({p.address for p in nm.transfer_pairs(rows, known)}, {13, 14})

    def test_check_does_not_require_disposable_outputs(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "docs/tracks/client").mkdir(parents=True)
            outputs = {"names.csv": "fixture\n", "names-summary.md": "summary\n",
                       "names-candidates.csv": "candidate\n", "console-pairs.csv": "relation\n",
                       "vtable-conflicts.csv": "conflict\n", "class-evidence.json": "{}\n"}
            args = ["--root", str(root), "--binary", str(root / "bf2"),
                    "--client-image", str(root / "BF2.exe"),
                    "--dedicated-image", str(root / "Bf2_w32ded.exe")]
            with patch.object(nm, "generate", return_value=outputs):
                self.assertEqual(nm.main(args), 0)
                for name in ("names-candidates.csv", "console-pairs.csv", "vtable-conflicts.csv", "class-evidence.json"):
                    self.assertFalse((root / "docs/tracks/client" / name).exists())
                    (root / "out/name-map" / name).unlink()
                self.assertEqual(nm.main([*args, "--check"]), 0)

    def test_pair_slot_veto_requires_disjoint_owners_and_alternative_peers(self):
        rows = [dict(address=nm.hx(10), server=nm.hx(20), kind="same")]
        relations = [(nm.CLIENT, 10, 100, "fixture.a", "setArgFromString"),
                     (nm.DED, 21, 100, "fixture.a", "setArgFromString"),
                     (nm.DED, 20, 200, "fixture.b", "setArgFromString"),
                     (nm.CLIENT, 11, 200, "fixture.b", "setArgFromString")]
        excluded, details = nm.pair_slot_exclusions(rows, relations)
        self.assertEqual(excluded, {10})
        self.assertIn(nm.hx(21), details[0][2])
        self.assertFalse(nm.pair_slot_exclusions(rows, relations[:-1])[0])
        relations.append((nm.CLIENT, 10, 200, "fixture.b", "setArgFromString"))
        self.assertFalse(nm.pair_slot_exclusions(rows, relations)[0])


if __name__ == "__main__":
    unittest.main()
