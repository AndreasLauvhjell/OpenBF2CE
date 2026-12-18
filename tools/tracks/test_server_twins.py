"""Synthetic byte-comparison contracts; no retail images or engine execution."""
import os
from pathlib import Path
import struct
import subprocess
import unittest
from unittest import mock

import server_twins as twins


class Image:
    def __init__(self, base, data, relocations=()):
        self.base, self.data = base, data
        self.relocations = sorted(relocations)

    def off(self, address):
        return address - self.base if self.base <= address < self.base + len(self.data) else None

    def section(self, address):
        return ".text" if self.off(address) is not None else None


class ServerTwins(unittest.TestCase):
    def compare(self, a, b, left=None, right=None, size=None):
        pa, ia = a
        pb, ib = b
        row = dict(address=hex(pa.base), server=hex(pb.base), size=str(len(pa.data) if size is None else size))
        return twins.compare(row, pa, pb, left or {pa.base: [(pa.base, len(pa.data))]},
                             right or {pb.base: [(pb.base, len(pb.data))]}, ia, ib)

    def test_relocated_words_match_but_masks_opcodes_and_constants_must_agree(self):
        a = Image(0x1000, b"\xa1\x00\x30\x00\x00\xc3", [0x1001])
        b = Image(0x2000, b"\xa1\x00\x40\x00\x00\xc3", [0x2001])
        def pair(p):
            return p, {p.base: p.data[:5], p.base + 5: p.data[5:]}
        self.assertEqual(self.compare(pair(a), pair(b)), "")
        b.relocations = []
        self.assertEqual(self.compare(pair(a), pair(b)), "masked bytes or masks differ")
        b.relocations = [0x2001]
        b.data = b"\xa3" + b.data[1:]
        self.assertEqual(self.compare(pair(a), pair(b)), "masked bytes or masks differ")
        # An ordinary scalar immediate is not an address just because it looks large.
        a = Image(0x1000, b"\xb8\x00\x30\x00\x00\xc3")
        b = Image(0x2000, b"\xb8\x00\x40\x00\x00\xc3")
        self.assertEqual(self.compare(pair(a), pair(b)), "masked bytes or masks differ")

    def test_relative_external_calls_masked_internal_control_flow_preserved(self):
        def call(base, displacement):
            raw = b"\xe8" + struct.pack("<i", displacement)
            return Image(base, raw + b"\xc3"), {base: raw, base + 5: b"\xc3"}
        self.assertEqual(self.compare(call(0x1000, 100), call(0x2000, 500)), "")
        self.assertEqual(self.compare(call(0x1000, -5), call(0x2000, 0)), "masked bytes or masks differ")
        self.assertEqual(self.compare(call(0x1000, -5), call(0x2000, 500)), "masked bytes or masks differ")
        for raw, expected in ((b"\xe9\0\0\0\0", (1, 4)), (b"\xeb\0", (1, 1)),
                              (b"\x74\0", (1, 1)), (b"\x0f\x84\0\0\0\0", (2, 4)),
                              (b"\xb8\0\0\0\0", None)):
            self.assertEqual(twins.relative_operand(raw), expected)

    def test_no_empty_prefix_or_next_entry_proof(self):
        a, b = Image(0x1000, b"\xc3"), Image(0x2000, b"\xc3\x90")
        self.assertEqual(self.compare((a, {0x1000: b"\xc3"}), (b, {0x2000: b"\xc3", 0x2001: b"\x90"})),
                         "different function extents")
        b.data = b"\xc3"
        pair = (b, {0x2000: b"\xc3"})
        self.assertEqual(self.compare((a, {}), pair), "incomplete disassembly")
        self.assertEqual(self.compare((a, {0x1000: b"\x90"}), pair), "incomplete disassembly")
        self.assertEqual(self.compare((a, {0x1000: b"\xc3"}), pair, size=0), "client size/ranges mismatch")
        self.assertEqual(self.compare((a, {0x1000: b"\xc3"}), pair, size=2), "client size/ranges mismatch")
        with self.assertRaisesRegex(ValueError, "missing entry range"):
            twins.signature(a, 0x1000, [], {})
        with self.assertRaisesRegex(ValueError, "partial relocation"):
            twins.signature(Image(0x1000, b"\xc3", [0x1000]), 0x1000, [(0x1000, 1)], {0x1000: b"\xc3"})

    def test_noncontiguous_ranges_keep_relative_shape_and_all_bytes(self):
        a = Image(0x1000, b"\xc3\0\0\0\xc3")
        b = Image(0x2000, b"\xc3\0\0\0\xc3")
        ia, ib = {0x1000: b"\xc3", 0x1004: b"\xc3"}, {0x2000: b"\xc3", 0x2004: b"\xc3"}
        left, right = {0x1000: [(0x1000, 1), (0x1004, 1)]}, {0x2000: [(0x2000, 1), (0x2004, 1)]}
        self.assertEqual(self.compare((a, ia), (b, ib), left, right, 2), "")
        right[0x2000][1] = (0x2003, 1)
        self.assertEqual(self.compare((a, ia), (b, ib), left, right, 2), "different function extents")

    def test_objdump_bytes_are_read_and_failed_decode_is_visible(self):
        listing = """
00401000 <.text>:
  401000: a1 98 fc 9f 00               mov eax, dword ptr [0x9ffc98]
  401005: c7 05 90 fc 9f 00 00 00 00 00 mov dword ptr [0x9ffc90], 0x0
  40100f: c3                           ret
"""
        with mock.patch.object(twins.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, listing)):
            self.assertEqual(twins.disassembly(Path("fixture.exe")),
                             {0x401000: bytes.fromhex("a1 98 fc 9f 00"),
                              0x401005: bytes.fromhex("c7 05 90 fc 9f 00 00 00 00 00"), 0x40100f: b"\xc3"})
        with mock.patch.object(twins.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, "")):
            with self.assertRaisesRegex(ValueError, "no instruction bytes"):
                twins.disassembly(Path("fixture.exe"))

    def test_verification_requires_explicit_inputs_and_checks_export_identity_first(self):
        with mock.patch.dict(os.environ, {}, clear=True):
            with self.assertRaisesRegex(ValueError, "BF2_RETAIL_GAME_DIR"):
                twins.verify(Path("fixture"), [])
        with mock.patch.dict(os.environ, {"BF2_RETAIL_GAME_DIR": "fixture-game"}), \
                mock.patch.object(twins.effects, "verify_image", side_effect=ValueError("image/export identity mismatch")), \
                mock.patch.object(twins, "disassembly") as disassembly:
            with self.assertRaisesRegex(ValueError, "identity mismatch"):
                twins.verify(Path("fixture"), [])
            disassembly.assert_not_called()


if __name__ == "__main__":
    unittest.main()
