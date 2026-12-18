"""Small source/PE fixtures for the small-image ledger; no retail files required."""
import collections
import csv
import os
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest import mock
import struct

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pe_ledger as pl


def function(addr=0x10001000, name="FUN_10001000", thunk=False):
    return dict(addr=addr, size=4, name=name, thunk=thunk, ns="")


class StatusRules(unittest.TestCase):
    def test_comparison_digest_is_order_independent_and_rejects_stale_categories(self):
        ties = [dict(zip(pl.TIE_COLS, ('fixture', '0x10001000', 'f()', 'Code/F.cpp', 'string', 'literal address')))]
        rows = [dict(image='fixture', address='0x10001000', size=4, status='library', library='crt', evidence='fixture')]
        before = pl.comparison_digest(ties, rows)
        self.assertEqual(before, pl.comparison_digest(list(reversed(ties)), [dict(rows[0], size='4')]))
        self.assertNotEqual(before, pl.comparison_digest(ties, [dict(rows[0], status='generated')]))

    def test_precedence(self):
        f = function(thunk=True)
        d = dict(comment=pl.rl.CHOSEN, body="[FRONTIER]", comps=["f"], file="x", line=1)
        stopping = {id(d)}
        self.assertEqual("skip", pl.status(f, "def", d, stopping, "crt"))
        f["thunk"] = False
        self.assertEqual("library", pl.status(f, "def", d, stopping, "crt"))
        self.assertEqual("library", pl.status(f, "def", d, stopping, "crt", "compiler"))
        self.assertEqual("generated", pl.status(f, "def", d, stopping, generated="compiler"))
        self.assertEqual("stop", pl.status(f, "def", d, stopping))
        d["body"] = "{}"
        self.assertEqual("chosen", pl.status(f, "def", d, set()))
        d["comment"] = ""
        self.assertEqual("done", pl.status(f, "def", d, set()))
        self.assertEqual("todo", pl.status(f, "decl", d, set()))
        d["comment"] = "[FRONTIER]"
        self.assertEqual("stop", pl.status(f, "decl", d, set()))
        self.assertEqual("todo", pl.status(f, None, None, set()))

    def test_generic_and_conflicting_names_are_not_libraries(self):
        for name in ("entry", "max_size", "FID_conflict:IOleInPlaceObject", "Catch@10001000"):
            self.assertEqual(("", ""), pl.library_name(function(name=name)))
        self.assertEqual("crt", pl.library_name(function(name="__chkstk"))[0])
        f = function(name="back")
        f["ns"] = "std::basic_string<char>"
        self.assertEqual("stl", pl.library_name(f)[0])


class ReviewedBodies(unittest.TestCase):
    def setUp(self):
        self.image = "TextureAtlasBuilder.dll"
        self.pe = types.SimpleNamespace(data=b"review fixture")
        self.sha = pl.hashlib.sha256(self.pe.data).hexdigest()
        self.entries = {
            0x10001000: (4, "library", "stl", "complete template body"),
            0x10001010: (10, "generated", "eh-handler", "validated FuncInfo and CRT jump"),
        }
        self.functions = {a: dict(size=row[0]) for a, row in self.entries.items()}
        self.ranges = {(self.image, a): [(a, row[0])] for a, row in self.entries.items()}

    def review(self, image=None):
        with mock.patch.dict(pl.REVIEWED_BODIES, {self.image: (self.sha, self.entries)}, clear=True):
            return pl.reviewed_evidence(image or self.image, self.pe, self.functions, self.ranges)

    def test_exact_membership_and_library_generated_separation(self):
        self.functions[0x10001008] = dict(size=4)
        libraries, generated = self.review()
        self.assertEqual(set(libraries), {(self.image, 0x10001000)})
        self.assertEqual(set(generated), {(self.image, 0x10001010)})
        self.assertEqual(libraries[(self.image, 0x10001000)][0], "stl")
        self.assertIn(self.sha, libraries[(self.image, 0x10001000)][1])
        self.assertTrue(generated[(self.image, 0x10001010)].startswith("eh-handler:reviewed-body:"))

    def test_other_image_or_hash_cannot_inherit_review(self):
        self.assertEqual(self.review("Memory.dll"), ({}, {}))
        self.pe.data += b"changed"
        self.assertEqual(self.review(), ({}, {}))

    def test_stale_sizes_and_ranges_are_rejected(self):
        self.functions[0x10001000]["size"] = 5
        with self.assertRaisesRegex(ValueError, "reviewed body size/ranges mismatch"):
            self.review()
        self.functions[0x10001000]["size"] = 4
        self.ranges[(self.image, 0x10001000)] = [(0x10001000, 3)]
        with self.assertRaisesRegex(ValueError, "reviewed body size/ranges mismatch"):
            self.review()

    def test_partial_function_set_does_not_add_unlisted_functions(self):
        del self.functions[0x10001010]
        libraries, generated = self.review()
        self.assertEqual(len(libraries), 1)
        self.assertFalse(generated)

    def test_invalid_status_is_not_silently_treated_as_generated(self):
        self.entries[0x10001000] = (4, "done", "stl", "fixture")
        with self.assertRaisesRegex(ValueError, "invalid reviewed body status"):
            self.review()

    def test_retired_heap_adapters_and_engine_bodies_are_excluded(self):
        atlas = pl.REVIEWED_BODIES["TextureAtlasBuilder.dll"][1]
        for addr in (0x10001000, 0x100014B0, 0x100023C0, 0x10002770, 0x10006A20,
                     0x100073D0, 0x10007450, 0x10008030, 0x10008070, 0x100081A0,
                     0x10008360, 0x10008B50, 0x10008B70, 0x10008C50, 0x10008C70,
                     0x10008C90, 0x10008CB0, 0x10008CC0):
            self.assertNotIn(addr, atlas)
        self.assertEqual(atlas[0x100081C0][:3], (85, "library", "stl"))
        memory = pl.REVIEWED_BODIES["Memory.dll"][1]
        self.assertEqual(set(memory), {0x10004260, 0x10004270})
        self.assertTrue(all(row[1:3] == ("generated", "eh-handler") for row in memory.values()))

    def test_voip_review_separates_templates_special_members_and_engine_code(self):
        dll_sha, dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"]
        exe_sha, exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"]
        self.assertEqual(dll_sha, "06b66699959d3ed2dad9aef8637857075c5b4a13dcbed0783ff322fedf3f10de")
        self.assertEqual(exe_sha, "f56d6eb2d4010866f5e1b86345954da515201f3dd9a1ae0563db917492ec3a1a")
        self.assertEqual(collections.Counter(r[1] for r in dll.values()),
                         {"library": 208, "generated": 167})
        self.assertEqual(collections.Counter(r[1] for r in exe.values()),
                         {"library": 257, "generated": 186})
        self.assertEqual(dll[0x10004CB0][:3], (126, "library", "stl"))
        self.assertEqual(exe[0x004104F0][:3], (126, "library", "stl"))
        self.assertEqual(dll[0x10006230][:3],
                         (133, "generated", "implicit-copy-constructor"))
        self.assertEqual(dll[0x10007670][:3],
                         (72, "generated", "scalar-deleting-destructor"))
        self.assertEqual(dll[0x1000ADF0][:3], (2230, "library", "md5"))
        self.assertEqual(dll[0x1000B830][:3], (99, "library", "md5"))
        # A neighbouring helper, application method, allocator or shared-engine
        # primitive does not inherit STL/compiler membership from its location.
        for a in (0x10001180, 0x10002320, 0x10002330, 0x10002400, 0x10003B90,
                  0x10005D60, 0x10006010, 0x10008220, 0x10008DC0,
                  0x10009440, 0x10009550, 0x1000A030, 0x1000A070):
            self.assertNotIn(a, dll)
        for a in (0x00401170, 0x00401190, 0x00401830, 0x00401C10, 0x00402010):
            self.assertNotIn(a, exe)

    def test_voip_support_review_keeps_engine_templates_out_of_library(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        self.assertEqual(dll[0x1000C52F][:3], (63, "library", "stl"))
        self.assertEqual(exe[0x00404C30][:3], (63, "library", "stl"))
        self.assertEqual(dll[0x1000BEBF][:3], (42, "library", "crt"))
        self.assertEqual(exe[0x00402740][:3], (271, "library", "stl"))
        # Custom Hash, console-binding policy, shell and Win32 display bodies
        # remain engine code even when they call STL or have very short bodies.
        for a in (0x1000B8A0, 0x1000B980, 0x1000BF66, 0x1000C288,
                  0x1000CDE0, 0x1000D010, 0x1000D2E0):
            self.assertNotIn(a, dll)
        for a in (0x00402EB2, 0x00402EFF, 0x00402F28, 0x0040313B,
                  0x004033CB, 0x004036D0, 0x00403D00, 0x00404120):
            self.assertNotIn(a, exe)

    def test_voip_split_string_exit_callbacks_claim_only_their_own_ranges(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        for entries, addr, site in ((dll, 0x10020B9A, "0x1000E0AB"),
                                    (exe, 0x0042267A, "0x0041725B")):
            size, status, family, detail = entries[addr]
            self.assertEqual((size, status, family), (5, "generated", "global-destructor"))
            self.assertIn(site, detail)
            self.assertIn("CALL atexit", detail)
            self.assertIn("separate skip row", detail)
            self.assertNotIn(addr + 5, entries)  # The shared IAT jump stays a thunk.
            self.assertNotIn(addr + 1, entries)
        self.assertNotIn(0x0042267A, dll)
        self.assertNotIn(0x10020B9A, exe)

    def test_voip_settings_review_distinguishes_maps_from_engine_storage_policy(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        # Map/string operations are library code; the cached-iterator policy,
        # event registration and typed forwarding belong to the engine.
        for addr, size in ((0x004053F0, 657), (0x00405690, 668),
                           (0x00405930, 657), (0x00405BD0, 657),
                           (0x00406EF0, 364), (0x00407270, 364),
                           (0x00407E90, 364), (0x00408400, 90)):
            self.assertEqual(exe[addr][:3], (size, "library", "stl"))
        for addr in (0x00404480, 0x00404689, 0x004046D7, 0x00404708,
                     0x00404932, 0x00404963, 0x00404D40, 0x004065F0,
                     0x00406750, 0x00406770, 0x00406CE0, 0x00407070,
                     0x00407830, 0x004084B0):
            self.assertNotIn(addr, exe)
        for addr in (0x1000D2F8, 0x1000DAAF, 0x1000DF76, 0x1000E1E2,
                     0x10010E92, 0x100115B7, 0x100121F3, 0x100149C9):
            self.assertNotIn(addr, dll)

    def test_voip_binding_and_settings_cleanup_is_exactly_scoped(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        self.assertEqual(dll[0x1000DA98][:3],
                         (23, "generated", "implicit-destructor"))
        self.assertEqual(dll[0x10010322][:3],
                         (31, "generated", "scalar-deleting-destructor"))
        self.assertEqual(exe[0x004046C1][:3],
                         (22, "generated", "implicit-destructor"))
        self.assertEqual(exe[0x004085F0][:3],
                         (33, "generated", "scalar-deleting-destructor"))
        for addr, parent in ((0x004051FA, "00405170"),
                             (0x00407474, "004073E0"),
                             (0x00408093, "00408000")):
            self.assertEqual(exe[addr][:3], (21, "generated", "cleanup"))
            self.assertIn(parent, exe[addr][3])
            self.assertNotIn(addr + 1, exe)
        # Paired helpers retain their exact individual body size and decision.
        self.assertEqual(dll[0x10015770][:3], (75, "library", "stl"))
        self.assertIn("whole-instruction/call-graph pair", dll[0x10015770][3])

    def test_voip_console_review_exempts_containers_but_not_engine_policy(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        for addr, size in ((0x100153C0, 37), (0x100155B0, 111),
                           (0x10016230, 668), (0x10017C90, 657)):
            self.assertEqual(dll[addr][:3], (size, "library", "stl"))
        for addr, size in ((0x004093E0, 24), (0x0040F900, 70),
                           (0x004116D0, 95)):
            self.assertEqual(exe[addr][:3], (size, "library", "stl"))
        # The custom Hash, access scope and interpreter remain engine work,
        # including tiny accessors and authored policies that call STL.
        for addr in (0x10015180, 0x100151A0, 0x100151E0, 0x100154F0,
                     0x10015540, 0x10015940, 0x10015F90, 0x10016AC0,
                     0x10017700, 0x100180E0, 0x1001C580):
            self.assertNotIn(addr, dll)
        for addr in (0x0040F700, 0x0040F760, 0x0040F9A0, 0x00410CF0,
                     0x00412080, 0x00416460, 0x0041712A, 0x00417392,
                     0x0041E0DE):
            self.assertNotIn(addr, exe)

    def test_voip_console_special_members_and_catches_have_exact_entries(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        self.assertEqual(dll[0x1001AEF0][:3],
                         (145, "generated", "implicit-destructor"))
        self.assertEqual(dll[0x1001C770][:3],
                         (33, "generated", "scalar-deleting-destructor"))
        self.assertEqual(exe[0x00416DE1][:3],
                         (23, "generated", "implicit-destructor"))
        self.assertEqual(exe[0x00417959][:3],
                         (31, "generated", "scalar-deleting-destructor"))
        for addr, size, parent in ((0x1001561F, 17, "100155B0"),
                                   (0x10015F1A, 21, "10015E90"),
                                   (0x100176C8, 46, "10017660")):
            self.assertEqual(dll[addr][:3], (size, "generated", "cleanup"))
            self.assertIn(parent, dll[addr][3])
            self.assertNotIn(addr + 1, dll)
            self.assertNotIn(addr, exe)

    def test_voip_tail_review_separates_engine_owners_from_container_bodies(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        for addr, size in ((0x1001C7A0, 138), (0x1001C8E0, 138),
                           (0x1001F110, 138), (0x1001F250, 113)):
            self.assertEqual(dll[addr][:3], (size, "library", "stl"))
            self.assertNotIn(addr + 1, dll)
        for addr, size in ((0x004095B0, 645), (0x0040A500, 380),
                           (0x0040B5B0, 684), (0x0040D6A0, 657),
                           (0x0041E920, 138), (0x0041EA60, 113)):
            self.assertEqual(exe[addr][:3], (size, "library", "stl"))
            self.assertNotIn(addr + 1, exe)
        # These constructors contain mostly STL calls, but their ownership,
        # declaration order and engine policy are source work, not exemptions.
        for addr in (0x1001CAC0, 0x1001CCE0, 0x1001CF30, 0x1001D200,
                     0x1001D770, 0x1001EB70, 0x1001EBE0, 0x1001EC40,
                     0x1001F020, 0x1001F070, 0x1001F2D0, 0x1001F320):
            self.assertNotIn(addr, dll)
        for addr in (0x004088F0, 0x00409400, 0x0040C090, 0x0040C330,
                     0x0040C860, 0x0040C9C0, 0x0040CB20, 0x0040CD20, 0x0040DBF0,
                     0x0040E720, 0x0040E990, 0x0040EB30, 0x0040EC60,
                     0x0040F1A0, 0x0040F3C0, 0x0041EB30, 0x0041ED00):
            self.assertNotIn(addr, exe)

    def test_voip_tail_catches_and_crt_helpers_are_individually_scoped(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        for entries, addr, size, parent in (
                (dll, 0x1001C82A, 21, "1001C7A0"),
                (dll, 0x1001F23A, 21, "1001F1B0"),
                (exe, 0x00409505, 21, "00409490"),
                (exe, 0x0040B773, 34, "40B5B0"),
                (exe, 0x0041ECEA, 21, "0041EC60")):
            self.assertEqual(entries[addr][:3], (size, "generated", "cleanup"))
            self.assertIn(parent, entries[addr][3])
            self.assertNotIn(addr + 1, entries)
        self.assertEqual(dll[0x1001F5BC][:3], (117, "library", "crt"))
        self.assertEqual(exe[0x00421164][:3], (117, "library", "crt"))
        self.assertEqual(dll[0x10020B10][:3],
                         (10, "generated", "atexit-destructor"))
        self.assertEqual(exe[0x00422620][:3],
                         (10, "generated", "atexit-destructor"))

    def test_voip_eh_membership_is_per_address_and_per_image(self):
        dll = pl.REVIEWED_BODIES["BF2VoipServer.dll"][1]
        exe = pl.REVIEWED_BODIES["BF2VoipServer.exe"][1]
        self.assertEqual(dll[0x1001FC03][:3], (10, "generated", "eh-handler"))
        self.assertEqual(exe[0x004214F9][:3], (10, "generated", "eh-handler"))
        for entries in (dll, exe):
            for _, status, family, evidence in entries.values():
                if family == "eh-handler":
                    self.assertEqual(status, "generated")
                    self.assertIn("FuncInfo", evidence)
                    self.assertIn("SafeSEH slot", evidence)
                    self.assertIn("__CxxFrameHandler", evidence)
        self.assertNotIn(0x1001FC04, dll)
        self.assertNotIn(0x004214F9, dll)
        self.assertNotIn(0x1001FC03, exe)


class Attribution(unittest.TestCase):
    def setUp(self):
        self.funcs = {image: {0x10001000: function()} for image in (
            "Memory.dll", "BF2Audio.dll", "TextureAtlasBuilder.dll", "BF2VoipServer.dll")}
        self.funcs["BF2VoipServer.exe"] = {0x401000: function(0x401000)}

    def test_overlapping_bases_use_paths_and_explicit_tags(self):
        self.assertEqual([("Memory.dll", 0x10001000)], pl.addresses(
            "// PE 0x10001000", "Code/BF2/Memory/M.cpp", self.funcs))
        self.assertEqual([("BF2Audio.dll", 0x10001000)], pl.addresses(
            "// 0x10001000", "Code/BF2/Sound/SoundEngine/A.cpp", self.funcs))
        self.assertEqual([], pl.addresses("// PE 0x10001000", "Code/BF2/Sound/A.cpp", self.funcs))
        self.assertEqual([], pl.addresses("// PE 0x10001000", "Code/RendDX9Abi/BfMemory.cpp", self.funcs))
        self.assertEqual([("Memory.dll", 0x10001000)], pl.addresses(
            "// Memory.dll 0x10001000", pl.ATLAS + "/A.cpp", self.funcs))
        for text in ("// ELF 0x10001000", "// RendDX9.dll 0x10001000", "// E9 0x10001000",
                     "// SwiffPlayer.dll 0x10001000", "// BF2VoipServer_w32ded.dll 0x10001000"):
            self.assertEqual([], pl.addresses(text, pl.ATLAS + "/A.cpp", self.funcs))

    def test_data_offsets_ranges_and_nonentries_do_not_claim(self):
        for text in ("// ds:10001000", "// ds:0x10001000", "// off_10001000", "// loc_10001000",
                     "// field + 0x10001000", "// range 0x10000000..0x10001000", "// 0x10001001"):
            self.assertEqual([], pl.addresses(text, "Code/BF2/Memory/M.cpp", self.funcs), text)
        self.assertEqual([("Memory.dll", 0x10001000)], pl.addresses(
            "// sub_10001000", "Code/BF2/Memory/M.cpp", self.funcs))

    def test_two_images_one_key_and_export_matching(self):
        image = "BF2VoipServer.dll"
        defs = [dict(file="Code/BF2/VoipServer/A.cpp", line=1, comps=["K", "f"],
                     namespaces=["n"], nparams=0, const=False, comment="", body="{}"),
                dict(file="Code/BF2/VoipServer/BF2VoipServerShell.cpp", line=2, comps=["shell"],
                     namespaces=[], nparams=0, const=False, comment="// PE 0x401000", body="{}")]
        result = dict(defs=defs, decls=[], citations=[], invocations=[], stopping=set())
        images = {image: types.SimpleNamespace(exports={0x10001000: ["?f@K@n@@QAEXXZ"]}),
                  "BF2VoipServer.exe": types.SimpleNamespace(exports={})}
        rows, conflicts, tied = pl.match_rows({k: self.funcs[k] for k in images}, result, images, {}, "test")
        self.assertEqual(2, len(rows))
        self.assertEqual({"done"}, {r["status"] for r in rows})
        self.assertTrue(rows[0]["evidence"].startswith("export-name:"))
        self.assertEqual("address-comment", rows[1]["evidence"])
        self.assertEqual(2, len(tied))
        self.assertFalse(conflicts)

    def test_shared_body_second_image_needs_its_own_declaration_claim(self):
        dll, exe = "BF2VoipServer.dll", "BF2VoipServer.exe"
        self.funcs[exe] = {0x401000: function(0x401000)}
        body = dict(file="Code/BF2/IO/Console/Console.cpp", line=10,
                    comps=["OldConsole", "f"], namespaces=[], nparams=0,
                    const=False, body="{}",
                    comment="// BF2VoipServer.dll 0x10001000\n"
                            "// BF2VoipServer.exe 0x00401000")
        decl = dict(body, file="Code/BF2/IO/Console/Console.h", line=20,
                    comment="// BF2VoipServer.exe 0x00401000", body="")
        result = dict(defs=[body], decls=[], citations=[], invocations=[], stopping=set())
        images = {image: types.SimpleNamespace(exports={}) for image in (dll, exe)}
        rows, _, _ = pl.match_rows({k: self.funcs[k] for k in images}, result, images, {}, "test")
        self.assertEqual({dll: "done", exe: "todo"},
                         {r["image"]: r["status"] for r in rows})
        result["decls"] = [decl]
        rows, _, _ = pl.match_rows({k: self.funcs[k] for k in images}, result, images, {}, "test")
        self.assertEqual({dll: "done", exe: "done"},
                         {r["image"]: r["status"] for r in rows})

    def test_conflicting_source_claims_stay_todo(self):
        defs = [dict(file="Code/BF2/Memory/A.cpp", line=i, comps=[name], namespaces=[],
                     nparams=0, const=False, comment="// PE 0x10001000", body="{}")
                for i, name in enumerate(("a", "b"), 1)]
        result = dict(defs=defs, decls=[], citations=[], invocations=[], stopping=set())
        rows, conflicts, _ = pl.match_rows({"Memory.dll": self.funcs["Memory.dll"]}, result,
                                          {"Memory.dll": types.SimpleNamespace(exports={})}, {}, "test")
        self.assertEqual("todo", rows[0]["status"])
        self.assertEqual(1, len(conflicts))


class TieTable(unittest.TestCase):
    def setUp(self):
        self.image = "BF2Audio.dll"
        self.file = "Code/BF2/Sound/SoundEngine/A.cpp"
        self.defs = [dict(file=self.file, line=1, comps=["K", "f"], namespaces=["n"],
                          types=("int",), nparams=1, const=False, comment="", body="{}")]
        self.funcs = {self.image: {a: function(a) for a in (0x10001000, 0x10002000)}}
        self.images = {self.image: types.SimpleNamespace(exports={})}
        self.tie = dict(zip(pl.TIE_COLS, (self.image, "0x10001000", "n::K::f(int)",
                                         self.file, "vtable", "table 0x10004000; slot 1/3")))

    def match(self, ties=None, **kw):
        result = dict(defs=self.defs, decls=[], citations=[], invocations=[], stopping=set())
        return pl.match_rows(self.funcs, result, self.images, {}, "test", ties=ties or [self.tie], **kw)

    def test_all_evidence_kinds_and_status_precedence(self):
        for evidence in pl.TIE_EVIDENCE:
            self.tie["evidence"] = evidence
            rows, conflicts, tied = self.match()
            self.assertEqual(rows[0]["symbol"], "n::K::f(int)")
            self.assertEqual(rows[0]["status"], "done")
            self.assertEqual(rows[0]["evidence"], "tie-" + evidence + ":" + self.tie["detail"])
            self.assertEqual(tied, {id(self.defs[0])})
            self.assertFalse(conflicts)
        self.defs[0]["comment"] = pl.rl.CHOSEN
        self.assertEqual(self.match()[0][0]["status"], "chosen")
        self.defs[0]["body"] = "[FRONTIER]"
        self.assertEqual(self.match()[0][0]["status"], "stop")
        self.assertEqual(self.match(library_evidence={(self.image, 0x10001000): ("crt", "fixture")})[0][0]["status"], "library")
        self.funcs[self.image][0x10001000]["thunk"] = True
        self.assertEqual(self.match()[0][0]["status"], "skip")

    def test_citations_and_exports_precede_table(self):
        other = dict(self.defs[0], comps=["other"], namespaces=[], comment="// PE 0x10001000")
        self.defs.append(other)
        self.assertEqual(self.match()[0][0]["evidence"], "address-comment")
        other["comment"] = ""
        self.images[self.image].exports = {0x10001000: ["other"]}
        other["head"] = 'extern "C" int other()'
        self.assertTrue(self.match()[0][0]["evidence"].startswith("export-name:"))

    def test_compiler_wrapper_does_not_consume_source_destructor(self):
        rows, _, tied = self.match(compiler_evidence={(self.image, 0x10001000): 'scalar-deleting-destructor:fixture'})
        self.assertEqual(rows[0]['status'], 'generated')
        self.assertEqual(rows[0]['file'], '')
        self.assertEqual(rows[0]['symbol'], 'FUN_10001000')
        self.assertFalse(tied)

    def test_overloads_require_types_and_constness(self):
        self.defs.append(dict(self.defs[0], types=("float",), line=2))
        self.assertEqual(self.match()[0][0]["status"], "done")
        self.tie["symbol"] = "n::K::f"
        rows, conflicts, tied = self.match()
        self.assertEqual(rows[0]["status"], "todo")
        self.assertEqual(len(conflicts), 1)
        self.assertFalse(tied)
        self.defs.append(dict(self.defs[0], const=True, line=3))
        self.tie["symbol"] = "n::K::f(int) const"
        self.assertEqual(self.match()[2], {id(self.defs[-1])})

    def test_platform_alternatives_and_two_addresses_stay_open(self):
        self.defs.append(dict(self.defs[0], line=2))
        self.assertEqual(self.match()[0][0]["status"], "todo")
        self.defs.pop()
        rows, conflicts, tied = self.match([self.tie, dict(self.tie, address="0x10002000")])
        self.assertEqual({r["status"] for r in rows}, {"todo"})
        self.assertEqual(len(conflicts), 2)
        self.assertFalse(tied)

    def test_table_cannot_reuse_a_cited_definition_at_another_address(self):
        self.defs[0]["comment"] = "// PE 0x10002000"
        rows, conflicts, tied = self.match()
        self.assertEqual([r["status"] for r in rows], ["todo", "done"])
        self.assertEqual(len(conflicts), 1)

    def test_invalid_rows_fail_closed(self):
        for changes in (dict(image="Memory.dll"), dict(address="0x10001001"),
                        dict(evidence="resemblance"), dict(detail=""),
                        dict(file="Code/../other.cpp"), dict(symbol="n::K::missing"),
                        dict(address="garbage")):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.match([dict(self.tie, **changes)])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.match([self.tie, self.tie])

    def test_csv_fixture_and_header_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "ties.csv"
            self.assertEqual(pl.read_ties(path), [])
            pl.write_csv(path, pl.TIE_COLS, [self.tie])
            self.assertEqual(pl.read_ties(path), [self.tie])
            path.write_text("address,symbol\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "expected columns"):
                pl.read_ties(path)

    def test_fixed_seed_comparison_selection_and_sparse_inputs(self):
        ties = [dict(self.tie, address="0x%08X" % (0x10001000 + i)) for i in range(50)]
        sample, classified = pl.comparison_sample(ties, [])
        self.assertEqual(len(sample), 8)  # This fixture has audio ties only.
        self.assertFalse(classified)
        self.assertEqual((sample, classified), pl.comparison_sample(list(reversed(ties)), []))
        self.assertEqual(([], []), pl.comparison_sample([], []))


class AudioLibraries(unittest.TestCase):
    def test_reviewed_array_iterator_requires_exact_image_entry_and_size(self):
        from unittest import mock
        pe = types.SimpleNamespace(data=b"fixture")
        entry = 0x10001050
        funcs = {entry: dict(size=42)}
        self.assertEqual(pl.audio_reviewed_helpers(pe, funcs), ({}, {}))
        expected = "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28"
        with mock.patch.object(pl.hashlib, "sha256", return_value=types.SimpleNamespace(hexdigest=lambda: expected)):
            libraries, generated = pl.audio_reviewed_helpers(pe, funcs)
            self.assertFalse(libraries)
            self.assertEqual(generated, {("BF2Audio.dll", entry):
                "reviewed-x86-helper:MSVC array constructor iterator"})
            for other in ({}, {entry: dict(size=41)}, {entry + 1: dict(size=42)}):
                self.assertEqual(pl.audio_reviewed_helpers(pe, other), ({}, {}))

    def test_other_fingerprints_never_classify_a_region(self):
        self.assertEqual(pl.audio_libraries(types.SimpleNamespace(data=b"other image"), {}, {}), {})

    def test_checked_tables_and_block_boundaries(self):
        from unittest import mock
        data = bytearray(0x400)
        masks = [(1 << i) - 1 for i in range(33)]
        crc = []
        for i in range(256):
            v = i << 24
            for _ in range(8):
                v = ((v << 1) ^ (0x04c11db7 if v & 0x80000000 else 0)) & 0xffffffff
            crc.append(v)
        data = bytearray(struct.pack("<33I256I", *masks, *crc))
        pe = types.SimpleNamespace(data=data, off=lambda a: 0 if a == 0x1003f4d0 else 132)
        addresses = (0x1001d160, 0x1001d1b0, 0x1001e4e0, 0x10023b50, 0x10037630)
        ranges = {("BF2Audio.dll", a): [(a, 1)] for a in addresses}
        expected = "f8f9ae26dc93c929745541ea587e978bb1122d0a093c212edbe81a3116303d28"
        with mock.patch.object(pl.hashlib, "sha256", return_value=types.SimpleNamespace(hexdigest=lambda: expected)):
            out = pl.audio_libraries(pe, dict.fromkeys(addresses), ranges)
            self.assertEqual({a: lib for (_, a), (lib, _) in out.items()}, {
                0x1001d1b0: "libvorbis", 0x1001e4e0: "libogg", 0x10023b50: "libogg"})
            data[0] = 1
            with self.assertRaisesRegex(ValueError, "table mismatch"):
                pl.audio_libraries(pe, {}, {})


class RangesAndSupplements(unittest.TestCase):
    def test_coverage_unions_disjoint_shared_bodies_and_uses_virtual_size(self):
        pe = types.SimpleNamespace(extents={".text": (0x1000, 12, 0, 16)},
                                   data=b"ab\xcc\x90cdXYefghTAIL")
        result = pl.coverage(pe, [(0x1000, 2), (0x1004, 2), (0x1008, 4), (0x1009, 2)])
        self.assertEqual(8, result["covered"])
        self.assertEqual(2, result["padding"])
        self.assertEqual(2, result["unexplained"])
        self.assertEqual(12, sum(result[k] for k in ("covered", "padding", "unexplained")))

    def test_edge_padding_and_mixed_gaps_are_unexplained(self):
        pe = types.SimpleNamespace(extents={".text": (0, 8, 0, 8)}, data=b"\xccA\xccB\x90C\x90\xcc")
        result = pl.coverage(pe, [(1, 1), (5, 1)])
        self.assertEqual(0, result["padding"])
        self.assertEqual(6, result["unexplained"])

    def test_two_voip_inputs_and_supplement_count(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            output = root / "voip"
            for image, sub in pl.IMAGES["voip"]:
                addr = 0x10001000 if image.endswith("dll") else 0x401000
                pl.write_csv(root / sub / "functions.tsv", ("entry", "size", "thunk", "name", "namespace"),
                             [dict(entry=hex(addr), size=4, thunk=1, name="f", namespace="")], "\t")
                pl.write_csv(root / sub / "ranges.tsv", ("entry", "address", "size"),
                             [dict(entry=hex(addr), address=hex(addr), size=2),
                              dict(entry=hex(addr), address=hex(addr + 8), size=2)], "\t")
            pl.write_csv(output / "extra-functions.csv", ("image", "address", "size", "evidence"),
                         [dict(image="BF2VoipServer.exe", address="0x402000", size=2, evidence="safe-seh:0x430000")])
            pl.write_csv(output / "extra-ranges.csv", ("image", "entry", "address", "size"),
                         [dict(image="BF2VoipServer.exe", entry="0x402000", address="0x402000", size=2)])
            # Fresh analysis can discover an added entry while the supplied function list
            # stays fixed. Its ranges must come from the supplement, exactly once.
            with (root / "BF2VoipServerexe/ranges.tsv").open("a") as stream:
                stream.write("0x402000\t0x402000\t2\n")
            funcs, counts, _ = pl.load_inputs("voip", root, output)
            self.assertEqual([1, 2], [len(x) for x in funcs.values()])
            self.assertEqual([1, 1], list(counts.values()))
            path = root / "BF2VoipServerdll/ranges.tsv"
            path.write_text("entry\taddress\tsize\n0x10001000\t0x10001000\t3\n")
            with self.assertRaisesRegex(ValueError, "body ranges differ"):
                pl.load_inputs("voip", root, output)

    def test_discovery_rejects_calls_decoded_from_uncovered_data(self):
        pe = types.SimpleNamespace(exports={}, safe_seh={}, imports={}, data=b"\0" * 32,
                                   extents={".text": (0x1000, 32, 0, 32)}, section=lambda a: ".text")
        listing = "1000: e8 00 00 00 00 call 0x1010\n1008: e8 00 00 00 00 call 0x1018\n"
        self.assertEqual({0x1010: "direct-call:0x00001000"}, pl.discover(pe, [(0x1000, 5)], listing))

    def test_init_arrays_exit_registration_and_stored_function_tables(self):
        data = bytearray(0x3000)
        for addr, value in {0x2000: 0x1100, 0x2004: 0x1110, 0x2010: 0x1010,
                            0x2014: 0x1020, 0x2018: 0x1120}.items():
            struct.pack_into("<I", data, addr, value)
        section = lambda a: ".text" if 0x1000 <= a < 0x1200 else ".rdata" if 0x2000 <= a < 0x2100 else None
        pe = types.SimpleNamespace(exports={}, safe_seh={}, imports={}, data=data,
                                   extents={".text": (0x1000, 0x200, 0x1000, 0x200)}, section=section,
                                   dword=lambda a: struct.unpack_from("<I", data, a)[0])
        listing = """1000: 68 08 20 00 00 push 0x2008
1005: 68 00 20 00 00 push 0x2000
100a: e8 91 00 00 00 call 0x10a0
1030: 68 30 11 00 00 push 0x1130
1035: e8 66 00 00 00 call 0x10a0
1040: c7 00 10 20 00 00 mov dword ptr [eax], 0x2010
"""
        known = {0x10a0: function(0x10a0, "initterm"), 0x1010: function(0x1010), 0x1020: function(0x1020)}
        ranges = [(0x1000, 0x50), (0x10a0, 4)]
        roots = pl.discover(pe, ranges, listing, known)
        self.assertTrue(roots[0x1100].startswith("crt-init-array:"))
        self.assertTrue(roots[0x1110].startswith("crt-init-array:"))
        self.assertTrue(roots[0x1120].startswith("stored-function-table:"))
        # One argument to initterm is insufficient: never invent a range.
        self.assertNotIn(0x1130, roots)
        known[0x10a0]["name"] = "_atexit"
        roots = pl.discover(pe, ranges, listing, known)
        self.assertTrue(roots[0x1130].startswith("atexit-registration:"))
        # A target inside an existing body identifies a possible switch table, not a vtable.
        struct.pack_into("<I", data, 0x2014, 0x1021)
        self.assertNotIn(0x1120, pl.discover(pe, ranges, listing, known))

    def test_eh3_unwind_entries_are_callable_roots(self):
        data = bytearray(0x3000)
        data[0x1100] = 0xb8
        struct.pack_into("<I", data, 0x1101, 0x2000)
        struct.pack_into("<III", data, 0x2000, 0x19930520, 1, 0x2020)
        struct.pack_into("<II", data, 0x2020, 0xffffffff, 0x1120)
        pe = types.SimpleNamespace(exports={}, safe_seh={0x1100: 0x2100}, imports={}, data=data,
                                   extents={".text": (0x1000, 0x200, 0x1000, 0x200)},
                                   section=lambda a: ".text" if 0x1000 <= a < 0x1200 else ".rdata" if 0x2000 <= a < 0x2200 else None,
                                   off=lambda a: a, dword=lambda a: struct.unpack_from("<I", data, a)[0])
        roots = pl.discover(pe, [], "")
        self.assertTrue(roots[0x1100].startswith("safe-seh:"))
        self.assertTrue(roots[0x1120].startswith("eh3-unwind:"))


if __name__ == "__main__":
    unittest.main()
