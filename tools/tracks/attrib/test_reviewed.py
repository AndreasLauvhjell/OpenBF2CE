"""Classification evidence must fail closed on wrong images, calls and instruction gaps."""
import csv
import hashlib
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import import_bodies as audit
import reviewed


BASE = 0x10001000
GLOBAL = 0x10010000


class Image:
    def __init__(self, data=b"\x90" * 256, imports=None):
        self.data = data
        self._imports = imports or {}

    def off(self, address):
        return address - BASE if BASE <= address < BASE + len(self.data) else None

    def in_sec(self, address, section):
        return (section == ".text" and self.off(address) is not None or
                section == ".data" and GLOBAL <= address < GLOBAL + 256)

    def imports(self):
        return self._imports

    def cstr(self, address):
        return None

    def u32(self, address):
        return None


class ImportEvidence(unittest.TestCase):
    def safety(self, ins, image=None, candidates=(), elements=()):
        decoded = {a: (b"\x90", m, o) for a, m, o in ins}
        pe = image or Image()
        return audit.safety(ins, "uninitialized", pe, decoded, pe.imports(), set(candidates), set(elements), set())

    def test_static_reads_writes_and_literals_are_rejected(self):
        for operand in ("eax, dword ptr [0x10010000]", "dword ptr [0x10010000], eax", "ecx, 0x10010000"):
            with self.subTest(operand=operand):
                why, _ = self.safety([(BASE, "mov", operand), (BASE + 1, "ret", "")])
                self.assertTrue(any("static image reference" in s for s in why))

    def test_unknown_direct_indirect_and_virtual_calls_are_rejected(self):
        for target in ("0x10001080", "edi", "dword ptr [eax + 0x4]", "dword ptr [0x10010004]"):
            with self.subTest(target=target):
                why, _ = self.safety([(BASE, "call", target), (BASE + 1, "ret", "")])
                self.assertTrue(any("unknown call" in s for s in why))

    def test_only_allowlisted_runtime_imports_qualify(self):
        for name, accepted in (("msvcr71.dll!memmove", True), ("msvcr71.dll!fopen", False),
                               ("kernel32.dll!Sleep", False), ("memory.dll!?bf_malloc@memory@@YAPAXI@Z", True)):
            with self.subTest(name=name):
                pe = Image(imports={GLOBAL: name})
                why, _ = self.safety([(BASE, "call", "dword ptr [0x10010000]"), (BASE + 1, "ret", "")], pe)
                self.assertEqual(not why, accepted)

    def test_import_register_definition_must_dominate_call(self):
        pe = Image(imports={GLOBAL: "msvcr71.dll!memmove"})
        ins = [(BASE, "je", hex(BASE + 2)), (BASE + 1, "mov", "edi, dword ptr [0x10010000]"),
               (BASE + 2, "call", "edi"), (BASE + 3, "ret", "")]
        self.assertTrue(self.safety(ins, pe)[0])
        self.assertFalse(self.safety(ins[1:], pe)[0])

    def test_partial_register_write_kills_cached_import(self):
        pe = Image(imports={GLOBAL: "msvcr71.dll!memmove"})
        ins = [(BASE, "mov", "ebx, dword ptr [0x10010000]"), (BASE + 1, "mov", "bl, 0x0"),
               (BASE + 2, "call", "ebx"), (BASE + 3, "ret", "")]
        self.assertTrue(self.safety(ins, pe)[0])

    def test_known_element_constructor_is_permitted_but_not_invented(self):
        ins = [(BASE, "call", hex(BASE + 32)), (BASE + 1, "ret", "")]
        self.assertTrue(self.safety(ins)[0])
        self.assertFalse(self.safety(ins, elements={BASE + 32})[0])

    def test_rejected_callee_poisoning_is_transitive(self):
        def check(unsafe):
            decoded = {BASE: (b"\x90", "mov", "eax, dword ptr [ecx]"),
                       BASE + 1: (b"\x90", "call", hex(BASE + 16)), BASE + 2: (b"\x90", "ret", ""),
                       BASE + 16: (b"\x90", "mov", "eax, dword ptr [0x10010000]" if unsafe else "dword ptr [ecx], eax"),
                       BASE + 17: (b"\x90", "ret", "")}
            decisions = [dict(address=hex(BASE), size=3, kind="library", class_and_member="std uninitialized-copy forwarding adapter"),
                         dict(address=hex(BASE + 16), size=2, kind="library", class_and_member="std::allocator<POD>::construct")]
            return audit.audit(decisions, {BASE: dict(size=3), BASE + 16: dict(size=2)},
                {BASE: [BASE, BASE + 1, BASE + 2], BASE + 16: [BASE + 16, BASE + 17]}, decoded, Image())
        self.assertEqual(len(check(False)[0]), 2)
        passed, rejected = check(True)
        self.assertFalse(passed)
        self.assertIn("unverified helper callees", rejected[BASE])

    def test_fallthrough_gaps_are_decoded_instead_of_ignored(self):
        decoded = {BASE: (b"\x90", "call", "0x10001080"), BASE + 1: (b"\x90", "add", "esp, 0x4"),
                   BASE + 2: (b"\x90", "ret", "")}
        self.assertEqual(audit.expanded_sites(BASE, [BASE, BASE + 2], decoded, [BASE, BASE + 16], {}),
                         [BASE, BASE + 1, BASE + 2])
        del decoded[BASE + 1]
        with self.assertRaisesRegex(ValueError, "boundary absent"):
            audit.expanded_sites(BASE, [BASE, BASE + 2], decoded, [BASE, BASE + 16], {})

    def test_fallthrough_cannot_cross_another_entry_or_padding(self):
        decoded = {BASE: (b"\x90", "mov", "eax, ecx"), BASE + 1: (b"\xcc", "int3", "")}
        with self.assertRaisesRegex(ValueError, "boundary"):
            audit.expanded_sites(BASE, [BASE], decoded, [BASE, BASE + 1], {})
        with self.assertRaisesRegex(ValueError, "padding"):
            audit.expanded_sites(BASE, [BASE], decoded, [BASE, BASE + 2], {})

    def test_instruction_bytes_and_exported_ranges_are_checked(self):
        decoded = {BASE: (b"\x90", "nop", ""), BASE + 2: (b"\x90", "ret", "")}
        spans, _ = audit.ranges_for([BASE, BASE + 2], decoded, Image())
        self.assertEqual(spans, [(BASE, 1), (BASE + 2, 1)])
        with self.assertRaisesRegex(ValueError, "bytes disagree"):
            audit.ranges_for([BASE], decoded, Image(b"\xcc"))
        with self.assertRaisesRegex(ValueError, "overlapping"):
            audit.ranges_for([BASE, BASE], decoded, Image())

    def test_family_name_alone_does_not_qualify(self):
        for name in ("uninitialized", "tree", "vector", "scalar-delete", "member-copy", "allocator"):
            self.assertTrue(audit.structure(name, [(BASE, "ret", "")]))
        body = [(BASE, "mov", "dword ptr [ecx], eax"), (BASE + 1, "jne", hex(BASE)), (BASE + 2, "ret", "")]
        self.assertTrue(audit.structure("member-copy", body))

    def test_fixed_sample_covers_families_and_is_order_independent(self):
        rows = [dict(address=hex(BASE + n), kind="library", family=str(n % 10)) for n in range(200)]
        first = audit.sample_rows(rows)
        self.assertEqual(first, audit.sample_rows(list(reversed(rows))))
        self.assertEqual(len(first), 40)
        self.assertEqual({r["family"] for r in first}, {str(n) for n in range(10)})
        self.assertEqual({(int(r["address"], 16) - BASE) // 50 for r in first}, {0, 1, 2, 3})

    def test_raw_disassembly_does_not_treat_data_or_symbols_as_instructions(self):
        listing = "10001000 <.text>:\n10001000: 55 push ebp\n10001001: c3 ret\nnot an instruction"
        self.assertEqual(set(audit.disassembly(listing)), {BASE, BASE + 1})


class BoundTable(unittest.TestCase):
    def setUp(self):
        self.pe = Image(b"\x90\xc3")
        self.digest = hashlib.sha256(self.pe.data).hexdigest()
        self.table = {BASE: dict(address=hex(BASE), size="2", kind="library", family="copy-fill",
                               body_sha256=self.digest, ranges=[(BASE, 2)])}

    def classify(self):
        return reviewed.classifications(self.pe, {BASE: dict(size=2)}, self.table)

    def test_other_image_cannot_receive_a_classification(self):
        self.assertEqual(self.classify(), {})

    def test_image_size_and_body_hash_are_all_binding(self):
        with patch.object(reviewed, "IMAGE_SHA256", self.digest):
            self.assertEqual(self.classify()[BASE]["classification"], "stl")
            self.table[BASE]["size"] = "3"
            with self.assertRaisesRegex(ValueError, "size mismatch"):
                self.classify()
            self.table[BASE]["size"] = "2"
            self.table[BASE]["body_sha256"] = "0" * 64
            with self.assertRaisesRegex(ValueError, "byte mismatch"):
                self.classify()

    def test_duplicate_addresses_and_wrong_range_sums_are_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "table.csv"
            row = dict(self.table[BASE], ranges="10001000:2")
            for entries in ([row, row], [dict(row, ranges="10001000:1")]):
                with path.open("w", newline="") as stream:
                    writer = csv.DictWriter(stream, reviewed.FIELDS)
                    writer.writeheader()
                    writer.writerows(entries)
                with self.assertRaises(ValueError):
                    reviewed.read_table(path)

    def test_committed_table_is_unique_and_well_formed(self):
        self.assertTrue(reviewed.read_table())


if __name__ == "__main__":
    unittest.main()
