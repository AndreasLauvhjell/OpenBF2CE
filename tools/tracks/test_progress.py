#!/usr/bin/env python3
"""Offline contracts for the client ledger and progress page (standard library only).

    python3 tools/tracks/test_progress.py
"""

import contextlib
import csv
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

import client_ledger as client
import progress
import client_bodies


def row(address="0x00401000", status="present", kind="diff", **changes):
    result = dict(zip(client.FIELDS, ("BF2.exe", address, "10", "f()", "Code/BF2/Game/F.cpp",
                                      status, "e976b82b" if status in client.VERDICTS else "", kind, "")))
    return {**result, **changes}


def write_csv(path, fields, rows, delimiter=","):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="") as f:
        writer = csv.DictWriter(f, fields, delimiter=delimiter, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def markdown_rows(page, heading):
    section = page.split("## " + heading + "\n", 1)[1].split("\n## ", 1)[0]
    first_table = section[section.index("| "):].split("\n\n", 1)[0]
    return [[c.strip() for c in line.strip("|").split("|")]
            for line in first_table.splitlines()]


class ClientLedger(unittest.TestCase):
    def test_import_projects_only_public_columns(self):
        fields = "pe size kind ded match delta cluster elf src basis srchash tier status cite flag finding run note".split()
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "review.tsv"
            cases = []
            for i, status in enumerate(client.STATUSES):
                case = {key: f"private {key}\tquoted\ntext" for key in fields}
                case.update(pe=f"0x0040{1000 + i:04X}", size="12", kind="same" if status == "none" else "diff",
                            ded="0x00402530" if i == 0 else "-", elf="0x08012345 dice::f(int, char const*)" if i == 0 else "-",
                            src="Code/BF2/Game/F.cpp:502" if i == 0 else ("absent: no source" if i == 1 else "-"),
                            status=status)
                cases.append(case)
            write_csv(path, fields, reversed(cases), "\t")
            public = client.import_table(path, "e976b82b")
            self.assertEqual(len(public), len(cases))
            self.assertEqual(list(public[0]), client.FIELDS)
            self.assertEqual(public[0]["symbol"], "dice::f(int, char const*)")
            self.assertEqual(public[0]["file"], "Code/BF2/Game/F.cpp")
            self.assertEqual(public[0]["server"], "0x00402530")
            for imported in public:
                self.assertEqual(imported["commit"], "e976b82b" if imported["status"] in client.VERDICTS else "")
                self.assertNotIn("private", " ".join(imported.values()))
            self.assertEqual(public[1]["file"], "")
            self.assertEqual(public[2]["file"], "")
            self.assertEqual(public[1]["symbol"], "")
            self.assertEqual(public[1]["server"], "")
            output = Path(tmp) / "ledger.csv"
            client.write_ledger(output, public)
            self.assertNotIn(b"\r", output.read_bytes())
            self.assertEqual(client.load_ledger(output), public)

    def test_invalid_client_rows(self):
        cases = [([row(), row()], "duplicate"),
                 ([row(status="unknown")], "unknown"),
                 ([row(status="none", kind="diff")], "none requires"),
                 ([row("0x00402000"), row()], "not sorted"),
                 ([row(commit="")], "commit"),
                 ([row(status="todo", commit="e976b82b")], "commit"),
                 ([row(server="not-an-address")], "server"),
                 ([row(size="-1")], "size"),
                 ([row(kind="unknown")], "unknown"),
                 ([row(file="/private/source.cpp")], "path")]
        for rows, message in cases:
            with self.subTest(message=message, rows=rows), self.assertRaisesRegex(ValueError, message):
                client.validate(rows)

    def test_summary_check_is_read_only_and_detects_changes(self):
        with tempfile.TemporaryDirectory() as tmp:
            ledger, summary = Path(tmp) / "ledger.csv", Path(tmp) / "summary.md"
            client.write_ledger(ledger, [row()])
            args = ["--ledger", str(ledger), "--summary", str(summary)]
            self.assertEqual(client.main(args), 0)
            self.assertEqual(client.main([*args, "--check"]), 0)
            before = summary.read_bytes()
            client.write_ledger(ledger, [row(status="gap")])
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(client.main([*args, "--check"]), 1)
            self.assertEqual(summary.read_bytes(), before)
            self.assertEqual(client.main(args), 0)
            self.assertEqual(client.main([*args, "--check"]), 0)


class Progress(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        self.data = []
        for index, (_, directory, image, _) in enumerate(progress.PARTS):
            if directory == "tracks/client":
                rows = [row(f"0x0040{1000 + i:04X}", status=status, kind="lib" if status == "none" else "diff")
                        for i, status in enumerate(client.STATUSES)]
                fields = client.FIELDS
            else:
                statuses = [("done", "skip-lib", "skip-debug"),
                            ("done", "chosen", "stop", "skip", "todo", "todo"),
                            ("done", "stop", "chosen", "unattributed"), ("done", "todo")][index]
                rows = [{k: v for k, v in row(f"0x1000{1000 + i:04X}", status=status).items()
                         if k in progress.CONTRACT} for i, status in enumerate(statuses)]
                for r in rows:
                    r["image"] = image
                fields = list(progress.CONTRACT)
                if index == 0:
                    fields.remove("image")
                    rows = [{k: v for k, v in r.items() if k != "image"} for r in rows]
                if index == 1:
                    rows.append({**rows[0], "image": "BF2.exe", "address": "0x004003E8"})
            self.data.append(rows)
            write_csv(self.root / "docs" / directory / "ledger.csv", fields, rows)
        write_csv(self.root / "docs/tracks/bf2/ledger.csv", progress.CONTRACT, self.data[3])
        inventory = []
        for _, directory, image, _ in progress.PARTS:
            key = "ai" if directory == "ai-reconstruct" else directory.split("/")[-1]
            if key == "srv":
                key = "bf2"
            included = self.data[3] if key == "bf2" else self.data[len(inventory)]
            inventory.append(dict(zip(progress.BINARY_FIELDS,
                (image, "fixture", "ledger", key, str(sum(r.get("image", image) == image for r in included)), "", ""))))
        inventory.append(dict(zip(progress.BINARY_FIELDS,
            ("BF2Editor.exe", "fixture", "ledger", "", "", "", "function lists not made yet"))))
        write_csv(self.root / "docs/tracks/binaries.csv", progress.BINARY_FIELDS, inventory)
        write_csv(self.root / "docs/tracks/client/bodies.csv", client_bodies.FIELDS, [
            {k: r[k] if k in ("image", "address", "size", "symbol") else "" for k in client_bodies.FIELDS}
            for r in self.data[4]])
        write_csv(self.root / "docs/tracks/rend/attribution.csv", ["address", "class"],
                  [{"address": self.data[1][4]["address"], "class": "compiler"}])
        write_csv(self.root / "docs/tracks/markers.csv", ["kind", "file", "line", "function", "note"],
                  [{"kind": "abort", "file": "Code/BF2/Game/F.cpp", "line": "1", "function": "f", "note": ""}])

    def cli(self, *args):
        return subprocess.run([sys.executable, str(Path(progress.__file__)), "--root", str(self.root), *args],
                              capture_output=True, text=True)

    def test_totals_equal_rows_and_bytes(self):
        page = progress.build_page(self.root)
        universe = markdown_rows(page, "Original binary inventory")
        for cells in universe[2:]:
            self.assertEqual(sum(int(cells[j]) for j in range(3, 11)), int(cells[2]))
        client_image = next(c for c in universe[2:] if c[0] == "BF2.exe")
        self.assertEqual(client_image[11], "0 / 8")
        self.assertIn("present: 1", client_image[12])
        table = markdown_rows(page, "Ledger summary")
        for i, cells in enumerate(table[2:]):
            name, directory, image, _ = progress.PARTS[i]
            included = [r for r in self.data[i] if r.get("image", image) == image]
            self.assertEqual(cells[:3], [name, image, str(len(included))])
            if i < 4:
                counts = [int(cells[j]) for j in range(3, 8)]
                self.assertEqual(sum(counts), len(included))
        attribution = markdown_rows(page, "Renderer open rows by attribution")
        self.assertIn(["compiler", "1", "10"], attribution)
        self.assertIn(["No attribution class", "1", "10"], attribution)
        self.assertEqual(attribution[-1], ["Total", "2", "20"])
        groups = markdown_rows(page, "Client program")[:8]
        self.assertEqual(groups[-1], ["Total", "8", "80"])
        self.assertEqual(sum(int(r[1]) for r in groups[2:-1]), 8)
        self.assertEqual(sum(int(r[2]) for r in groups[2:-1]), 80)
        self.assertIn("| Total | 1 | Source marker findings |", page)

    def test_check_fails_after_change_then_passes_after_regeneration(self):
        self.assertEqual(self.cli().returncode, 0)
        self.assertEqual(self.cli("--check").returncode, 0)
        path = self.root / "docs/tracks/srv/ledger.csv"
        rows, fields = client.read_table(path, progress.CONTRACT)
        rows[1]["status"] = "done"
        write_csv(path, fields, rows)
        page_before = (self.root / "docs/progress.md").read_bytes()
        result = self.cli("--check")
        self.assertEqual(result.returncode, 1)
        self.assertIn("regenerated", result.stderr)
        self.assertEqual((self.root / "docs/progress.md").read_bytes(), page_before)
        self.assertEqual(self.cli().returncode, 0)
        self.assertEqual(self.cli("--check").returncode, 0)

    def test_renderer_inventory_uses_attribution_only_for_open_renderer_rows(self):
        path = self.root / "docs/tracks/rend/ledger.csv"
        rows, fields = client.read_table(path, progress.CONTRACT)
        extras = [dict(rows[4], address=f"0x1000{2000 + i:04X}") for i in range(3)]
        write_csv(path, fields, rows + extras)
        inventory_path = self.root / "docs/tracks/binaries.csv"
        inventory, columns = client.read_table(inventory_path, progress.BINARY_FIELDS)
        inventory[1]["functions"] = "9"
        write_csv(inventory_path, columns, inventory)
        write_csv(self.root / "docs/tracks/rend/attribution.csv", ["address", "class"], [
            {"address": rows[4]["address"], "class": "compiler"},
            {"address": extras[0]["address"], "class": "stl"},
            {"address": extras[1]["address"], "class": "crt"},
            {"address": extras[2]["address"], "class": "missing"},
            {"address": rows[0]["address"], "class": "compiler"},
            {"address": rows[-1]["address"], "class": "compiler"}])
        before = path.read_bytes()
        page = progress.build_page(self.root)
        renderer = next(r for r in markdown_rows(page, "Original binary inventory") if r[0] == "RendDX9.dll")
        self.assertEqual(renderer[2:11], ["9", "1", "1", "1", "2", "1", "1", "0", "2"])
        self.assertEqual(path.read_bytes(), before)
        self.assertIn("top table also counts", page)
        self.assertIn("renderer ledger itself is unchanged", page)

    def test_summary_totals_are_never_used(self):
        path = self.root / "docs/tracks/rend/ledger-summary.md"
        path.write_text("Generated by `tool.py` at abcdef12 from inputs.\n999 done / 777 todo\n")
        expected = progress.build_page(self.root)
        path.write_text("Generated by `tool.py` at abcdef12 from inputs.\n0 done / 0 todo\n")
        (self.root / "docs/tracks/swf/ledger-summary.md").write_text("1916 done / 67 todo\n")
        self.assertEqual(progress.build_page(self.root), expected)
        self.assertIn("`abcdef12`", expected)
        self.assertIn("| Menu player | unknown |", expected)

    def test_validates_every_ledger_including_excluded_renderer_rows(self):
        for _, directory, _, _ in progress.PARTS:
            path = self.root / "docs" / directory / "ledger.csv"
            original = path.read_bytes()
            rows, fields = client.read_table(path, ("status",))
            for mutation in ("duplicate", "status", "columns"):
                with self.subTest(directory=directory, mutation=mutation):
                    changed = [dict(r) for r in rows]
                    if mutation == "duplicate":
                        changed.append(dict(changed[-1]))
                    elif mutation == "status":
                        changed[-1]["status"] = "invalid"
                    selected = [f for f in fields if f != "size"] if mutation == "columns" else fields
                    write_csv(path, selected, [{k: r[k] for k in selected} for r in changed])
                    with self.assertRaises(ValueError):
                        progress.build_page(self.root)
                    path.write_bytes(original)
            path.unlink()
            with self.assertRaises(OSError):
                progress.build_page(self.root)
            path.write_bytes(original)

    def test_marker_refresh_uses_declared_scope(self):
        def scan(command, **_):
            # The scan writes tab-separated rows; an empty note leaves a trailing tab.
            Path(command[command.index("--tsv") + 1]).write_text(
                "kind\tfile\tline\tfunction\tnote\n"
                "partial\tCode/BF2/Menu/G.cpp\t7\tg\t\n", encoding="utf-8")

        with mock.patch.object(progress.subprocess, "run", side_effect=scan) as run:
            self.assertEqual(progress.main(["--root", str(self.root), "--refresh-markers"]), 0)
        command = run.call_args.args[0]
        self.assertEqual(command[2:2 + len(progress.MARKER_PATHS)], list(progress.MARKER_PATHS))
        saved = (self.root / "docs/tracks/markers.csv").read_text(encoding="utf-8")
        self.assertEqual(saved, "kind,file,line,function,note\npartial,Code/BF2/Menu/G.cpp,7,g,\n")
        self.assertFalse(any(line != line.rstrip() for line in saved.splitlines()))
        self.assertIn("| partial | 1 |", (self.root / "docs/progress.md").read_text(encoding="utf-8"))

    def assert_check_rejects(self, message):
        result = self.cli("--check")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(message, result.stderr)

    def test_missing_ledger_and_wrong_image_count(self):
        self.assertEqual(self.cli().returncode, 0)
        path = self.root / "docs/tracks/bf2/ledger.csv"
        before = path.read_bytes()
        path.unlink()
        self.assert_check_rejects("No such file")
        path.write_bytes(before)
        rows, fields = client.read_table(path, progress.CONTRACT)
        write_csv(path, fields, rows[:-1])
        self.assert_check_rejects("expected 2")

    def test_missing_inventory_ledger_key(self):
        path = self.root / "docs/tracks/binaries.csv"
        rows, fields = client.read_table(path, progress.BINARY_FIELDS)
        rows[0]["ledger"] = ""
        write_csv(path, fields, rows)
        self.assert_check_rejects("has no ledger")

    def test_duplicate_within_and_across_ledgers(self):
        path = self.root / "docs/tracks/bf2/ledger.csv"
        rows, fields = client.read_table(path, progress.CONTRACT)
        write_csv(path, fields, rows + rows[:1])
        self.assert_check_rejects("duplicate image+address")
        write_csv(path, fields, rows)
        write_csv(self.root / "docs/tracks/other/ledger.csv", fields, rows[:1])
        inventory_path = self.root / "docs/tracks/binaries.csv"
        inventory, columns = client.read_table(inventory_path, progress.BINARY_FIELDS)
        inventory.append({**inventory[3], "platform": "other", "ledger": "other", "functions": "1"})
        write_csv(inventory_path, columns, inventory)
        self.assert_check_rejects("duplicate image+address in")

    def test_subset_rows_must_exist_in_superset(self):
        for key in ("srv", "rend"):
            path = self.root / f"docs/tracks/{key}/ledger.csv"
            before = path.read_bytes()
            rows, fields = client.read_table(path, progress.CONTRACT)
            rows[-1]["address"] = "0x00999999"
            write_csv(path, fields, rows)
            self.assert_check_rejects("subset rows absent")
            path.write_bytes(before)

    def test_unknown_status_in_new_ledger_and_client_bodies(self):
        path = self.root / "docs/tracks/bf2/ledger.csv"
        rows, fields = client.read_table(path, progress.CONTRACT)
        rows[0]["status"] = "new-unmapped-status"
        write_csv(path, fields, rows)
        self.assert_check_rejects("unknown status")
        rows[0]["status"] = "generated"
        rows[0]["evidence"] = "compiler"
        write_csv(path, [*fields, "evidence"], [{**r, "evidence": r.get("evidence", "")} for r in rows])
        page = progress.build_page(self.root)
        self.assertIn("Compiler-emitted (generated)", page)
        path = self.root / "docs/tracks/client/bodies.csv"
        rows, fields = client.read_table(path, client_bodies.FIELDS)
        rows[0].update(body="unknown", evidence="server-symbol")
        write_csv(path, fields, rows)
        self.assert_check_rejects("unknown status")

    def test_body_table_must_cover_client_exactly(self):
        path = self.root / "docs/tracks/client/bodies.csv"
        rows, fields = client.read_table(path, client_bodies.FIELDS)
        for changed in (rows[:-1], [*rows, rows[0]], [{**rows[0], "size": "123"}, *rows[1:]]):
            write_csv(path, fields, changed)
            self.assert_check_rejects("client bodies:")

    def test_inventory_artifacts_do_not_count_as_recovered_generated_or_open(self):
        counts = progress.body_counts([{"body": "artifact"}, {"body": "done"},
                                       {"body": "generated"}, {"body": ""}], "body")
        self.assertEqual(counts, (1, 0, 1, 0, 0, 0, 1, 1))

    def test_client_recovered_total_splits_direct_reviews_and_server_twins(self):
        ledger = self.root / "docs/tracks/client/ledger.csv"
        rows, fields = client.read_table(ledger, client.FIELDS)
        rows[3].update(kind="same", server="0x00501000")
        write_csv(ledger, fields, rows)
        path = self.root / "docs/tracks/client/bodies.csv"
        bodies, fields = client.read_table(path, client_bodies.FIELDS)
        for r, evidence in zip(bodies[1:4], ("pe-citation", "review", "server-twin")):
            r.update(body="done", evidence=evidence)
        bodies[3]["via"] = "0x00501000"
        bodies[4].update(body="chosen", evidence="review")
        write_csv(path, fields, bodies)
        page = progress.build_page(self.root)
        image = next(r for r in markdown_rows(page, "Original binary inventory") if r[0] == "BF2.exe")
        self.assertEqual(image[3], "3")
        self.assertEqual(image[11], "4 / 4")
        self.assertIn("| Direct source ties | 1 | 10 |", page)
        self.assertIn("| Recorded source reviews (review) | 1 | 10 |", page)
        self.assertIn("| server-twin | 1 | 10 |", page)
        self.assertIn("| Recovered total | 3 | 30 |", page)
        self.assertIn("a particular Linux function is not established per row", page)

    def test_client_server_twin_requires_same_kind_exact_server_and_done(self):
        path = self.root / "docs/tracks/client/bodies.csv"
        bodies, fields = client.read_table(path, client_bodies.FIELDS)
        original = bodies[0]
        for mutation in (dict(body="done", evidence="server-twin", via="0x00501000"),
                         dict(body="done", evidence="pe-citation", via="0x00501000")):
            bodies[0] = dict(original, **mutation)
            write_csv(path, fields, bodies)
            self.assert_check_rejects("client bodies:")
        ledger = self.root / "docs/tracks/client/ledger.csv"
        rows, columns = client.read_table(ledger, client.FIELDS)
        rows[0].update(kind="same", server="0x00501000")
        write_csv(ledger, columns, rows)
        for mutation in (dict(body="stop"), dict(via=""), dict(via="0x00502000"),
                         dict(file="Code/BF2/F.cpp"), dict(near="Code/BF2/F.cpp")):
            bodies[0] = dict(original, body="done", evidence="server-twin", via="0x00501000")
            bodies[0].update(mutation)
            write_csv(path, fields, bodies)
            self.assert_check_rejects("invalid server-twin")

    def test_editor_is_printed_as_not_measured(self):
        self.assertEqual(self.cli().returncode, 0)
        result = self.cli("--check")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("not measured: BF2Editor.exe", result.stdout)

    def test_new_twin_routes_require_the_matching_proof_and_remain_separate(self):
        ledger = self.root / 'docs/tracks/client/ledger.csv'
        rows, columns = client.read_table(ledger, client.FIELDS)
        rows[0].update(kind='minor', status='todo', server='0x00501000')
        write_csv(ledger, columns, rows)
        path = self.root / 'docs/tracks/client/bodies.csv'
        bodies, fields = client.read_table(path, client_bodies.FIELDS)
        bodies[0].update(body='done', evidence='compiler-variant-twin', via='0x00501000')
        write_csv(path, fields, bodies)
        with self.assertRaisesRegex(ValueError, 'missing twin-route proof'):
            progress.load_bodies(self.root, rows)
        proof_path = self.root / 'docs/tracks/client/twin-routes.csv'
        proof = dict(address=bodies[0]['address'], server='0x00501000', size=bodies[0]['size'],
                     route='compiler-variant-twin', basis='compiler-variant-twin')
        write_csv(proof_path, list(proof), [proof])
        progress.load_bodies(self.root, rows)
        page = progress.build_page(self.root)
        self.assertIn('| compiler-variant-twin | 1 | 10 |', page)
        self.assertIn('| Direct source ties | 0 | 0 |', page)
        bodies[0]['evidence'] = 'server-twin'
        write_csv(path, fields, bodies)
        with self.assertRaisesRegex(ValueError, 'missing twin-route proof'):
            progress.load_bodies(self.root, rows)
        proof.update(route='server-twin', basis='flow')
        write_csv(proof_path, list(proof), [proof])
        progress.load_bodies(self.root, rows)


if __name__ == "__main__":
    unittest.main()
