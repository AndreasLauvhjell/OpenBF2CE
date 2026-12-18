"""Portable input configuration; all paths and missing-input checks are synthetic."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import input_paths as paths
import client_ledger as client


class InputPaths(unittest.TestCase):
    def test_explicit_path_wins_and_environment_directory_gets_image_suffix(self):
        with patch.dict(os.environ, {"BF2_RETAIL_GAME_DIR": "/fixture/windows"}, clear=True):
            self.assertEqual(paths.input_path(None, "BF2_RETAIL_GAME_DIR", "BF2.exe"),
                             Path("/fixture/windows/BF2.exe"))
            self.assertEqual(paths.input_path("/explicit/client.exe", "BF2_RETAIL_GAME_DIR", "BF2.exe"),
                             Path("/explicit/client.exe"))

    def test_missing_configuration_is_lazy_and_actionable(self):
        with patch.dict(os.environ, {}, clear=True):
            self.assertEqual(paths.input_path("image.exe", "BF2_RETAIL_GAME_DIR"), Path("image.exe"))
            with self.assertRaisesRegex(ValueError, "set BF2_RETAIL_GAME_DIR"):
                paths.input_path(None, "BF2_RETAIL_GAME_DIR")

    def test_linux_directory_appends_only_the_shipped_binary_suffix(self):
        with patch.dict(os.environ, {"BF2_LINUX_SERVER_DIR": "/fixture/linux"}, clear=True):
            parser = argparse.ArgumentParser()
            args = argparse.Namespace(binary=None)
            paths.require_input(parser, args, "--binary", "BF2_LINUX_SERVER_DIR", "bin", "ia-32", "bf2")
            self.assertEqual(args.binary, Path("/fixture/linux/bin/ia-32/bf2"))

    def test_commands_fail_before_reading_inputs_without_configuration(self):
        commands = [("name_map.py", [], "BF2_LINUX_SERVER_DIR"),
                    ("layout_map.py", [], "BF2_LINUX_SERVER_DIR"),
                    ("class_registry.py", [], "BF2_LINUX_SERVER_DIR"),
                    ("client_classify.py", [], "BF2_RETAIL_GAME_DIR"),
                    ("console_bindings.py", [], "BF2_RETAIL_GAME_DIR"),
                    ("untied_report.py", [], "BF2_RETAIL_GAME_DIR"),
                    ("pe_evidence.py", ["words", "0x1000"], "BF2_RETAIL_GAME_DIR"),
                    ("attrib/extract.py", [], "BF2_RETAIL_GAME_DIR"),
                    ("attrib/classify.py", [], "BF2_RETAIL_GAME_DIR")]
        env = {k: v for k, v in os.environ.items()
               if k not in {"BF2_LINUX_SERVER_DIR", "BF2_RETAIL_GAME_DIR", "BF2_WIN_GAME_DIR", "REND_GAME_DIR"}}
        for tool, args, variable in commands:
            with self.subTest(tool=tool):
                result = subprocess.run([sys.executable, str(Path(__file__).parent / tool), *args],
                                        env=env, capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(variable, result.stderr)
                self.assertNotIn("Traceback", result.stderr)

    def test_body_generator_reports_its_inherited_image_requirement(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for track, fields in (("client", client.FIELDS), ("bf2", ("symbol", "status", "file")),
                                  ("rend", ("image", "address"))):
                folder = root / "docs/tracks" / track
                folder.mkdir(parents=True)
                (folder / "ledger.csv").write_text(",".join(fields) + "\n")
            export = root / "out/name-map/exports/BF2exe"
            export.mkdir(parents=True)
            (export / "effects-ranges.tsv").touch()
            env = {k: v for k, v in os.environ.items() if k != "BF2_RETAIL_GAME_DIR"}
            result = subprocess.run([sys.executable, str(Path(__file__).with_name("client_bodies.py")),
                                     "--root", str(root)], env=env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn("set BF2_RETAIL_GAME_DIR", result.stderr)
            self.assertNotIn("Traceback", result.stderr)


if __name__ == "__main__":
    unittest.main()
