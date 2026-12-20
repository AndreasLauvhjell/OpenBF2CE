from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
import unittest
import json
import hashlib
from unittest.mock import patch

import library_source_sites as check


class LibrarySourceSites(unittest.TestCase):
    def test_continued_directive_preserves_source_lines(self):
        text = ('#if defined(_MSC_VER) && !defined(_M_IX86) \\\n'
                '    && !defined(BF2_TEST_SOFT_EXTENDED)\n'
                'int clientOnly;\n#endif\n'
                'auto value = bf2x87::libExpf(1);\n')
        view = check.native_view(text)
        self.assertEqual(len(view), len(text.splitlines()))
        self.assertIn('libExpf', view[4])

    def test_engine_shared_status_retains_ai_failures(self):
        ai = "Code/BF2/AI/AIDLL/AI/Example.cpp:12: explicit Real to float"
        interface = "Code/BF2/AI/AIInterface/Example.cpp:13: missing exact ELF call citation"
        engine = "Code/BF2/Math/Mat4.cpp:14: explicit Real to float"
        self.assertEqual(check.failure_status([]), (0, 0, 0))
        self.assertEqual(check.failure_status([ai, interface]), (1, 0, 2))
        self.assertEqual(check.failure_status([ai, interface], True), (2, 0, 2))
        self.assertEqual(check.failure_status([ai, engine], True), (1, 1, 1))
        for unattributed in ("libaidll.so: imports host library function erff",
                             "image fact function membership differs: ('libaidll.so', 123)",
                             "inventory call has no active source mapping: ('bf2', 123)"):
            self.assertEqual(check.failure_status([ai, unattributed], True), (1, 1, 1))

    def site(self, suffix=""):
        return dict(file="Code/BF2/example.cpp", library_function="sinf", ordinal="1",
                    helper="libSinf" + suffix, suffix=suffix, line=12, active=True)

    def row(self, consumption="live-arithmetic"):
        return dict(image="bf2", call_address="0x08123456", library_function="sinf", consumption_class=consumption)

    def mapping(self):
        return dict(file="Code/BF2/example.cpp", library_function="sinf", ordinal="1",
                    image="bf2", call_address="0x08123456", note="instruction path")

    def test_live_stored_rejected(self):
        self.assertIn("live inventory", check.width_error(self.site("Stored"), self.row()))

    def test_stored_extended_rejected(self):
        self.assertIn("stored-float helper", check.width_error(self.site(), self.row("stored-float")))

    def test_mixed_live_stored_rejected(self):
        self.assertIsNotNone(check.width_error(self.site("Stored"), self.row("live-compare; stored-float")))

    def test_missing_mapping_rejected(self):
        errors, _ = check.audit([self.row()], [], [self.site()])
        self.assertEqual(len(errors), 2)
        self.assertIn("no source mapping", errors[0])

    def test_inventory_cannot_be_hidden_by_removing_source_and_mapping(self):
        errors, _ = check.audit([self.row()], [], [])
        self.assertEqual(len(errors), 1)
        self.assertIn("inventory call has no active source mapping", errors[0])

    def test_invalid_address_rejected(self):
        errors, _ = check.audit([], [self.mapping()], [self.site()])
        self.assertEqual(len(errors), 1)
        self.assertIn("no inventory row", errors[0])

    def test_join(self):
        errors, covered = check.audit([self.row()], [self.mapping()], [self.site()])
        self.assertEqual(errors, [])
        self.assertEqual(covered, {("bf2", "0x08123456")})

    def test_inactive_arm_ignored(self):
        site = self.site("Stored")
        site["active"] = False
        self.assertEqual(check.audit([], [], [site]), ([], set()))

    def test_inactive_arm_does_not_cover_inventory(self):
        site = self.site()
        site["active"] = False
        errors, covered = check.audit([self.row()], [self.mapping()], [site])
        self.assertEqual(len(errors), 1)
        self.assertEqual(covered, set())

    def test_immediate_store_width(self):
        self.assertEqual(check.immediate_store("bf2x87::store( "), "float")
        self.assertEqual(check.immediate_store("static_cast<double>("), "double")
        self.assertIsNone(check.immediate_store("bf2x87::store(bf2x87::mul("))
        site = self.site()
        site["immediate_store"] = "float"
        self.assertIsNone(check.width_error(site, self.row("stored-float")))

    def test_identity_wrappers_and_local_carriers_do_not_hide_an_immediate_store(self):
        for prefix,suffix in [('store(wide(','));'),('storeDouble(bf2x87::wide(','));'),
                              ('Real r = ', '; out = store(r);'),
                              ('const bf2x87::Real r = wide(', '); out = store(wide(r));')]:
            with self.subTest(prefix=prefix,suffix=suffix):
                width=check.immediate_store(prefix,suffix)
                self.assertIn(width,('float','double'))
                site=self.site(); site['immediate_store']=width
                self.assertIn('live inventory',check.width_error(site,self.row()))
        self.assertIsNone(check.immediate_store('Real r = ', '; out = store(mul(r,wide(x)));'))
        self.assertIsNone(check.immediate_store('Real r = ', '; out = store(r); x = mul(r,r);'))

    def test_host_call_patterns(self):
        self.assertIsNotNone(check.HOST.search("std::sin(x)"))
        self.assertIsNotNone(check.HOST.search("cosf(x)"))
        self.assertIsNotNone(check.HOST.search("double (*volatile logarithm)(double) = &std::log;"))
        self.assertIsNone(check.HOST.search("renddx9abi::logf(x)"))

    def test_policy_helper_extent_does_not_hide_following_function(self):
        text = "float turnRatePE(float x) {\n if (x) { x = 2; }\n return x;\n}\nfloat turnRateELF(float x) { return x; }\n"
        self.assertEqual(check.function_lines(text, "turnRatePE"), {1, 2, 3, 4})


class RepositoryJoin(unittest.TestCase):
    """The committed tree, its source map and the inventory join without failures,
    and a wrong site seeded into a copy of a committed file is rejected."""

    @classmethod
    def setUpClass(cls):
        cls.inventory = check.read_table(check.ROOT / "docs/tracks/bf2/library-returns.csv")
        cls.mapping = check.read_table(check.ROOT / "docs/tracks/bf2/library-source-sites.csv")
        cls.rows = {(r["image"], r["call_address"].lower()): r for r in cls.inventory}
        cls.sources, cls.host_errors = check.collect()
        cls.by_key = {}
        for entry in cls.mapping:
            if entry["call_address"]:
                cls.by_key.setdefault((entry["file"], entry["library_function"], entry["ordinal"]), []).append(entry)

    def classes(self, site):
        return {self.rows[(e["image"], e["call_address"].lower())]["consumption_class"]
                for e in self.by_key.get((site["file"], site["library_function"], site["ordinal"]), [])}

    def pick(self, live, suffix):
        for site in self.sources:
            classes = self.classes(site)
            if (site["active"] and site["file"].endswith(".cpp") and site["suffix"] == suffix
                    and not site["immediate_store"] and classes
                    and all(("live-" in c) == live for c in classes)
                    and (live or classes == {"stored-float"})):
                return site
        self.fail("no committed site of the requested class")

    def seeded(self, site, mutate):
        """Audit the committed tree with one file replaced by a mutated copy."""
        source = check.ROOT / site["file"]
        lines = source.read_text().split("\n")
        lines[site["line"] - 1] = mutate(lines[site["line"] - 1])
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / site["file"]
            copy.parent.mkdir(parents=True)
            copy.write_text("\n".join(lines))
            replaced = check.sites(copy, Path(directory))
        others = [s for s in self.sources if s["file"] != site["file"]]
        errors, _ = check.audit(self.inventory, self.mapping, others + replaced)
        return [e for e in errors if e.startswith(site["file"] + ":")]

    def test_committed_join_has_no_failures(self):
        errors, covered = check.audit(self.inventory, self.mapping, self.sources)
        self.assertEqual(errors, [])
        supported = {k for k, r in self.rows.items() if r["library_function"] in check.SUPPORTED}
        self.assertEqual(covered, supported)

    def test_seeded_stored_helper_at_live_site_fails(self):
        site = self.pick(live=True, suffix="")
        token = site["helper"]
        errors = self.seeded(site, lambda line: line.replace(token, token + "Stored", 1))
        self.assertTrue(any("live inventory result uses" in e for e in errors), errors)

    def test_seeded_immediate_store_at_live_site_fails(self):
        site = self.pick(live=True, suffix="")
        token = site["helper"]

        def wrap(line):
            start = line.index(token)
            begin = line.rfind("bf2x87::", 0, start)
            begin = begin if begin >= 0 and begin + len("bf2x87::") == start else start
            end = check.call_end(line, start + len(token))
            return line[:begin] + "bf2x87::store(" + line[begin:end] + ")" + line[end:]

        errors = self.seeded(site, wrap)
        self.assertTrue(any("stored as float at once" in e for e in errors), errors)

    def test_seeded_extended_helper_at_stored_site_fails(self):
        site = self.pick(live=False, suffix="Stored")
        token = site["helper"]
        errors = self.seeded(site, lambda line: line.replace(token, token[:-len("Stored")], 1))
        self.assertTrue(any("requires the stored-float helper" in e for e in errors), errors)

    def test_seeded_host_call_in_dedicated_arm_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Code/BF2/Seeded.cpp"
            path.parent.mkdir(parents=True)
            path.write_text("#if DEDICATED && !defined(_MSC_VER)\nfloat seeded(float x) { return sinf(x); }\n"
                            "#else\nfloat seeded(float x) { return std::sin(x); }\n#endif\n"
                            "float member(Logger& l) { return l.log(1); }\n")
            found = check.host_calls(path, Path(directory))
        self.assertEqual(found, ["Code/BF2/Seeded.cpp:2: host library call sinf"])

    def test_stored_first_needs_a_named_store(self):
        site = dict(file="Code/BF2/example.cpp", library_function="sinf", ordinal="1", helper="libSinf",
                    suffix="", line=3, active=True, immediate_store="float")
        row = dict(image="bf2", call_address="0x08123456", library_function="sinf",
                   consumption_class="live-arithmetic")
        entry = dict(file=site["file"], library_function="sinf", ordinal="1", image="bf2",
                     call_address="0x08123456", note="instruction path")
        errors, _ = check.audit([row], [entry], [site])
        self.assertEqual(len(errors), 1)
        notices = []
        entry["note"] = "stored-first: 0812345B fstps -0x10(%ebp) first."
        facts = [dict(image="bf2", call_address=row["call_address"], function_address="0x08123400",
                      function_end="0x08123500", first_address="0x0812345B", first_operation="fstps")]
        errors, _ = check.audit([row], [entry], [site], notices, facts)
        self.assertEqual(errors, [])
        self.assertEqual(len(notices), 1)

    def test_imported_library_functions(self):
        output = "                 U _sinf\n                 U _fmodf\n         U powf@GLIBC_2.0\n U _sqrt\n U _logf\n"
        self.assertEqual(check.library_imports(output), ["_sinf", "powf@GLIBC_2.0", "_logf"])

    def test_stored_first_requires_the_same_source_width(self):
        site = dict(file="Code/BF2/example.cpp", library_function="sinf", ordinal="1", helper="libSinf",
                    suffix="", line=3, active=True, immediate_store="float")
        row = dict(image="bf2", call_address="0x08123456", library_function="sinf",
                   consumption_class="live-arithmetic")
        entry = dict(file=site["file"], library_function="sinf", ordinal="1", image="bf2",
                     call_address=row["call_address"], note="stored-first: 0812345B fstpl")
        facts = [dict(image="bf2", call_address=row["call_address"], function_address="0x08123400",
                      function_end="0x08123500", first_address="0x0812345B", first_operation="fstpl")]
        errors, _ = check.audit([row], [entry], [site], facts=facts)
        self.assertTrue(any("first image store is double" in error for error in errors), errors)
        site["immediate_store"] = "double"
        self.assertEqual(check.audit([row], [entry], [site], facts=facts)[0], [])

    def test_wrapping_a_wrong_width_stored_helper_cannot_hide_it(self):
        for consumption, suffix, width in (("stored-float", "StoredDouble", "float"),
                                           ("stored-double", "Stored", "double")):
            site = dict(library_function="sinf", helper="libSinf" + suffix,
                        suffix=suffix, immediate_store=width)
            self.assertIsNotNone(check.width_error(site, dict(consumption_class=consumption)))


class WrongSiteSeeds(unittest.TestCase):
    """Each kind of wrong library site found by seeding the committed tree must fail."""

    @classmethod
    def setUpClass(cls):
        cls.inventory = check.read_table(check.ROOT / "docs/tracks/bf2/library-returns.csv")
        cls.mapping = check.read_table(check.ROOT / "docs/tracks/bf2/library-source-sites.csv")
        cls.sources, _ = check.collect()

    def compiles(self, statement):
        compiler = shutil.which("c++")
        if compiler is None:
            self.skipTest("no C++ compiler")
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "seed.cpp"
            source.write_text('#include "Code/BF2/Platform/X87Compat.h"\n'
                              "struct Member { float value; };\n"
                              "float seeded(float x, Member& member) { " + statement + " return 0; }\n")
            result = subprocess.run([compiler, "-fsyntax-only", "-std=gnu++14", "-DDEDICATED=1",
                                     "-DBF2_PLATFORM_POSIX", "-include", str(check.ROOT / "Code/BF2/Core/BuildConfig.h"),
                                     "-I", str(check.ROOT), str(source)],
                                    capture_output=True, text=True)
        return result.returncode == 0

    def test_seeds_1_to_3_narrowing_a_library_result_does_not_compile(self):
        if platform.machine() not in ("x86_64", "AMD64", "i386", "i686"):
            self.skipTest("the native extended arm is x87-only")
        self.assertTrue(self.compiles("const float kept = bf2x87::store(bf2x87::libSinf(x)); (void)kept;"))
        self.assertFalse(self.compiles("const float s = bf2x87::sub(bf2x87::wide(1.0f), bf2x87::libExpf(x));"))
        self.assertFalse(self.compiles("float sine; sine = bf2x87::libSinf(x);"))
        self.assertFalse(self.compiles("member.value = bf2x87::libSinf(x);"))

    def test_seed_4_fabricated_stored_first_address_fails(self):
        mapping = [dict(row) for row in self.mapping]
        for row in mapping:
            if row["call_address"] == "0x0835A9EB":
                row["note"] = "stored-first: 00000000 fstps fabricated"
        errors, _ = check.audit(self.inventory, mapping, self.sources)
        self.assertTrue(any("stored-first:" in e for e in errors), errors)
        self.assertIsNotNone(check.stored_first_problem("stored-first: 00000000 fstps", "0x0835A9EB"))
        self.assertIn("after anchor", check.stored_first_problem(
            "stored-first: 0835B259 fstpl; after 0835B240", "0x0835A9EB"))

    def test_seed_5_host_call_in_a_file_without_helpers_fails(self):
        relative = "Code/BF2/Game/Objects/Game/AreaObject.cpp"
        with tempfile.TemporaryDirectory() as directory:
            copy = Path(directory) / relative
            copy.parent.mkdir(parents=True)
            copy.write_text((check.ROOT / relative).read_text() + "\n#if DEDICATED && !defined(_MSC_VER)\n"
                            "float seededArea(float x) { return sinf(x) * cosf(x); }\n#endif\n")
            _, host = check.collect(Path(directory))
        self.assertEqual(len([e for e in host if e.startswith(relative)]), 2, host)

    def test_seed_6_every_host_spelling_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Code/BF2/Seeded.cpp"
            path.parent.mkdir(parents=True)
            path.write_text("float f(float x) { return bf2x87::store(bf2x87::libSinf(x)) + __builtin_sinf(x)\n"
                            " + sinl(x) + hypotf(x, x) + exp2f(x) + std::sinh(x); }\n")
            found = check.host_calls(path, Path(directory))
        self.assertEqual([item.rsplit(" ", 1)[1] for item in found], ["sinf", "sinl", "hypotf", "exp2f", "sinh"])

    def test_seed_7_swapped_same_class_ordinals_fail(self):
        mapping = [dict(row) for row in self.mapping]
        for row in mapping:
            if row["file"] == "Code/BF2/Math/Quat.cpp" and row["library_function"] == "sinf" \
                    and row["ordinal"] in ("2", "3"):
                row["ordinal"] = {"2": "3", "3": "2"}[row["ordinal"]]
        cited, _, _, _, tied = check.citation_check(mapping, self.sources)
        ordered, _ = check.order_check(self.inventory, mapping, tied)
        self.assertTrue(cited + ordered, "a swap of two live Quat sites passed")

    def test_committed_citations_and_order(self):
        cited, tied, _, _, keys = check.citation_check(self.mapping, self.sources)
        ordered, _ = check.order_check(self.inventory, self.mapping, keys)
        # AI source annotation is incomplete; the complete guard reports those
        # sites as failures. Never exempt them in the guard itself.
        self.assertEqual([e for e in cited + ordered if not e.startswith(
            ("Code/BF2/AI/AIDLL/", "Code/BF2/AI/AIInterface/"))], [])
        self.assertGreater(tied, 100)

    def test_committed_engine_source_functions_match_original_symbols(self):
        facts = check.read_table(check.ROOT / "docs/tracks/bf2/library-first-consumers.csv")
        errors = check.source_function_errors(self.inventory, self.mapping, self.sources, facts)
        self.assertEqual([e for e in errors if not e.startswith("Code/BF2/AI/")], [])

    def test_cross_function_map_and_citation_swap_still_fails(self):
        facts = check.read_table(check.ROOT / "docs/tracks/bf2/library-first-consumers.csv")
        # Polynom's second and third powf sites are branches of the same image
        # function, so their map-only swap is covered by the citation seed;
        # function identity cannot distinguish those branches on its own.
        for relative, library, ordinals in [("Code/BF2/Math/Mat4.cpp", "cosf", ("6", "7"))]:
            with self.subTest(file=relative):
                mapping = [dict(r) for r in self.mapping if r["file"] == relative and
                           r["library_function"] == library and r["ordinal"] in ordinals and r["image"] == "bf2"]
                self.assertEqual(len(mapping), 2)
                first, second = (r["call_address"] for r in mapping)
                mapping[0]["call_address"], mapping[1]["call_address"] = second, first
                text = (check.ROOT / relative).read_text()
                text = text.replace(first[2:], "ADDRESS_SWAP").replace(second[2:], first[2:]).replace("ADDRESS_SWAP", second[2:])
                with tempfile.TemporaryDirectory() as directory:
                    root = Path(directory)
                    path = root / relative; path.parent.mkdir(parents=True); path.write_text(text)
                    sources = check.sites(path, root)
                    self.assertEqual(check.citation_check(mapping, sources, root)[0], [])
                    errors = check.source_function_errors(self.inventory, mapping, sources, facts)
                self.assertTrue(errors, "the map and citation swap escaped function identity")

    def test_cross_function_swaps_need_exact_citations(self):
        for file, function, first, second in (("Math/Mat4.cpp", "cosf", "6", "7"),
                                               ("Math/Polynom.h", "powf", "2", "3")):
            with self.subTest(file=file):
                mapping = [dict(r) for r in self.mapping]
                for row in mapping:
                    if row["file"] == "Code/BF2/" + file and row["library_function"] == function:
                        row["ordinal"] = {first: second, second: first}.get(row["ordinal"], row["ordinal"])
                errors, *_ = check.citation_check(mapping, self.sources)
                self.assertTrue(any(e.startswith("Code/BF2/" + file + ":") for e in errors), errors)

    def test_missing_citation_is_a_failure(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "Code/BF2/example.cpp"
            path.parent.mkdir(parents=True)
            path.write_text("float f(float x) { return bf2x87::libSinfStored(x); }\n")
            entry = dict(file="Code/BF2/example.cpp", library_function="sinf", ordinal="1",
                         call_address="0x08123456")
            errors, *_ = check.citation_check([entry], check.sites(path, root), root)
            self.assertTrue(any("missing exact ELF call citation" in e for e in errors))

    def test_paired_trigonometry_imports(self):
        self.assertEqual(check.library_imports(" U ___sincosf_stret\n U ___sincos_stret\n U _fmodf\n U __sincos\n"),
                         ["___sincosf_stret", "___sincos_stret", "__sincos"])

    def test_host_allowlist(self):
        self.assertEqual(check.allowed_host_file("Code/BF2/Geom/Terrain.cpp"), "preprocessed and binary checks")
        self.assertEqual(check.allowed_host_file("Code/BF2/Game/VoipClient/VoipClient.cpp"), "client")
        self.assertIsNone(check.allowed_host_file("Code/BF2/Game/Objects/Game/AreaObject.cpp"))


class ImageFactTests(unittest.TestCase):
    def test_image_derivation_checks_the_enclosing_symbol_and_callee(self):
        import library_image_facts as facts
        body=[(0x1010,'calll','0x80 <sinf@plt>'),(0x1015,'fstps','(%esp)')]
        entry=dict(image='bf2',call_address='0x1010',enclosing_function_address='0x1000',
                   enclosing_function='Game::first()',library_function='sinf')
        with patch.object(facts,'scan',return_value=({0x1000:(32,32,['Game::first()'],body)},{})):
            self.assertEqual(facts.derive('bf2','unused',[entry])[0]['first_operation'],'fstps')
            with self.assertRaisesRegex(ValueError,'enclosing function symbol differs'):
                facts.derive('bf2','unused',[dict(entry,enclosing_function='Game::second()')])
            with self.assertRaisesRegex(ValueError,'library call identity differs'):
                facts.derive('bf2','unused',[dict(entry,library_function='cosf')])

    def test_non_popping_store_cannot_justify_discarding_the_live_value(self):
        facts = [dict(function_address="0x1000", function_end="0x1100",
                      first_address="0x1015", first_operation="fsts")]
        self.assertIn("does not retire", check.stored_first_problem("stored-first: 00001015 fsts", "0x1010", facts))

    def test_store_after_multiply_and_fabricated_address_fail_without_image(self):
        facts = [r for r in check.read_table(check.ROOT / "docs/tracks/bf2/library-first-consumers.csv")
                 if r["image"] == "bf2" and int(r["call_address"], 16) == 0x081DC369]
        self.assertEqual([(int(r["first_address"], 16), r["first_operation"]) for r in facts], [(0x081DC371, "fmulp")])
        for note in ("stored-first: 081DC373 fstps", "stored-first: 081DC374 fstps",
                     "stored-first: 0816D4E7 fstps; after 0816D4D0"):
            with self.subTest(note=note):
                self.assertIsNotNone(check.stored_first_problem(note, "0x081DC369", facts))

    def test_first_consumer_tracks_stack_load_and_branches(self):
        from library_image_facts import first_consumers
        body = [(0x10, "calll", "0x1"), (0x15, "flds", "(%esp)"), (0x18, "fstps", "(%esp)"),
                (0x1b, "je", "0x22"), (0x1d, "fmuls", "(%esp)"), (0x22, "fstpl", "(%esp)")]
        self.assertEqual(first_consumers(body, 0x10), {(0x1d, "fmuls"), (0x22, "fstpl")})

    def test_saved_facts_cover_inventory_and_function_membership(self):
        facts = check.read_table(check.ROOT / "docs/tracks/bf2/library-first-consumers.csv")
        inventory = check.read_table(check.ROOT / "docs/tracks/bf2/library-returns.csv")
        rows = {(r["image"], int(r["call_address"], 16)): r for r in inventory}
        self.assertEqual({(r["image"], int(r["call_address"], 16)) for r in facts}, set(rows))
        for fact in facts:
            row = rows[(fact["image"], int(fact["call_address"], 16))]
            self.assertEqual(row["library_function"], fact["library_function"])
            self.assertEqual(int(row["enclosing_function_address"], 16), int(fact["function_address"], 16))
            self.assertLess(int(fact["first_address"], 16), int(fact["function_end"], 16))

    def test_saved_facts_match_the_image_derived_fixture(self):
        # Pins every derived field, including operation, first address and end.
        # --image independently re-derives them from the two original images.
        path=check.ROOT/'docs/tracks/bf2/library-first-consumers.csv'
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(),
                         '429912b8d8c347cac8ca39581be12b7631f4900ba971037a376284b94c1e9de8')

    def test_argument_path_evidence_names_the_independently_recorded_image_call(self):
        base = check.ROOT / 'docs/tracks/bf2'
        facts = {(r['image'], int(r['call_address'], 16)): r
                 for r in check.read_table(base / 'library-first-consumers.csv')}
        inventory = {(r['image'], int(r['call_address'], 16)): r
                     for r in check.read_table(base / 'library-returns.csv')}
        paths = check.read_table(base / 'library-argument-paths.csv')
        seen = set()
        for row in paths:
            key = row['image'], int(row['call_address'], 16)
            self.assertNotIn(key, seen)
            seen.add(key)
            fact, original = facts[key], inventory[key]
            self.assertEqual(int(row['function_address'], 16), int(fact['function_address'], 16))
            self.assertEqual(row['library_function'], fact['library_function'])
            self.assertEqual(row['image_sha256'], original['image_sha256'])
            self.assertEqual(row['function'], original['enclosing_function'])
            self.assertTrue(row['argument_evidence'].strip())
            self.assertTrue(row['result_evidence'].strip())


class CompilerModeTests(unittest.TestCase):
    """Exercise compiler and binary modes without a configured engine or images."""

    def setUp(self):
        self.compiler = shutil.which("clang++")
        if not self.compiler:
            self.skipTest("Clang is required for the typed AST check")
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.source = self.root / "Code/BF2/Seeded.cpp"
        self.source.parent.mkdir(parents=True)

    def database(self, text):
        import shlex
        self.source.write_text(text)
        command = [self.compiler, "-std=c++14", "-DDEDICATED=1", "-DBF2_PLATFORM_POSIX",
                   "-include", str(check.ROOT / "Code/BF2/Core/BuildConfig.h"), "-Wno-narrowing",
                   "-c", str(self.source), "-o", "CMakeFiles/bf2_engine_objects.dir/seed.cpp.o"]
        entry = dict(command=shlex.join(command), directory=str(self.root), file=str(self.source))
        (self.root / "compile_commands.json").write_text(json.dumps([entry]))
        return entry

    def test_narrowing_detects_explicit_implicit_macros_templates_and_api_types(self):
        header = str(check.ROOT / "Code/BF2/Platform/X87Compat.h")
        expressions = ["static_cast<float>(r)", "(float)r", "float(r)", "static_cast<double>(r)",
                       "(double)r", "double(r)", "r", "static_cast<float>(bf2x87::wide(x))",
                       "(float)bf2x87::rootFloat(r)", "static_cast<float>((long double)bf2x87::libSinf(x))",
                       "(float)(x ? r : bf2x87::wide(x))", "(float)std::min<bf2x87::Real>(r, 1.0L)",
                       "NARROW(r)", "identity<float>(r)"]
        self.database('#include "' + header + '"\n#include <algorithm>\n'
                      '#define NARROW(x) static_cast<float>(x)\n'
                      'template<class T> T identity(long double r) { return (T)r; }\n'
                      'using CoordinateScalar = long double;\n'
                      'void test(float x, CoordinateScalar api) { bf2x87::Real r = bf2x87::wide(x);\n' +
                      "\n".join(f'float a{i} = {e}; (void)a{i};' for i, e in enumerate(expressions)) +
                      '\nfloat fromApi = api; double fromApiDouble = api;\n'
                      'float allowed = bf2x87::store(r); double allowedDouble = bf2x87::storeDouble(r); }\n')
        rows = check.narrowing_sites(self.root, self.root)
        lines = {r["line"] for r in rows}
        for index, expression in enumerate(expressions):
            if "identity" not in expression:  # conversion belongs to the template definition
                self.assertIn(7 + index, lines, expression)
        self.assertTrue(any(r["source_type"] == "CoordinateScalar" for r in rows), rows)
        self.assertTrue(any(r["kind"] == "explicit" for r in rows))
        self.assertTrue(any(r["kind"] == "implicit" for r in rows))
        self.assertNotIn(8 + len(expressions), lines)  # named stores

    def test_preprocessed_host_spellings(self):
        spellings = ["#define S std::sin\nfloat f(float x) { return S(x); }",
                     "float f(float x) { auto p = sinf; return p(x); }",
                     "float f(float x) { double (*p)(double) = std::sin; return p(x); }",
                     "namespace m = std; float f(float x) { return m::sin(x); }",
                     "float f(float x) { float s,c; __sincosf(x,&s,&c); return s; }",
                     "float f(float x) { return bf2x87::sinValue(x); }",
                     "float f(float x) { return std::polar(x,x).real(); }",
                     "float f(float x) { return erff(x) + tgammaf(x); }"]
        for text in spellings:
            with self.subTest(text=text):
                entry = self.database('#include <cmath>\n#include <complex>\n'
                              'extern "C" void __sincosf(float,float*,float*);\n'
                              'namespace bf2x87 { inline long double sinValue(long double x) { return std::sin(x); } }\n' + text)
                self.assertTrue(check.preprocessed_host_calls(self.root, self.root))
                obj = self.root / "host.o"
                check._run(entry, ["-fno-builtin", "-c", "-o", str(obj)])
                self.assertTrue(check.imported_library_functions(obj), text)

    def test_standard_library_template_narrowings_are_not_dropped(self):
        prefix = '#include <algorithm>\n#include <numeric>\n#include <vector>\n#include <functional>\n#include <utility>\n'
        seeds = ['std::fill(d,d+4,r);', 'std::fill_n(d,4,r);',
                 'std::copy(&r,&r+1,d);', 'float result=std::accumulate(&r,&r+1,0.0f);',
                 'std::vector<float> values(&r,&r+1);',
                 'std::function<float()> f=[r]{return r;};',
                 'std::pair<float,float> p(std::make_pair(r,r));']
        for expression in seeds:
            with self.subTest(expression=expression):
                self.database(prefix+'void f(long double r,float* d) { '+expression+' }\n')
                rows = check.narrowing_sites(self.root,self.root)
                self.assertTrue(rows,expression)
                self.assertTrue(any(r.get('definition_file') for r in rows),rows)
                self.assertTrue(any(r.get('definition_file') and r['file']=='Code/BF2/Seeded.cpp'
                                    and r['line']==6 for r in rows),rows)

    def test_system_template_conversion_reports_the_project_instantiation_line(self):
        self.database('#include <algorithm>\nvoid f(float* d,long double r){std::fill(d,d+4,r);}\n')
        rows = check.narrowing_sites(self.root,self.root)
        self.assertTrue(any(r.get('definition_file') and r['file']=='Code/BF2/Seeded.cpp' and
                            r['line']==2 for r in rows),rows)

    def test_only_named_store_functions_are_exempt_in_the_helper_header(self):
        header=self.source.parent/'Platform/X87Compat.h'
        header.parent.mkdir()
        header.write_text('namespace bf2x87 {\ninline float store(long double r) { return (float)r; }\n'
                          'inline double storeDouble(long double r) { return (double)r; }\n'
                          'inline float hidden(long double r) { return (float)r; }\n}\n')
        self.database('#include "Platform/../Platform/X87Compat.h"\n')
        rows=check.narrowing_sites(self.root,self.root)
        self.assertEqual([(r['file'],r['line']) for r in rows],
                         [('Code/BF2/Platform/X87Compat.h',4)])

    def test_unused_standard_library_overloads_are_not_instantiations(self):
        self.database('#include <complex>\nvoid f() {}\n')
        self.assertEqual(check.narrowing_sites(self.root,self.root),[])
        self.database('#include <complex>\nstd::complex<float> f(std::complex<long double> r) { return std::complex<float>(r); }\n')
        self.assertTrue(check.narrowing_sites(self.root,self.root))

    def test_used_external_template_narrowing_is_not_exempt(self):
        header=self.source.parent/'External/Conversion.h'
        header.parent.mkdir()
        header.write_text('template<class T> float externalCast(T value) { return value; }\n')
        self.database('#include "External/Conversion.h"\nfloat f(long double value) { return externalCast(value); }\n')
        rows=check.narrowing_sites(self.root,self.root)
        self.assertTrue(any(r.get('definition_file','').endswith('/External/Conversion.h') for r in rows),rows)

    def test_external_attribute_macro_does_not_hide_an_unused_project_body(self):
        header=self.source.parent/'External/Attributes.h';header.parent.mkdir()
        header.write_text('#define ATTR __attribute__((always_inline))\n')
        self.database('#include "External/Attributes.h"\n'
                      'ATTR float hidden(long double value){return (float)value;}\n')
        rows=check.narrowing_sites(self.root,self.root)
        self.assertTrue(any(r['file']=='Code/BF2/Seeded.cpp' and r['line']==2 for r in rows),rows)

    def test_software_extended_build_refuses_a_vacuous_narrowing_pass(self):
        header=str(check.ROOT/'Code/BF2/Platform/X87Compat.h')
        self.database('#define BF2_TEST_SOFT_EXTENDED\n#include "'+header+'"\n')
        with self.assertRaisesRegex(ValueError,'software extended type'):
            check.narrowing_sites(self.root,self.root)

    def test_preprocessor_scans_platform_and_geometry(self):
        for directory in ("Platform/Host", "Geom"):
            with self.subTest(directory=directory):
                self.source = self.root / "Code/BF2" / directory / "Seeded.cpp"
                self.source.parent.mkdir(parents=True, exist_ok=True)
                self.database("#include <cmath>\nfloat seeded(float x) { return std::sin(x); }\n")
                self.assertTrue(check.preprocessed_host_calls(self.root, self.root))

    def test_constant_argument_host_calls_fail_the_dedicated_guard(self):
        seeds = ['float f() { return std::cos(0.25f); }',
                 'float f() { return sinf(1.f) + std::atan2(1.f,2.f); }',
                 'static const float t=std::exp(0.5f); float f(){return t;}',
                 'float f(){return std::pow(2.f,0.5f)+std::log(3.f);}',
                 'std::complex<float> f(){return std::exp(std::complex<float>(0.5f,0.25f));}']
        for seed in seeds:
            self.database('#include <cmath>\n#include <complex>\n' + seed)
            findings = check.preprocessed_host_calls(self.root, self.root)
            self.assertTrue(findings, seed)
            with patch.object(check, "check", return_value=([], set(), [], [])), \
                    patch.object(check, "preprocessed_host_calls", return_value=findings), \
                    patch("sys.argv", ["library_source_sites.py", "--compile-commands", str(self.root)]):
                self.assertEqual(check.main(), 1)

    def test_scalar_names_are_disambiguated_by_their_referenced_declaration(self):
        self.database('#include <cmath>\n'
                      'float coordinate(float y0,float y1){float gamma=y0; y1=y0; return gamma;}\n')
        self.assertEqual(check.preprocessed_host_calls(self.root,self.root), [])

    def test_function_references_and_function_pointer_variables_are_still_host_references(self):
        self.database('#include <cmath>\n'
                      'double (*reference())(double){return ::y0;}\n'
                      'double (*pointer(double (*gamma)(double)))(double){return gamma;}\n')
        findings=check.preprocessed_host_calls(self.root,self.root)
        self.assertTrue(any('y0' in row for row in findings),findings)
        self.assertTrue(any('gamma' in row for row in findings),findings)

    def test_same_line_scalar_shadow_does_not_exempt_a_function_reference(self):
        self.database('#include <cmath>\n'
                      'double mixed(){auto p=y0; {float y0=1; float copy=y0;} return p(1);}\n')
        findings=check.preprocessed_host_calls(self.root,self.root)
        self.assertEqual(len(findings),1,findings)
        self.assertIn('y0',findings[0])

    def test_host_policy_exempts_only_the_named_definition(self):
        header = self.source.parent / 'Platform/X87Compat.h'; header.parent.mkdir()
        header.write_text('inline float sinValue(float x){return std::sin(x);}\n'
                          'inline float hidden(){return std::cos(0.25f);}\n')
        self.database('#include <cmath>\n#include "Platform/X87Compat.h"\nfloat f(){return hidden();}\n')
        findings = check.preprocessed_host_calls(self.root, self.root)
        self.assertEqual(len(findings), 1, findings)
        self.assertIn('X87Compat.h:2:', findings[0])

    def test_nonmath_trace_sinks_and_exponent_accessors_do_not_hide_math(self):
        self.database('#include <cmath>\n'
                      'namespace tv_missile_trace { void log(void*,const char*,const char*,...); }\n'
                      'struct Bits { int exp()const{return 1;} bool zero()const{return !exp();} };\n'
                      'float f(float x){tv_missile_trace::log(nullptr,"tag","value",x);return std::log(x);}\n')
        findings=check.preprocessed_host_calls(self.root,self.root)
        self.assertEqual(len(findings),1,findings)
        self.assertIn('Seeded.cpp:4:',findings[0])

    def test_portable_policy_exemption_does_not_cover_other_definitions_or_callers(self):
        header=self.source.parent/'Math/PortableX87.h';header.parent.mkdir()
        header.write_text('namespace bf2x87 { float sinValue(float);\n'
                          'inline float sine(float x){return sinValue(x);}\n'
                          'inline float hidden(float x){return std::cos(x);}\n}\n')
        self.database('#include <cmath>\n#include "Math/PortableX87.h"\n'
                      'float f(float x){return bf2x87::sinValue(x);}\n')
        findings=check.preprocessed_host_calls(self.root,self.root)
        self.assertEqual(len(findings),2,findings)
        self.assertTrue(any('PortableX87.h:3:' in row for row in findings),findings)
        self.assertTrue(any('Seeded.cpp:3:' in row for row in findings),findings)

    def test_c_complex_constant_math_is_not_an_import_only_check(self):
        self.database('extern "C" __complex__ float cexpf(__complex__ float);\n'
                      '__complex__ float f(){__complex__ float z{};__real__ z=.5f;__imag__ z=.25f;return cexpf(z);}\n')
        findings=check.preprocessed_host_calls(self.root,self.root)
        self.assertTrue(any('Seeded.cpp:2:' in row and 'cexpf' in row for row in findings),findings)

    def test_binary_imports_cover_all_suffix_forms_and_built_objects(self):
        for base in check.MATH_BASES - check.ALLOWED_IMPORTS.keys():
            for suffix in ("", "f", "l", "f_finite", "l_finite", "f_stret", "_stret", "f_r"):
                symbol = "__" + base + suffix
                self.assertEqual(check.library_imports(" U " + symbol), [symbol], symbol)
        entry = self.database('extern "C" float erff(float); extern "C" float tgammaf(float);\n'
                              'extern "C" long double sinl(long double);\n'
                              'float f(float x) { return erff(x) + tgammaf(x) + sinl(x); }\n')
        obj = self.root / "seed.o"
        check._run(entry, ["-fno-builtin", "-c", "-o", str(obj)])
        self.assertEqual({check.import_base(n) for n in check.imported_library_functions(obj)}, {"erf", "tgamma", "sin"})

    def test_compiler_failure_is_not_an_empty_pass(self):
        self.database("#error preprocessing must fail\n")
        with self.assertRaises(ValueError):
            check.preprocessed_host_calls(self.root, self.root)
        with self.assertRaises(ValueError):
            check.narrowing_sites(self.root, self.root)

    def test_cached_ast_is_invalidated_by_a_header_change(self):
        header = self.source.parent / "Value.h"
        header.write_text("using Value = float;\n")
        self.database('#include "Value.h"\nfloat f(Value x) { return static_cast<float>(x); }\n')
        self.assertEqual(check.narrowing_sites(self.root, self.root), [])
        header.write_text("using Value = long double;\n")
        rows = check.narrowing_sites(self.root, self.root)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["source_type"], "Value")

    def test_same_source_is_checked_in_both_dedicated_images(self):
        entry = self.database('float f(float x) { return x; }\n')
        ai = dict(entry, command=entry["command"].replace("bf2_engine_objects", "bf2_aidll"))
        (self.root / "compile_commands.json").write_text(json.dumps([entry, ai]))
        self.assertEqual(len(list(check.dedicated_commands(self.root))), 2)

    def test_empty_compilation_database_cannot_pass(self):
        (self.root / "compile_commands.json").write_text("[]")
        with self.assertRaisesRegex(ValueError, "no dedicated compile commands"):
            check.narrowing_sites(self.root, self.root)
        with self.assertRaisesRegex(ValueError, "no dedicated compile commands"):
            check.preprocessed_host_calls(self.root, self.root)

    def test_compound_assignment_narrowings_are_rejected(self):
        self.database('void f(long double value) { float a=0; double b=0;\n'
                      'a += value;\nb *= value;\na /= value;\n}\n')
        rows = check.narrowing_sites(self.root, self.root)
        self.assertEqual({r["line"] for r in rows}, {2, 3, 4})
        self.assertTrue(all(r["kind"] == "implicit" for r in rows))

    def test_multiline_member_conversion_is_one_narrowing(self):
        self.database('struct Heightmap { long double height(); };\n'
                      'float f(Heightmap* map) { return static_cast<Heightmap*>(map)\n'
                      '    ->height(); }\n')
        rows = check.narrowing_sites(self.root, self.root)
        self.assertEqual(len(rows), 1, rows)
        self.assertEqual((rows[0]["line"], rows[0]["end_line"]), (2, 3))
