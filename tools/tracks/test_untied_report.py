#!/usr/bin/env python3
"""Synthetic run evidence does not classify bodies or assume contiguous ranges."""
import csv
from pathlib import Path
import tempfile
import unittest

import untied_report as report


class UntiedReport(unittest.TestCase):
    def test_import_thunk_literals_and_unowned_instruction_abstention(self):
        class PE:
            imports = {0x3000: "fixture.dll!read"}
            def section(self, a):
                return ".rdata" if a == 0x4000 else ".text"
            def cstr(self, a, limit):
                return "fixture literal"
        rows = [dict(address="0x00001000", size="20", body="", kind="unmatched"),
                dict(address="0x00001020", size="5", body="done", kind="same"),
                dict(address="0x00001030", size="10", body="", kind="same")]
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "instructions.tsv"
            with path.open("w", newline="") as f:
                w = csv.writer(f, delimiter="\t")
                w.writerow(("address", "function", "mnemonic", "operands"))
                w.writerows((("0x2000", "0x2000", "JMP", "dword ptr [0x3000]"),
                             ("0x1000", "0x1000", "CALL", "0x2000"),
                             ("0x1005", "0x1000", "PUSH", "0x4000"),
                             ("0x100a", "", "PUSH", "0x4000")))
            a = report.inspect(rows, PE(), path)
            self.assertEqual(a, report.inspect(rows, PE(), path))
        self.assertEqual(a[0]["imports"], [("fixture.dll!read", 1)])
        self.assertEqual(a[0]["strings"], [("fixture literal", 1)])
        self.assertEqual((a[0]["functions"], a[0]["bytes"]), (1, 20))
        self.assertEqual(rows[0]["body"], "")


if __name__ == "__main__":
    unittest.main()
