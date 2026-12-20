"""Exact synthetic compiler/library evidence, without retail inputs."""
import collections
import csv
import hashlib
import os
import struct
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import client_classify as e


def ins(mn, *ops, address=1):
    return e.console.Insn(address, mn, ops)


class Image:
    imports = {100: "runtime!__CxxFrameHandler", 104: "runtime!??3@delete"}
    safe_seh = {10: 900}
    def section(self, a):
        return ".rdata" if a >= 1000 else ".text"
    def dword(self, a):
        return {1000: 0x19930520, 1004: 1, 1008: 1100, 1104: 20}.get(a)


class ClientClassify(unittest.TestCase):
    def test_reviewed_shared_body_requires_fragments_and_complete_bytes(self):
        class Bytes:
            data = b'abcd'
            def off(self, address):
                return 0 if address == 16 else None
        metadata = {8: {'size': '2'}}
        ranges = {8: [(16, 2)]}
        with patch.object(e, 'REVIEWED_SHA256', hashlib.sha256(Bytes.data).hexdigest()), \
             patch.object(e, 'REVIEWED_BODIES', {16: (4, 'library', 'complete helper')}), \
             patch.object(e, 'REVIEWED_SHARED_BODIES', {16: (8, ((16, 2),), b'abcd')}), \
             patch.object(e, 'REVIEWED_VENDOR_BODIES', {}), \
             patch.object(e, 'REVIEWED_GAMESPY_BODIES', {}):
            self.assertIn(16, e.reviewed_evidence(Bytes(), metadata, ranges)[1])
            with self.assertRaisesRegex(ValueError, 'shared body mismatch'):
                e.reviewed_evidence(Bytes(), metadata, {8: [(16, 3)]})
            self.assertEqual(e.reviewed_evidence(Bytes(), {}, ranges), ({}, {}))
            with patch.object(e, 'REVIEWED_SHARED_BODIES', {16: (8, ((16, 2),), b'abce')}):
                with self.assertRaisesRegex(ValueError, 'shared body mismatch'):
                    e.reviewed_evidence(Bytes(), metadata, ranges)

    def test_shared_sdk_tail_requires_exact_bytes_and_exported_owner(self):
        class Bytes:
            data = b'\xff\x61\x2c'
            def off(self, address):
                return 0 if address == 0x58dd00 else None
        evidence = {0x58dd00: (3, 'gvGetDeviceVolume shared callback tail')}
        metadata = {0x451070: {'size': '16'}}
        ranges = {0x451070: [(0x451070, 13), (0x58dd00, 3)]}
        with patch.object(e, 'REVIEWED_SHA256', hashlib.sha256(Bytes.data).hexdigest()), \
             patch.object(e, 'REVIEWED_BODIES', {}), \
             patch.object(e, 'REVIEWED_VENDOR_BODIES', {}), \
             patch.object(e, 'REVIEWED_GAMESPY_BODIES', evidence):
            generated, libraries = e.reviewed_evidence(Bytes(), metadata, ranges)
            self.assertFalse(generated)
            self.assertEqual(libraries[0x58dd00][0][0], 'GameSpy')
            # A shared-range owner may itself be a reviewed short entry whose
            # metadata size includes its independently called tail.
            with patch.object(e, 'REVIEWED_SHARED_GAME_SPY', {0x58dd00: (0x58dd00, Bytes.data)}):
                own = {0x58dd00: {'size': '16'}}
                own_ranges = {0x58dd00: [(0x58dd00, 3), (0x451070, 13)]}
                self.assertIn(0x58dd00, e.reviewed_evidence(Bytes(), own, own_ranges)[1])
                with self.assertRaisesRegex(ValueError, 'shared GameSpy tail mismatch'):
                    e.reviewed_evidence(Bytes(), own, {0x58dd00: [(0x58dd00, 16)]})
            with self.assertRaisesRegex(ValueError, 'shared GameSpy tail mismatch'):
                e.reviewed_evidence(Bytes(), metadata, {0x451070: [(0x58dd00, 2)]})
            with self.assertRaisesRegex(ValueError, 'shared GameSpy tail mismatch'):
                e.reviewed_evidence(Bytes(), {0x451070: {'size': '13'}}, ranges)
            self.assertEqual(e.reviewed_evidence(Bytes(), {}, ranges), ({}, {}))
        Bytes.data = b'\xff\x61\x28'
        with patch.object(e, 'REVIEWED_SHA256', hashlib.sha256(Bytes.data).hexdigest()), \
             patch.object(e, 'REVIEWED_BODIES', {}), \
             patch.object(e, 'REVIEWED_VENDOR_BODIES', {}), \
             patch.object(e, 'REVIEWED_GAMESPY_BODIES', evidence):
            with self.assertRaisesRegex(ValueError, 'shared GameSpy tail mismatch'):
                e.reviewed_evidence(Bytes(), metadata, ranges)

    def test_non_entries_require_exact_ledger_key_image_container_and_bytes(self):
        class Bytes:
            data = b"table bytes and function bytes"
            def off(self, address):
                return address - 16 if 16 <= address < 16 + len(self.data) else None
        pe = Bytes()
        digest = hashlib.sha256(pe.data[:11]).hexdigest()
        spec = {17: (99, 16, 27, digest, "inside table fixture")}
        ledger = [{"address": "0x00000011", "size": "99"},
                  {"address": "0x00000012", "size": "99"}]
        with patch.object(e, "REVIEWED_SHA256", hashlib.sha256(pe.data).hexdigest()), \
                patch.object(e, "REVIEWED_NON_ENTRIES", spec):
            rows = e.non_entries(pe, ledger)
            self.assertEqual([(r["address"], r["body"], r["evidence"]) for r in rows],
                             [("0x00000011", "artifact", "reviewed-non-entry")])
            self.assertIn(digest, rows[0]["via"])
            self.assertEqual(e.non_entries(pe, ledger[1:]), [])
            with self.assertRaisesRegex(ValueError, "size/container mismatch"):
                e.non_entries(pe, [{"address": "0x00000011", "size": "98"}])
            for start, end, changed in ((18, 27, digest), (16, 28, digest),
                                        (16, 27, "0" * 64), (16, 100, digest)):
                with patch.object(e, "REVIEWED_NON_ENTRIES", {17: (99, start, end, changed, "fixture")}):
                    with self.assertRaises(ValueError):
                        e.non_entries(pe, ledger)
            pe.data += b"changed"
            self.assertEqual(e.non_entries(pe, ledger), [])

    @unittest.skipUnless(os.environ.get("BF2_RETAIL_GAME_DIR"), "retail input not configured")
    def test_non_entries_match_original_bytes_and_imported_ledger(self):
        root = Path(__file__).resolve().parents[2]
        pe = e.Image(Path(os.environ["BF2_RETAIL_GAME_DIR"]) / "BF2.exe")
        rows = e.non_entries(pe, e.client.load_ledger(root / "docs/tracks/client/ledger.csv"))
        self.assertEqual({int(r["address"], 16) for r in rows}, set(e.REVIEWED_NON_ENTRIES))

    def test_reviewed_entries_require_exact_image_and_individual_address(self):
        class Bytes:
            data = b"synthetic image"
        table = {16: (8, "library", "vector fixture"),
                 32: (4, "generated", "implicit copy fixture")}
        metadata = {a: {"size": str(n)} for a, n in ((16, 8), (24, 8), (32, 4))}
        ranges = {16: [(16, 4), (24, 4)], 24: [(24, 8)], 32: [(32, 4)]}
        with patch.object(e, "REVIEWED_BODIES", table), patch.object(
                e, "REVIEWED_SHA256", hashlib.sha256(Bytes.data).hexdigest()):
            generated, libraries = e.reviewed_evidence(Bytes(), metadata, ranges)
            self.assertEqual(set(generated), {32})
            self.assertEqual(set(libraries), {16})  # A neighbouring address is insufficient.
            self.assertEqual(libraries[16][0][:2], ("stl", "reviewed-body"))
            self.assertEqual(next(iter(generated[32]))[0], "reviewed-generated")
            self.assertEqual(e.reviewed_evidence(Bytes(), {}, ranges), ({}, {}))
            Bytes.data += b"changed"
            self.assertEqual(e.reviewed_evidence(Bytes(), metadata, ranges), ({}, {}))

    def test_reviewed_entries_reject_changed_size_ranges_and_status(self):
        class Bytes:
            data = b"synthetic image"
        with patch.object(e, "REVIEWED_SHA256", hashlib.sha256(Bytes.data).hexdigest()), \
                patch.object(e, "REVIEWED_BODIES", {16: (8, "library", "fixture")}):
            for size, ranges in ((7, [(16, 8)]), (8, [(16, 7)]), (8, [])):
                with self.assertRaisesRegex(ValueError, "size/ranges mismatch"):
                    e.reviewed_evidence(Bytes(), {16: {"size": str(size)}}, {16: ranges})
            with patch.object(e, "REVIEWED_BODIES", {16: (8, "unknown", "fixture")}):
                with self.assertRaisesRegex(ValueError, "invalid reviewed body status"):
                    e.reviewed_evidence(Bytes(), {16: {"size": "8"}}, {16: [(16, 8)]})

    def test_reviewed_gamespy_entries_require_hash_address_size_and_ranges(self):
        class Bytes:
            data = b"synthetic GameSpy image"
        metadata = {16: {"size": "8"}, 24: {"size": "8"}}
        ranges = {16: [(16, 8)], 24: [(24, 8)]}
        with patch.object(e, "REVIEWED_BODIES", {}), \
                patch.object(e, "REVIEWED_GAMESPY_BODIES", {16: (8, "SDK fixture")}), \
                patch.object(e, "REVIEWED_SHA256", hashlib.sha256(Bytes.data).hexdigest()):
            generated, libraries = e.reviewed_evidence(Bytes(), metadata, ranges)
            self.assertFalse(generated)
            self.assertEqual(set(libraries), {16})
            self.assertEqual(libraries[16][0][:2], ("GameSpy", "reviewed-body"))
            self.assertEqual(e.reviewed_evidence(Bytes(), {}, ranges), ({}, {}))
            for size, body in ((7, [(16, 8)]), (8, [(16, 7)]), (8, [])):
                with self.assertRaisesRegex(ValueError, "GameSpy body size/ranges mismatch"):
                    e.reviewed_evidence(Bytes(), {16: {"size": str(size)}}, {16: body})
            Bytes.data += b"changed"
            self.assertEqual(e.reviewed_evidence(Bytes(), metadata, ranges), ({}, {}))

    def test_vendor_entries_preserve_library_and_reject_stale_or_invalid_evidence(self):
        class Bytes:
            data = b"synthetic vendor image"
        metadata, ranges = {16: {"size": "8"}}, {16: [(16, 8)]}
        with patch.object(e, "REVIEWED_SHA256", hashlib.sha256(Bytes.data).hexdigest()), \
                patch.object(e, "REVIEWED_VENDOR_BODIES", {16: (8, "Speex", "codec dispatch")}):
            generated, libraries = e.reviewed_evidence(Bytes(), metadata, ranges)
            self.assertFalse(generated)
            self.assertEqual(libraries[16][0][:2], ("Speex", "reviewed-body"))
            self.assertEqual(e.reviewed_evidence(Bytes(), {}, ranges), ({}, {}))
            with self.assertRaisesRegex(ValueError, "vendor body size/ranges mismatch"):
                e.reviewed_evidence(Bytes(), metadata, {16: [(16, 7)]})
            with patch.object(e, "REVIEWED_VENDOR_BODIES", {16: (8, "unknown", "fixture")}):
                with self.assertRaisesRegex(ValueError, "invalid vendor library"):
                    e.reviewed_evidence(Bytes(), metadata, ranges)
            Bytes.data += b"changed"
            self.assertEqual(e.reviewed_evidence(Bytes(), metadata, ranges), ({}, {}))

    @unittest.skipUnless(os.environ.get("BF2_RETAIL_GAME_DIR"), "retail input not configured")
    def test_reviewed_retail_table_matches_exported_sizes_and_image(self):
        root = Path(__file__).resolve().parents[2]
        export = root / "out/name-map/exports/BF2exe"
        if not (export / "effects-ranges.tsv").exists():
            self.skipTest("primary effects exports unavailable")
        pe = e.Image(Path(os.environ["BF2_RETAIL_GAME_DIR"]) / "BF2.exe")
        self.assertEqual(hashlib.sha256(pe.data).hexdigest(), e.REVIEWED_SHA256)
        metadata = {int(r["entry"], 16): r for r in e.rows(export / "functions.tsv")}
        generated, libraries = e.reviewed_evidence(
            pe, metadata, e.body_ranges(export / "effects-ranges.tsv"))
        self.assertEqual(set(generated) | set(libraries),
                         set(e.REVIEWED_BODIES) | set(e.REVIEWED_GAMESPY_BODIES) | set(e.REVIEWED_VENDOR_BODIES))
        for address, (_, library, _) in e.REVIEWED_VENDOR_BODIES.items():
            self.assertEqual(libraries[address][0][0], library)
        self.assertTrue({0x00672CB0, 0x00676570, 0x0068B390, 0x0068BC20,
                         0x0068C100}.issubset(libraries))
        for address in e.REVIEWED_GAMESPY_BODIES:
            self.assertEqual(libraries[address][0][0], "GameSpy")
        self.assertTrue({0x00690D39, 0x006AE4C0, 0x006BD1A0,
                         0x006BDBC0}.issubset(libraries))
        self.assertIn(0x006BD370, generated)
        # Interior case labels, authored functions, SDKs without proved provenance,
        # and protection wrappers cannot be admitted from this batch's neighbours.
        self.assertTrue({0x00673A77, 0x00680150, 0x0068C260, 0x0068CF71,
                         0x0069431A, 0x006BC210, 0x006BC22B,
                         0x006BD760}.isdisjoint(set(generated) | set(libraries)))
        self.assertTrue({0x004ABA60, 0x004ACD90, 0x004B7030}.issubset(libraries))
        self.assertTrue({0x004AC0D0, 0x004B0AC0, 0x004B1840}.issubset(generated))
        # The adjacent handwritten browser methods and the unimplemented row ctor
        # must never be classified merely because of their position in the image.
        self.assertTrue({0x004825C0, 0x00482BF0, 0x00486830, 0x0048D100,
                         0x00491800, 0x004932C0, 0x004A4C60, 0x004A7520, 0x004A7570,
                         0x004A9440, 0x004ABA00, 0x004ABD40, 0x004AC360, 0x004AD9B0,
                         0x004B1420, 0x004B3F10, 0x004B6890, 0x004B8970,
                         0x004B0C30, 0x004B1730, 0x004B89BD, 0x004B89C9,
                         0x004B8BBD, 0x004B8BCD}.isdisjoint(
            set(generated) | set(libraries)))

        self.assertTrue({0x004C29A0, 0x004EA750, 0x004F7640, 0x00509FD2}.issubset(libraries))
        self.assertTrue({0x004CC740, 0x0050B357, 0x0050BF62, 0x00522009,
                         0x00526E76, 0x00528392}.issubset(generated))
        # Do not admit handwritten bodies, unresolved overloads, protection wrappers
        # or split analysis blocks through the STL-only reviewed-library schema.
        self.assertTrue({0x004C2660, 0x004C6A30, 0x004C7770, 0x004D1C10,
                         0x004D3B90, 0x004D4EA0, 0x005268C8}.isdisjoint(
            set(generated) | set(libraries)))

        self.assertTrue({0x00536446, 0x00536523, 0x005368E0}.issubset(libraries))
        self.assertTrue({0x0052A7F8, 0x00535CC2, 0x005604C2, 0x0056B811}.issubset(generated))
        # A console caller or nearby generated hook cannot classify an unresolved
        # accessor, an authored body, a missing constructor or a split case block.
        self.assertTrue({0x0052AE12, 0x00536E97, 0x00537130, 0x005498B8,
                         0x005498EB, 0x0054CABF, 0x0055F1F0, 0x0055F21B,
                         0x00561F39, 0x00561F5A, 0x00561F8A}.isdisjoint(
            set(generated) | set(libraries)))

        self.assertTrue({0x0058DE30, 0x0058E880, 0x00592090, 0x005DD160,
                         0x005FF710}.issubset(libraries))
        self.assertTrue({0x0056B882, 0x0056D842, 0x00571357, 0x00573FC6,
                         0x005E2EA0, 0x00606950, 0x00607670}.issubset(generated))
        # Vendor provenance recorded privately does not invent an STL rule. Authored
        # bodies, unidentified accessors and interior labels remain outside this table.
        self.assertTrue({0x005771DD, 0x0057E00E, 0x0057F314,
                         0x0058DF40, 0x0058DFB9, 0x005912C0,
                         0x0059F6A0, 0x005A4BFC, 0x005AC9F0, 0x005B01C0,
                         0x005C0DF0, 0x005F2D70, 0x005F5BD0, 0x005FFD80,
                         0x00608CA0, 0x006092B0, 0x006096D0, 0x0061BEE0}.isdisjoint(
            set(generated) | set(libraries)))

        # Individually read SDK bodies, including differences from the later
        # vendored SDK, now have provenance rather than an STL-neighbour claim.
        self.assertTrue({0x0059EB30, 0x0059FC60, 0x0059FEA0,
                         0x005AF7E0}.issubset(libraries))
        self.assertTrue({0x0058DBD0, 0x0058DD00}.issubset(libraries))
        self.assertTrue({0x0065E710, 0x0065E7F0, 0x0065EF90, 0x0065F070,
                         0x0068B0D0, 0x0068BA60}.issubset(libraries))
        self.assertTrue({0x0059BF70, 0x006674E0, 0x00667500, 0x00667A40,
                         0x00668030}.issubset(libraries))
        self.assertTrue({0x005A42D0, 0x005A42E0, 0x005A4300, 0x005A4310,
                         0x005A4320, 0x005A4340, 0x005A4350, 0x005A4360,
                         0x005A4370, 0x005A4380, 0x005A4390, 0x005A43A0,
                         0x005A43B0}.issubset(libraries))
        # The interface constructor is now explicitly written, as is IKitTemplate's.
        self.assertTrue({0x0070A450, 0x00823FB0}.isdisjoint(set(generated) | set(libraries)))
        # Tail-only authored forwarders have source bodies; vendor forwarders
        # retain their independently identified SDK provenance.
        self.assertTrue({0x004013E0, 0x004C30D0, 0x00698AF0,
                         0x00737D60, 0x00737D70}.isdisjoint(set(generated) | set(libraries)))
        self.assertTrue({0x0058DC00, 0x0059BF60, 0x0059EED0, 0x0059EF10,
                         0x0059EF70, 0x0059F840, 0x00668020}.issubset(libraries))
        self.assertTrue({0x0042FE20, 0x0043002E, 0x00410BB3, 0x007100A6}.issubset(libraries))
        self.assertTrue({0x007D3960, 0x0068F7F8, 0x006A4270}.issubset(generated))
        self.assertIn(0x004822B0, generated)
        self.assertIn(0x0074B7C0, libraries)
        self.assertIn(0x004DA4A0, libraries)
        self.assertEqual(libraries[0x004DA4A0][0][0], "PunkBuster SDK (RSA-derived MD5)")
        self.assertTrue({0x006A52A0, 0x00836D10, 0x00836710,
                         0x00653600, 0x004D3B90, 0x0068C580,
                         0x004E3250, 0x004E30C0, 0x0068CF71,
                         0x006A5C90}.isdisjoint(set(generated) | set(libraries)))

    def test_unwind_requires_validated_runtime_and_exclusive_references(self):
        pe = Image()
        fs = {10: [ins("MOV", "EAX", "0x3e8"), ins("JMP", "dword ptr [0x64]")], 20: [ins("RET")]}
        self.assertEqual(e.unwind_actions(pe, fs), {20: {1104}})
        with patch.object(e.console, "crt_initializers", return_value=[]):
            self.assertEqual(e.generated(pe, fs, {20: [(20, 1104)]})[20], {("eh-unwind", "0x00000450")})
            self.assertNotIn(20, e.generated(pe, fs, {20: [(20, 1104), (20, 300)]}))
            self.assertNotIn(20, e.generated(pe, fs, {20: [(21, 1104)]}))
            self.assertNotIn(20, e.generated(pe, fs, {}))
        fs[10][-1] = ins("JMP", "dword ptr [0x68]")
        self.assertFalse(e.unwind_actions(pe, fs))

    def test_complete_scalar_wrapper_and_negative_patterns(self):
        pe = Image()
        sh = [("PUSH", "ESI"), ("MOV", "ESI", "ECX"), ("CALL", "0x32"),
              ("TEST", "byte ptr [ESP + 0x8]", "0x1"), ("JZ", "0x8"),
              ("PUSH", "ESI"), ("CALL", "dword ptr [0x68]"),
              ("MOV", "EAX", "ESI"), ("POP", "ESI"), ("RET", "0x4")]
        body = [ins(x[0], *x[1:], address=n + 1) for n, x in enumerate(sh)]
        fs = {50: [ins("RET")]}
        self.assertTrue(e.scalar_deleting(body, pe, fs))
        for n, replacement in ((4, ins("JZ", "0x9")), (6, ins("CALL", "0x32")),
                               (3, ins("TEST", "byte ptr [ESP + 0x8]", "0x2"))):
            bad = list(body)
            bad[n] = replacement
            self.assertFalse(e.scalar_deleting(bad, pe, fs))
        self.assertFalse(e.scalar_deleting([*body, ins("NOP")], pe, fs))

    def test_exit_callback_is_constant_and_registered_by_an_initializer(self):
        class ExitImage(Image):
            imports = {100: "runtime!_onexit"}
        fs = {10: [ins("PUSH", "0x14"), ins("CALL", "dword ptr [0x64]")],
              20: [ins("RET")], 30: [ins("PUSH", "0x28"), ins("CALL", "dword ptr [0x64]")],
              40: [ins("RET")]}
        with patch.object(e.console, "crt_initializers", return_value=[(1000, 10)]):
            classified = e.generated(ExitImage(), fs, {})
            self.assertEqual(classified[10], {("init-table", "0x000003E8")})
            self.assertEqual(classified[20], {("exit-registration", "0x00000001")})
            self.assertNotIn(40, classified)  # A source function's callback is not a generated cleanup.
            fs[10][0] = ins("PUSH", "EAX")
            self.assertNotIn(20, e.generated(ExitImage(), fs, {}))

    def test_lazy_static_exit_requires_complete_shape_and_proved_registration(self):
        class ExitImage(Image):
            data = bytearray(1200)
            def off(self, a): return a
            imports = {100: 'runtime!_onexit', 104: 'runtime!??1string'}
            def section(self, a):
                return '.data' if 1000 <= a < 1100 else '.text'
        tail = [ins('MOV', 'ECX', '0x3e8', address=20), ins('JMP', 'dword ptr [0x68]', address=25)]
        fs = {10: [ins('JNZ', '0x50'), ins('PUSH', '0x14', address=100),
                   ins('MOV', 'ECX', '0x3e8', address=105),
                   ins('CALL', 'dword ptr [0x64]', address=110)], 20: tail}
        pe = ExitImage()
        pe.data[20:31] = bytes.fromhex('b9e8030000ff2568000000')
        pe.data[100:116] = bytes.fromhex('6814000000b9e8030000ff1564000000')
        self.assertEqual(e.static_exit_shape(tail, pe, fs), 'static-tail')
        with patch.object(e.console, 'crt_initializers', return_value=[]):
            self.assertEqual(e.generated(pe, fs, {})[20],
                             {('exit-registration', '0x0000006E; caller 0x0000000A; static-tail')})
        for middle in (ins('JZ', '0x5'), ins('CALL', '0x1'), ins('PUSH', 'EAX'),
                       ins('POP', 'EAX'), ins('MOV', 'dword ptr [ESP]', 'EAX'),
                       ins('MOV', 'dword ptr [EBP]', 'EAX'),
                       ins('MOV', 'dword ptr [ESI]', 'EAX'),
                       ins('MOV', 'SP', 'AX'), ins('MOV', 'SS', 'AX'),
                       ins('ADD', 'ESP', '0x4'), ins('XCHG', 'EAX', 'dword ptr [ESP]')):
            bad = {**fs, 10: [fs[10][1], middle, fs[10][-1]]}
            self.assertFalse(e.static_exit_callbacks(pe, bad, set()))
        for callback in ([*tail, ins('RET')], [ins('MOV', 'ECX', '0x200'), tail[-1]],
                         [tail[0], ins('JMP', '0x1234')], [ins('RET')]):
            self.assertFalse(e.static_exit_shape(callback, pe, fs))
        fs[10][-1] = ins('CALL', 'dword ptr [0x64]', address=164)
        self.assertFalse(e.static_exit_callbacks(pe, fs, set()))  # 64-byte boundary.
        # An omitted stack mutation in the export must not preserve registration.
        fs[10][-1] = ins('CALL', 'dword ptr [0x64]', address=110)
        pe.data[105:110] = bytes.fromhex('83c4049090')
        self.assertFalse(e.static_exit_callbacks(pe, fs, set()))

    def test_static_vector_cleanup_checks_pointer_triple_branch_and_deallocator(self):
        class ExitImage(Image):
            data = bytearray(1200)
            def off(self, a): return a
            imports = {104: 'runtime!??3@delete'}
            def section(self, a):
                return '.data' if 1000 <= a < 1100 else '.text'
        pe = ExitImage()
        pe.data[20:69] = (bytes.fromhex('a1e803000085c0740950e8') + struct.pack('<I', 200-35) +
                          bytes.fromhex('83c404') + b''.join(
                              b'\xc7\x05' + struct.pack('<I', 1000+n) + b'\0'*4 for n in (0,4,8)) + b'\xc3')
        wrapper = {200: [ins('JMP', 'dword ptr [0x68]')]}
        body = [ins('MOV', 'EAX', '[0x3e8]', address=20), ins('TEST', 'EAX', 'EAX', address=25),
                ins('JZ', '0x26', address=27), ins('PUSH', 'EAX', address=29), ins('CALL', '0xc8', address=30),
                *[ins('MOV', f'dword ptr [{hex(1000+n)}]', '0x0', address=38+10*k)
                  for k,n in enumerate((0, 4, 8))], ins('RET', address=68)]
        self.assertEqual(e.static_exit_shape(body, pe, wrapper), 'static-vector')
        self.assertEqual(e.static_exit_shape(body[:5] + [ins('ADD', 'ESP', '0x4', address=35)] + body[5:], pe, wrapper), 'static-vector')
        for index, replacement in ((2, ins('JZ', '0x7')), (4, ins('CALL', '0x40')),
                                   (6, ins('MOV', 'dword ptr [0x3f0]', '0x0')),
                                   (7, ins('MOV', 'dword ptr [0x3f0]', '0x1'))):
            bad = list(body)
            bad[index] = replacement
            self.assertFalse(e.static_exit_shape(bad, pe, wrapper))
        self.assertFalse(e.static_exit_shape([*body, ins('NOP')], pe, wrapper))
        pe.data[35:38] = bytes.fromhex('909090')
        self.assertFalse(e.static_exit_shape(body, pe, wrapper))

    @unittest.skipUnless(os.environ.get('BF2_RETAIL_GAME_DIR'), 'retail input not configured')
    def test_static_exit_sample_matches_primary_image_and_export(self):
        """Seed 0xBF2150: all 14 additional callbacks and six of the 589-tail set."""
        root = Path(__file__).resolve().parents[2]
        export = root / 'out/name-map/exports/BF2exe'
        if not (export / 'console-instructions.tsv').exists():
            self.skipTest('primary instruction exports unavailable')
        pe = e.Image(Path(os.environ['BF2_RETAIL_GAME_DIR']) / 'BF2.exe')
        e.verify_image(Path(os.environ['BF2_RETAIL_GAME_DIR']) / 'BF2.exe', export, 'BF2.exe')
        funcs = e.console.instructions(export / 'console-instructions.tsv')
        claims = e.static_exit_callbacks(pe, funcs, e.exit_registrars(pe, funcs))
        with (root / 'tools/tracks/fixtures/client-exit-sample.csv').open() as f:
            sample = list(csv.DictReader(f))
        self.assertEqual(len(sample), 20)
        for r in sample:
            address = int(r['address'], 16)
            self.assertEqual(e.static_exit_shape(funcs[address], pe, funcs), r['shape'])
            self.assertIn(('exit-registration', f"{r['registration']}; caller {r['caller']}; {r['shape']}"), claims[address])

    def test_catch_funclet_has_its_own_exact_evidence(self):
        class CatchImage(Image):
            def dword(self, a):
                return {1012: 1, 1016: 1200, 1212: 1, 1216: 1300, 1312: 20}.get(a, super().dword(a))
        fs = {10: [ins("MOV", "EAX", "0x3e8"), ins("JMP", "dword ptr [0x64]")], 20: [ins("RET")]}
        self.assertEqual(e.catch_actions(CatchImage(), fs), {20: {1312}})
        with patch.object(e.console, "crt_initializers", return_value=[]):
            self.assertEqual(e.generated(CatchImage(), fs, {20: [(20, 1312)]})[20],
                             {("eh-catch-funclet", "0x00000520")})

    def test_source_literals_and_tables_are_derived_not_image_text(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            vendor = root / "Code/BF2/External/zlib-1.2.3"
            vendor.mkdir(parents=True)
            vendor.joinpath("fixture.c").write_text('''
// "a commented message that must never count"
const char* error = "A synthetic library specific failure message";
const char* common = "A synthetic common message shared with engine";
const unsigned int table[] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
''')
            root.joinpath("Code/BF2/F.cpp").write_text('const char* s = "A synthetic common message shared with engine";')
            literals, arrays = e.source_constants(root)
            self.assertEqual(literals, {b"A synthetic library specific failure message": "zlib"})
            self.assertEqual(len(arrays), 1)
            self.assertEqual(next(iter(arrays.values())), "zlib")

    def test_runtime_bytes_require_full_exact_ranges_and_minimum_length(self):
        class Bytes:
            data = bytes(range(64))
            def off(self, a): return a
        meta = [dict(entry="0x10", size="16", name="__allmul", thunk="0")]
        self.assertEqual(len(e.runtime_signatures(Bytes(), meta, {16: [(16, 16)]})), 1)
        self.assertFalse(e.runtime_signatures(Bytes(), meta, {16: [(16, 8), (32, 8)]}))
        meta[0]["size"] = "4"
        self.assertFalse(e.runtime_signatures(Bytes(), meta, {16: [(16, 4)]}))

    def test_vendor_paths_do_not_reclassify_engine_integration(self):
        self.assertEqual(e.source_library("Code/BF2/External/speex-1.0.5/libspeex/bits.c"), "Speex")
        self.assertEqual(e.source_library("Code/BF2/External/gameswf/SwiffPlayer/Host.cpp"), "")
        self.assertEqual(e.source_library("Code/BF2/Game/Main/Game.cpp"), "")


if __name__ == "__main__":
    unittest.main()
