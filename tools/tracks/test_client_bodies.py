#!/usr/bin/env python3
"""Offline source-body attribution contracts; no original binaries are used."""

import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import client_bodies as bodies
import client_ledger as client
from test_progress import row, write_csv


class ClientBodies(unittest.TestCase):
    def test_saved_refusals_remain_visible_without_claiming_a_fresh_recheck(self):
        rows = [dict(evidence='server-twin'),dict(evidence='console-registration')]
        lines = bodies.twin_failure_summary(rows, {'refused':'missing proof'})
        text = '\n'.join(lines)
        self.assertIn('Image recheck: not requested; saved operand decisions',text)
        self.assertIn('2 fallback candidates',text)
        self.assertIn('missing proof',text)
        self.assertNotIn('left untied',text)
        self.assertIn('Image recheck: all 2 fallback candidates checked', '\n'.join(
            bodies.twin_failure_summary(rows,{'refused':'missing proof'},verified=True)))

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.directory = self.root / "docs/tracks/client"
        self.rows = [row(f"0x0040{i:04X}", symbol="", server="", file="") for i in range(0x1000, 0x10A0, 0x10)]
        self.server = []
        self.renderer = []

    def source(self, path, text):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")

    def generate(self, **kwargs):
        write_csv(self.directory / "ledger.csv", client.FIELDS, self.rows)
        write_csv(self.root / "docs/tracks/bf2/ledger.csv", ["symbol", "file", "status", "evidence"], self.server)
        write_csv(self.root / "docs/tracks/rend/ledger.csv", ["image", "address"], self.renderer)
        return bodies.generate(self.root, **kwargs)

    def test_image_prefix_only_exposes_compared_body_citations(self):
        path = "Code/BF2/Game/Player.cpp"
        self.source(path, """namespace dice { namespace hfe {
void Player::update() {
#if !DEDICATED
if (client()) {
#else
if (server()) {
#endif
tick();
} }
// BF2.exe 0x00401000.
bool Player::_setVehicle() { return true; }
// BF2.exe 0x00401010.
void Player::other() { tick(); }
} }
""")
        before, _ = self.generate()
        self.assertEqual([r["body"] for r in before[:2]], ["", ""])
        write_csv(self.root / bodies.IMAGE_PREFIX_BODIES,
                  ["address", "file", "symbol", "note"],
                  [dict(address="0x00401000", file=path,
                        symbol="Player::_setVehicle", note="fixture comparison")])
        after, _ = self.generate()
        self.assertEqual([r["body"] for r in after[:2]], ["done", ""])

    def test_descriptor_counter_citations_require_written_member_and_instantiation(self):
        self.source("Code/BF2/External/BFMeme/TypeDescriptor.h", """
template<class T, class Base> class ClassTypeDescriptor {
    void addInstance() { ++instanceCount; }
    void removeInstance() { --instanceCount; }
    int getInstanceCount() { return instanceCount; }
};
""")
        self.source("Code/BF2/Menu/Thing.cpp", """
void registerThing() {
    // BF2.exe 0x00401000 addInstance; BF2.exe 0x00401010 removeInstance;
    // BF2.exe 0x00401020 getInstanceCount; calls BF2.exe 0x00401030.
    // BF2.exe 0x00401040 create; BF2.exe 0x00401050 getBaseType.
    static ClassTypeDescriptor<Thing, Base> type("Thing");
    // BF2.exe 0x00401060 addInstance.
    static OtherDescriptor<Thing, Base> other("Thing");
    // BF2.exe 0x00401070 addInstance.

    static ClassTypeDescriptor<Other, Base> separate("Other");
}
class Derived : public ClassTypeDescriptor<Third, Base> {
    // BF2.exe 0x00401080 addInstance.
    Derived() : ClassTypeDescriptor<Third, Base>("Third") {}
};
""")
        class CounterImage:
            data = (b'\xff\x05\x00\x20\x40\x00\xc3' + b'\x90' * 9 +
                    b'\xff\x0d\x00\x20\x40\x00\xc3' + b'\x90' * 9 +
                    b'\xa1\x00\x20\x40\x00\xc3')
            def off(self, address): return address - 0x401000
            def section(self, address): return '.data' if address == 0x402000 else '.text'
        with mock.patch.object(bodies, 'descriptor_image', return_value=CounterImage()):
            rows, _ = self.generate()
        self.assertEqual([r["body"] for r in rows[:3]], ["done"] * 3)
        self.assertEqual([r["symbol"] for r in rows[:3]],
                         [f"ClassTypeDescriptor<Thing, Base>::{name}" for name in
                          ("addInstance", "removeInstance", "getInstanceCount")])
        self.assertTrue(all(r["evidence"] == "pe-citation" and
                            r["file"] == "Code/BF2/Menu/Thing.cpp" for r in rows[:3]))
        self.assertTrue(all(not r["body"] for r in rows[3:8] + rows[9:]))
        self.assertFalse(rows[8]["body"]) # a lone annotation is not a counter triple

    def test_counter_bytes_refuse_mismatched_word_or_instruction(self):
        class Image:
            data = bytes.fromhex('ff0500204000c3ff0d00204000c3a100204000c3')
            def off(self, address): return address
            def section(self, address): return '.data'
        citations = [('0x0', 'addInstance'), ('0x7', 'removeInstance'), ('0xe', 'getInstanceCount')]
        self.assertTrue(bodies.descriptor_counters(Image(), citations))
        for bad in (bytes.fromhex('ff1500204000c3'), bytes.fromhex('ff0504204000c3')):
            with mock.patch.object(Image, 'data', bad + Image.data[7:]):
                self.assertFalse(bodies.descriptor_counters(Image(), citations))
        # BF2.exe 7D4D60/7D4D70/7D4D80 use ADD/SUB absolute,1 rather than INC/DEC.
        arithmetic = bytes.fromhex('83050020400001c3832d0020400001c3a100204000c3')
        citations = [('0x0', 'addInstance'), ('0x8', 'removeInstance'), ('0x10', 'getInstanceCount')]
        with mock.patch.object(Image, 'data', arithmetic):
            self.assertTrue(bodies.descriptor_counters(Image(), citations))
        with mock.patch.object(Image, 'data', arithmetic[:6] + b'\x02' + arithmetic[7:]):
            self.assertFalse(bodies.descriptor_counters(Image(), citations))

    def test_imported_same_rows_without_operand_proofs_stay_open(self):
        for r, kind in zip(self.rows, (*client.KINDS, "same", "same")):
            r.update(kind=kind, server="0x00501000")
        self.rows[-1]["server"] = ""
        rows, summary = self.generate()
        self.assertEqual([(r["body"], r["evidence"], r["via"]) for r in (rows[0], rows[-2])],
                         [("", "", "")] * 2)
        self.assertTrue(all(not r["body"] for r in rows[1:6] + [rows[7], rows[-1]]))
        self.assertEqual((rows[6]["body"], rows[6]["evidence"]), ("library", "kind-lib"))
        self.assertTrue(all(not r["near"] and not r["file"] for r in (rows[0], rows[-2])))
        self.assertIn("| server-twin | 0 | 0 | 0 |", summary)
        self.assertIn("Tied or classified: 1 inventory rows. Untied: 9", summary)
        self.assertIn("tie to a particular Linux function is not established per row", summary)
        self.assertIn("Image recheck: not requested", summary)
        self.assertIn("cannot establish that the original judgment meant byte-identical", summary)

    def test_descriptor_factory_and_base_citations_do_not_credit_referenced_callees(self):
        self.source("Code/BF2/External/BFMeme/TypeDescriptor.h", """
template<class T, class Base> class ClassTypeDescriptor {
    TypeDescriptor* getBaseType() { return Base::getClassType(); }
    T* create() { return new T; }
};
""")
        self.source("Code/BF2/Menu/Thing.cpp", """
void registerThing() {
    // BF2.exe 0x00401000 getBaseType -> Base (BF2.exe 0x00401010).
    // BF2.exe 0x00401020 create; constructor BF2.exe 0x00401030.
    static ClassTypeDescriptor<Thing, Base> type("Thing");
}
""")
        rows, _ = self.generate()
        self.assertEqual((rows[0]["body"], rows[2]["body"]), ("done", "done"))
        self.assertEqual(rows[0]["symbol"], "ClassTypeDescriptor<Thing, Base>::getBaseType")
        self.assertEqual(rows[2]["symbol"], "ClassTypeDescriptor<Thing, Base>::create")
        self.assertTrue(all(not rows[i]["body"] for i in (1, 3)))

    def test_descriptor_overrides_cannot_be_credited_to_template(self):
        self.source("Code/BF2/External/BFMeme/TypeDescriptor.h", """
template<class T, class Base> class ClassTypeDescriptor {
    TypeDescriptor* getBaseType() { return Base::getClassType(); }
    T* create() { return new T; }
};
""")
        self.source("Code/BF2/Menu/Thing.cpp", """
// BF2.exe 0x00401000 create; BF2.exe 0x00401010 getBaseType.
class Derived : public ClassTypeDescriptor<Thing, Base> {
    Thing* create() override { return nullptr; }
    TypeDescriptor* getBaseType() override;
};
class ConstructorAnnotated : public ClassTypeDescriptor<Other, Base> {
    // BF2.exe 0x00401020 create; BF2.exe 0x00401030 getBaseType.
    ConstructorAnnotated() : ClassTypeDescriptor<Other, Base>("Other") {}
    Other* create() override { return nullptr; }
    TypeDescriptor* getBaseType() override;
};
""")
        rows, _ = self.generate()
        self.assertTrue(all(not row['body'] for row in rows[:4]))

    def test_server_twin_never_replaces_existing_evidence(self):
        for i, r in enumerate(self.rows):
            r.update(kind="same", server=f"0x0050{0x1000 + i * 16:04X}")
        self.source("Code/BF2/Game/F.cpp", """
// PE 0x00401000.
void cited() {}
// PE 0x00401010.
void stopped() { /* [FRONTIER] */ std::abort(); }
// PE 0x00401020. [CHOSEN, not recovered]
void chosen() {}
// w32ded 0x00501060.
void dedicated() {}
""")
        self.rows[3].update(symbol="direct()")
        self.server = [dict(symbol="direct()", file="Code/BF2/Game/F.cpp", status="done", evidence=""),
                       dict(symbol="mapped()", file="Code/BF2/Game/F.cpp", status="stop", evidence="")]
        write_csv(self.directory / "names.csv", ["image", "address", "symbol"],
                  [dict(image="BF2.exe", address=self.rows[4]["address"], symbol="mapped()")])
        self.rows[5].update(status="deliberate", file="Code/BF2/Game/F.cpp")
        classified = [dict(address=self.rows[i]["address"], body=b, evidence=e, library=lib)
                      for i, b, e, lib in ((7, "generated", "init-table", ""),
                                           (8, "library", "reviewed-body", "stl"))]
        with mock.patch.object(bodies.effects, "classify", return_value=classified), \
                mock.patch.object(bodies.console, "source_claims", return_value=(
                    {int(self.rows[9]["address"], 16): [("done", "Code/BF2/Game/F.cpp", "console")]}, [], [])):
            rows, summary = self.generate()
        self.assertEqual([r["evidence"] for r in rows],
                         ["pe-citation"] * 3 + ["server-symbol", "name-map", "review", "ded-citation",
                                                "init-table", "reviewed-body", "console-source"])
        self.assertEqual([r["body"] for r in rows],
                         ["done", "stop", "chosen", "done", "stop", "chosen", "done", "generated", "library", "done"])
        self.assertTrue(all(not r["via"] for r in rows))
        self.assertIn("| server-twin | 0 | 0 | 0 |", summary)

    def test_inventory_artifact_remains_separate_from_recovered_and_generated(self):
        self.rows[0].update(kind="same", server="0x00501000")
        artifact = dict(address=self.rows[0]["address"], body="artifact",
                        evidence="reviewed-non-entry", library="")
        with mock.patch.object(bodies.effects, "classify", return_value=[artifact]):
            rows, summary = self.generate()
        self.assertEqual((rows[0]["body"], rows[0]["evidence"]),
                         ("artifact", "reviewed-non-entry"))
        self.assertIn("count as neither recovered nor generated", summary)
        self.assertIn("| reviewed-non-entry | 1 | 10 | 1 |", summary)

    def test_verified_fallback_refuses_failures_and_passes_only_fallback_rows(self):
        for r in self.rows[:3]:
            r.update(kind="same", server="0x00501000")
        self.source("Code/BF2/Game/F.cpp", "// PE 0x00401000.\nvoid f() {}\n")
        with mock.patch.object(bodies.server_twins, "verify", return_value={
                self.rows[2]["address"]: "masked bytes or masks differ"}) as verify:
            rows, summary = self.generate(verify_twins=True)
        self.assertEqual(verify.call_args.args, (self.root, self.rows[1:3]))
        self.assertEqual(rows[0]["evidence"], "pe-citation")
        self.assertEqual(rows[1]["evidence"], "server-twin")
        self.assertEqual((rows[2]["body"], rows[2]["evidence"], rows[2]["via"]), ("", "", ""))
        self.assertIn("all 2 fallback candidates checked; 1 passed, 1 refused", summary)
        self.assertIn("| masked bytes or masks differ | 1 |", summary)
        self.assertIn("| server-twin | 1 | 10 | 1 |", summary)

    def test_vendor_definition_is_library_even_with_final_server_body(self):
        self.rows[0]["symbol"] = "fixture_library_function()"
        self.server = [dict(symbol="fixture_library_function()", status="done", evidence="fixture",
                            file="Code/BF2/External/zlib-1.2.3/fixture.c")]
        result, _ = self.generate()
        self.assertEqual((result[0]["body"], result[0]["library"]), ("library", "zlib"))

    def test_cached_operand_proofs_include_minor_and_diff_candidates(self):
        for row, kind in zip(self.rows[:2], ('minor', 'diff')):
            row.update(kind=kind, server='0x00501000')
        def saved(root, candidates, ledger, routes):
            routes.update({r['address']: 'compiler-variant-twin' for r in candidates})
            return {}
        with mock.patch.object(bodies.server_twins, 'saved', side_effect=saved) as lookup:
            rows, _ = self.generate()
        self.assertEqual(lookup.call_args.args[1], self.rows[:2])
        self.assertTrue(all(r['body'] == 'done' and r['evidence'] == 'compiler-variant-twin'
                            for r in rows[:2]))

    def test_unverified_sampled_name_does_not_supply_a_body(self):
        self.rows[0].update(symbol="Fixture::run()", status="skipped", kind="diff")
        self.server = [dict(symbol="Fixture::run()", status="done", evidence="fixture", file="Code/BF2/Game/F.cpp")]
        result, _ = self.generate()
        self.assertEqual(result[0]["body"], "")

    def test_pe_claims_not_callees_or_data_and_multi_address_lists(self):
        self.source("Code/BF2/Game/F.cpp", """
// PE 0x00401000: calls PE 0x00401010.
void f() {}
// PE 0x00401020, 0x00401030.
void g() {}
// ELF 0x00401040; bf2_w32ded.exe 0x00401050.
void h() {}
// PE off_00401060; PE +0x00401070.
void data() {}
""")
        rows, _ = self.generate()
        self.assertEqual([r["body"] for r in rows[:8]], ["done", "", "done", "done", "", "", "", ""])
        self.assertEqual(rows[0]["evidence"], "pe-citation")

    def test_renderer_own_address_does_not_claim_incidental_executable_citation(self):
        self.renderer = [dict(image="RendDX9.dll", address="0x10001000")]
        self.source("Code/BF2/Geom/F.cpp", "// PE 0x10001000; calls BF2.exe 0x00401000.\nvoid f() {}\n")
        rows, _ = self.generate()
        self.assertEqual(rows[0]["body"], "")

    def test_first_address_claim_precedes_another_definitions_extra_claim(self):
        self.source("Code/BF2/Game/A.cpp", "// PE 0x00401010, 0x00401000. [CHOSEN, not recovered]\nvoid a() {}\n")
        self.source("Code/BF2/Game/Z.cpp", "// PE 0x00401000.\nvoid z() {}\n")
        rows, summary = self.generate()
        self.assertEqual(rows[0]["file"], "Code/BF2/Game/Z.cpp")
        self.assertEqual(rows[0]["body"], "done")
        self.assertIn("pe-citation: chosen", summary)

    def test_server_exact_symbols_final_statuses_and_extra_columns(self):
        statuses = ("done", "chosen", "stop", "generated", "library", "future-final", "todo", "skip")
        for i, status in enumerate(statuses):
            self.rows[i]["symbol"] = f"dice::f{i}()"
            self.server.append(dict(symbol=f"dice::f{i}()", file="Code/BF2/F.cpp", status=status, evidence="any"))
        rows, summary = self.generate()
        self.assertEqual([r["body"] for r in rows[:8]], [*statuses[:6], "", ""])
        self.assertIn("future-final", summary)
        self.assertTrue(all(r["evidence"] == "server-symbol" for r in rows[:6]))

    def test_dedicated_citations_require_explicit_image(self):
        for i in range(4):
            self.rows[i]["server"] = f"0x0050{0x1000 + 16 * i:04X}"
        self.source("Code/BF2/Game/F.cpp", """
// bf2_w32ded.exe 0x00501000: dedicated function.
void f() {}
// w32ded 0x00501010, 0x00501020.
void g() {}
// PE 0x00501030: unqualified PE is not a dedicated citation.
void h() {}
""")
        rows, text = self.generate()
        self.assertEqual([r["body"] for r in rows[:4]], ["done", "done", "done", ""])
        self.assertEqual(rows[1]["evidence"], "ded-citation")
        self.assertIn("| ded-citation | 3 |", text)

    def test_name_map_after_server_symbol_preserves_future_statuses(self):
        self.rows[0]["symbol"] = "direct()"
        self.server = [dict(symbol="direct()", file="Code/BF2/D.cpp", status="done", evidence=""),
                       dict(symbol="mapped()", file="Code/BF2/M.cpp", status="future-final", evidence="")]
        write_csv(self.directory / "names.csv", ["image", "address", "symbol"],
                  [dict(image="BF2.exe", address=r["address"], symbol="mapped()") for r in self.rows[:2]])
        write_csv(self.directory / "names-candidates.csv", ["image", "address", "symbol"],
                  [dict(image="BF2.exe", address=self.rows[2]["address"], symbol="mapped()")])
        rows, text = self.generate()
        self.assertEqual(rows[0]["evidence"], "server-symbol")
        self.assertEqual((rows[1]["body"], rows[1]["evidence"]), ("future-final", "name-map"))
        self.assertEqual(rows[2]["body"], "")
        self.assertIn("future-final", text)

    def test_stops_chosen_macros_and_resolved_header_declarations(self):
        self.source("Code/BF2/Game/F.h", """
class F {
public:
// PE 0x00401000.
void f();
// PE 0x00401040.
void absent();
};
""")
        self.source("Code/BF2/Game/F.cpp", """
void F::f() {}
// PE 0x00401010. [CHOSEN, not recovered]
void chosen() {}
// PE 0x00401020.
void stopped() { /* [FRONTIER] */ std::abort(); }
#define BF2_BIND(name) void name() {}
// PE 0x00401030.
BF2_BIND(binding)
""")
        rows, _ = self.generate()
        self.assertEqual([r["body"] for r in rows[:5]], ["done", "chosen", "stop", "done", ""])

    def test_console_owner_rejects_numbered_class_from_another_tu(self):
        symbol = "dice::(anonymous namespace)::ConsoleClass147::executeObjectMethod()"
        self.server = [dict(symbol=symbol, file="Code/BF2/Other.cpp", status="done", evidence="")]
        write_csv(self.directory / "names.csv", ["image", "address", "symbol"],
                  [dict(image="BF2.exe", address=r["address"], symbol=symbol) for r in self.rows[:2]])
        claims = {int(self.rows[0]["address"], 16): [("done", "Code/BF2/Heightmap.cpp", "heightmap.run")],
                  int(self.rows[1]["address"], 16): [("done", "Code/BF2/Other.cpp", "other.run")]}
        with mock.patch.object(bodies.console, "source_claims", return_value=(claims, [], [])):
            rows, _ = self.generate()
        self.assertEqual((rows[0]["evidence"], rows[0]["file"]),
                         ("console-source", "Code/BF2/Heightmap.cpp"))
        self.assertEqual((rows[1]["evidence"], rows[1]["file"]),
                         ("name-map", "Code/BF2/Other.cpp"))

    def test_precedence_and_conflicts_are_reported(self):
        self.rows[0].update(symbol="f()", kind="lib", server="0x00501000")
        self.server = [dict(symbol="f()", file="Code/BF2/F.cpp", status="chosen", evidence="")]
        self.source("Code/BF2/Game/F.cpp", """
// PE 0x00401000.
void f() {}
// bf2_w32ded.exe 0x00501000.
void stop() { /* [FRONTIER] */ std::abort(); }
""")
        rows, summary = self.generate()
        self.assertEqual((rows[0]["body"], rows[0]["evidence"]), ("done", "pe-citation"))
        self.assertIn("1 client functions have differing candidates", summary)
        for text in ("pe-citation: done", "server-symbol: chosen", "ded-citation: stop", "kind-lib: library"):
            self.assertIn(text, summary)

    def test_excludes_test_and_archive_bodies(self):
        for directory in ("Tests", "Archive", "Build"):
            self.source(f"Code/{directory}/F.cpp", "// PE 0x00401000.\nvoid f() {}\n")
        rows, summary = self.generate()
        self.assertEqual(rows[0]["body"], "")
        self.assertIn("Untied: 10 functions / 100 retail bytes", summary)

    def test_recovered_fatal_paths_are_written_bodies(self):
        self.source("Code/BF2/Core/Debug.cpp", """
// BF2.exe 0x00401000.
void fatalCallback() { report(); std::abort(); }
// BF2.exe 0x00401010.
void breakpointCallback() { report(); __debugbreak(); }
// BF2.exe 0x00401020.
void missing() { /* [FRONTIER] */ report(); std::abort(); }
// BF2.exe 0x00401030.
// [FRONTIER] The caller remains unwritten; this consumer is complete.
void recoveredConsumer() { consume(); }
""")
        rows, _ = self.generate()
        self.assertEqual([r['body'] for r in rows[:4]], ['done', 'done', 'stop', 'done'])

    def test_falcon_archive_only_ties_exact_removed_definitions_as_chosen(self):
        path = "Code/Archive/NovintFalcon/IO/Input/FalconDevice.cpp"
        for r, address in zip(self.rows, ("0x006A4CE0", "0x006A52A0", "0x006A5C90", "0x006A51D0")):
            r["address"] = address
        self.rows.sort(key=lambda r: int(r["address"], 16))
        self.source(path, """
// BF2.exe 0x006A4CE0.
bool FalconDevice::getNextInput() { return false; }
// BF2.exe 0x006A52A0.
void FalconDevice::updateCurrentState(float dt) {}
// BF2.exe 0x006A5C90.
void FalconDevice::update(float dt) {}
// BF2.exe 0x006A51D0.
bool FalconDevice::init() { return false; }
""")
        rows, _ = self.generate()
        by_address = {r["address"]: r for r in rows}
        for address in ("0x006A4CE0", "0x006A52A0", "0x006A5C90"):
            self.assertEqual((by_address[address]["body"], by_address[address]["file"]), ("chosen", path))
        self.assertEqual(by_address["0x006A51D0"]["body"], "")
        # Every admitted archive entry still requires the attested name.
        original_rows = self.rows
        for address, signature in (("0x006A4EF0", "bool FalconDevice::init()"),
                                   ("0x006A51D0", "FalconDevice::FalconDevice()"),
                                   ("0x006A4CC0", "float FalconDevice::readAxis(int axis, bool scaled) const"),
                                   ("0x006A5270", "int FalconDevice::release()")):
            self.rows = [dict(original_rows[0], address=address)]
            self.source(path, f"// BF2.exe {address}.\n{signature} {{}}\n")
            rows, _ = self.generate()
            selected = next(r for r in rows if r["address"] == address)
            self.assertEqual((selected["body"], selected["file"]), ("chosen", path))
        self.rows = original_rows
        self.source(path, "// BF2.exe 0x006A52A0.\nvoid FalconDevice::wrongName() {}\n")
        rows, _ = self.generate()
        self.assertTrue(all(not r["body"] for r in rows))

    def test_header_claim_finds_definition_in_file_without_any_citations(self):
        self.source("Code/BF2/Game/F.h", "class F {\n// PE 0x00401000.\nvoid f();\n};\n")
        self.source("Code/BF2/Game/F.cpp", "void F::f() {}\n")
        rows, _ = self.generate()
        self.assertEqual(rows[0]["file"], "Code/BF2/Game/F.cpp")
        self.assertEqual(rows[0]["body"], "done")

    def test_repeated_output_and_read_only_check(self):
        self.rows[0]["kind"] = "lib"
        self.generate()
        args = ["--root", str(self.root)]
        self.assertEqual(bodies.main(args), 0)
        outputs = [self.directory / name for name in ("bodies.csv", "bodies-summary.md")]
        before = [p.read_bytes() for p in outputs]
        self.assertEqual(bodies.main(args), 0)
        self.assertEqual(before, [p.read_bytes() for p in outputs])
        self.assertEqual(bodies.main([*args, "--check"]), 0)
        self.source("Code/BF2/Game/F.cpp", "// PE 0x00401010.\nvoid f() {}\n")
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(bodies.main([*args, "--check"]), 1)
        self.assertEqual(before, [p.read_bytes() for p in outputs])

    def test_review_is_last_and_requires_a_present_file(self):
        self.rows[0].update(status="present", file="Code/BF2/Game/A.cpp")
        self.rows[1].update(status="present", file="")
        self.rows[2].update(status="deliberate", file="")
        self.rows[3].update(status="deliberate", file="Code/BF2/Game/A.cpp")
        self.source("Code/BF2/Game/A.cpp", "// PE 0x00401030.\nvoid f() {}\n")
        rows, summary = self.generate()
        self.assertEqual([(r["body"], r["evidence"]) for r in rows[:4]],
                         [("done", "review"), ("", ""), ("chosen", "review"), ("done", "pe-citation")])
        self.assertIn("not a mechanical binary tie", summary)

    def test_near_two_sided_distance_missing_files_and_runs(self):
        rows = [dict(address=f"0x{a:08X}", size="10", body=b, file=f, near="")
                for a, b, f in ((0, "done", "Code/BF2/Game/A.cpp"), (4096, "", ""),
                                (8192, "done", "Code/BF2/Menu/B.cpp"), (8193, "", ""))]
        bodies.add_near(rows)
        self.assertEqual(rows[1]["near"], "Code/BF2/Game/A.cpp;Code/BF2/Menu/B.cpp")
        self.assertEqual(bodies.near_directory(rows[1]), "Code/BF2/Game + Code/BF2/Menu")
        self.assertEqual(rows[3]["near"], "")
        rows[0]["address"] = "0x00000001"
        rows[1]["address"] = "0x00000000"
        bodies.add_near(rows)
        self.assertEqual(rows[1]["near"], "")
        self.assertEqual([len(rs) for rs in bodies.untied_runs(rows)], [1, 1])


if __name__ == "__main__":
    unittest.main()
