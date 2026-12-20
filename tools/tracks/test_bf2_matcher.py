"""Small source/instruction fixtures for additional whole-server evidence rules."""

import copy
import hashlib
import os
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, os.path.dirname(__file__))
import bf2_ledger as bf
import bf2_memory as memory
import anonymous_tu
from test_bf2_ledger import row, symbol


class DefaultedMembers(unittest.TestCase):
    def test_constructor_aliases_report_one_source_conflict_per_signature(self):
        paths = ['Code/BF2/Core/First.cpp', 'Code/BF2/Core/Second.cpp']
        definitions = {p: bf.bl.parse_file(p, text='namespace n { Thing::Thing() {} }') for p in paths}
        symbols = [symbol(n, 'n::Thing::Thing()', fileno=0) for n in (10, 20)]
        with mock.patch.object(bf.srv, 'span_owner', return_value={0: 'Core'}):
            result = bf.srv.analyse(['First.cpp'], symbols, paths=paths,
                                    parser=definitions.__getitem__, whole=True)
        self.assertEqual(1, len(result[3]))
        for path in paths:
            self.assertIn(path, result[3][0])

    def test_inline_members_of_a_separately_defined_nested_class_keep_full_scope(self):
        source = '''namespace n {
        struct Outer { struct Inner; };
        struct Outer::Inner { Inner() {} ~Inner() {} int get() const { return 1; } };
        struct Other { int get() const { return 2; } };
        }'''
        definitions, _, classes = bf.bl.parse_file("Nested.h", text=source)
        self.assertEqual([["Outer", "Inner", "Inner"], ["Outer", "Inner", "~Inner"],
                          ["Outer", "Inner", "get"], ["Other", "get"]],
                         [d["comps"] for d in definitions])
        self.assertIn(("Inner", ["Outer"], "Nested.h", 3), classes)

    def test_both_pools_parse_defaulted_but_not_deleted_or_declared_members(self):
        with tempfile.TemporaryDirectory() as root:
            rel = "Code/BF2/IO/Manager.cpp"
            os.makedirs(os.path.dirname(os.path.join(root, rel)))
            with open(os.path.join(root, rel), "w") as f:
                f.write("namespace n {\nManager::Manager() = default;\n"
                        "Manager::~Manager() = default;\n"
                        "Manager::Manager(int) = delete;\nvoid Manager::missing();\n}")
            with mock.patch.object(bf, "REPO", root), mock.patch.object(bf.bl, "REPO", root), \
                    mock.patch.object(bf.srv, "span_owner", return_value={0: "IO"}):
                parser = lambda r: bf.parse_source(r, bf.bl.parse_file)
                ds = parser(rel)[0]
                self.assertEqual([True, True], [d["defaulted"] for d in ds])
                symbols = [symbol(i, "n::Manager::" + name, fileno=0) for i, name in enumerate(
                    ("Manager()", "~Manager()", "Manager(int)", "missing()"))]
                for whole in (False, True):
                    rs = bf.srv.analyse(["Manager.cpp"], symbols, paths=[rel], parser=parser, whole=whole)[0]
                    self.assertEqual(["done", "done", "todo", "todo"], [r["status"] for r in rs])
                    self.assertEqual(["defaulted-member"] * 2, [r["evidence"] for r in rs[:2]])


class AnonymousMembers(unittest.TestCase):
    def test_generic_match_filters_each_address_by_its_encoded_tu(self):
        paths = ["Code/BF2/IO/First.cpp", "Code/BF2/IO/Second.cpp"]
        definitions = {p: bf.bl.parse_file(p, text="namespace { int helper() { return 1; } }")
                       for p in paths}
        symbols = [dict(symbol(n, "(anonymous namespace)::helper()", fileno=n),
                        mangled="_ZN_GLOBAL__N_IO_%s.cppKEY_helper" % name)
                   for n, name in enumerate(("First", "Second"))]
        with mock.patch.object(bf.srv, "span_owner", return_value={0: "IO", 1: "IO"}):
            for whole in (False, True):
                rows = bf.srv.analyse(["First.cpp", "Second.cpp"], symbols, paths=paths,
                                      parser=definitions.__getitem__, whole=whole)[0]
                self.assertEqual(paths, [r["file"] for r in rows])
                self.assertEqual(["done", "done"], [r["status"] for r in rows])
            definitions[paths[1]] = ([], [], [])
            rows = bf.srv.analyse(["First.cpp", "Second.cpp"], symbols, paths=paths,
                                  parser=definitions.__getitem__, whole=True)[0]
            self.assertEqual("todo", rows[1]["status"])

    def test_scan_rejects_cross_tu_and_multi_key_definition_reuse(self):
        paths = ["Code/BF2/IO/First.cpp", "Code/BF2/IO/Second.cpp"]
        first = dict(addr=1, status="done", inferred=0, file=paths[0],
                     mangled="_ZN_GLOBAL__N_IO_First.cppKEY_helper", why="name %s:1" % paths[0])
        second = dict(first, addr=2, mangled="_ZN_GLOBAL__N_IO_Second.cppKEY_helper")
        with self.assertRaisesRegex(ValueError, "several anonymous TU keys"):
            anonymous_tu.check([first, second], paths)
        second["why"] = "name %s:2" % paths[0]
        with self.assertRaisesRegex(ValueError, "IO_Second.cpp"):
            anonymous_tu.check([second], paths)
        self.assertEqual("Code/BF2/Memory/AllocInfo.cpp", anonymous_tu.source(
            "_ZN_GLOBAL__N_Memory_AllocInfoManager.cppKEY_helper", ["Code/BF2/Memory/AllocInfo.cpp"]))

    def test_embedded_exact_path_allows_weak_members_but_not_basename_guess(self):
        with tempfile.TemporaryDirectory() as root:
            rel = "Code/BF2/Game/Some_File.cpp"
            os.makedirs(os.path.dirname(os.path.join(root, rel)))
            with open(os.path.join(root, rel), "w") as f:
                f.write("namespace n { namespace { struct A { int value() const { return 1; } }; } }")
            r = row("(anonymous namespace)::A::value() const", weak=True,
                    mangled="_ZN_GLOBAL__N_Game_Some_File.cppABC_A_value")
            wrong = dict(r, addr=20, mangled="_ZN_GLOBAL__N_Other_Some_File.cppABC_A_value")
            dtor = row("(anonymous namespace)::A::~A()", weak=True, mangled=r["mangled"])
            with mock.patch.object(bf.bl, "REPO", root):
                bf.bf2_open.match_bodies([r, wrong], [rel], bf.bl.parse_file, {})
            bf.evidence.mark_generated([dtor], [rel], root)
            self.assertEqual(("done", "anonymous-tu"), (r["status"], r["evidence"]))
            self.assertEqual("todo", wrong["status"])
            self.assertEqual(("generated", "implicit-member-tu"), (dtor["status"], dtor["evidence"]))
            self.assertIsNone(bf.bf2_open.anonymous_source(r["mangled"], [rel, "Code/BF2/Game/Some/File.cpp"]))


class MemoryIdentities(unittest.TestCase):
    def fixture(self, body="{}", comment="// PE 0x10001010."):
        d = bf.bl.parse_file("Memory.cpp", text="namespace renamed {\n" + comment +
                             "\nvoid helper(int x) " + body + " }")[0][0]
        elf = SimpleNamespace(data=b"instructions", offset=lambda a: 0)
        r = row("original::Manager::run(int)", addr=10, size=len(elf.data), mangled="original")
        tie = dict(address="0xa", mangled="original", sha256=hashlib.sha256(elf.data).hexdigest(),
                   file="Memory.cpp", source_symbol=memory.signature(d), memory_address="0x10001010")
        return r, elf, d, tie

    def test_explicit_cross_image_identity_has_its_own_evidence(self):
        r, elf, d, tie = self.fixture()
        self.assertEqual([r], memory.match([r], elf, lambda p: ([d], [], []), [tie]))
        self.assertEqual(("done", "memory-image", "Memory.cpp"), (r["status"], r["evidence"], r["file"]))

    def test_elf_only_definition_requires_its_own_address_citation(self):
        r, elf, d, tie = self.fixture(comment='// ELF 0xa: independently recovered POSIX body.')
        tie['memory_address'] = ''
        self.assertEqual([r], memory.match([r], elf, lambda p: ([d], [], []), [tie]))
        self.assertEqual('memory-elf', r['evidence'])
        r, elf, d, tie = self.fixture()
        tie['memory_address'] = ''
        self.assertEqual([], memory.match([r], elf, lambda p: ([d], [], []), [tie]))

    def test_every_identity_component_and_unique_source_body_is_required(self):
        for field, value in (("address", "0xb"), ("mangled", "similar"), ("sha256", "bad"),
                             ("source_symbol", "other::helper(int)"), ("memory_address", "0x10001020")):
            r, elf, d, tie = self.fixture()
            tie[field] = value
            self.assertEqual([], memory.match([r], elf, lambda p: ([d], [], []), [tie]), field)
        r, elf, d, tie = self.fixture()
        self.assertEqual([], memory.match([r], elf, lambda p: ([d, d], [], []), [tie]))
        self.assertEqual([], memory.match([r], SimpleNamespace(data=b"other", offset=lambda a: 0),
                                         lambda p: ([d], [], []), [tie]))

    def test_frontiers_and_chosen_follow_the_pinned_source(self):
        for body, comment, expected in (("{ frontier(); /* [FRONTIER] */ }", "// PE 0x10001010.", "stop"),
                                        ("{}", "// PE 0x10001010. [CHOSEN, not recovered]", "chosen")):
            r, elf, d, tie = self.fixture(body, comment)
            memory.match([r], elf, lambda p: ([d], [], []), [tie])
            self.assertEqual(expected, r["status"])
        r, elf, d, tie = self.fixture()
        r["status"] = "done"
        self.assertEqual([r], memory.match([r], elf, lambda p: ([d], [], []), [tie]))
        self.assertEqual("memory-image", r["evidence"])

    def test_anonymous_helpers_are_pinned_by_tu_despite_a_shared_demangled_name(self):
        elf = SimpleNamespace(data=b"instructions", offset=lambda a: 0)
        rows, ties, definitions = [], [], {}
        for addr, original, current in ((10, "AllocInfoManager", "AllocInfo"),
                                         (20, "Memory", "Memory"),
                                         (30, "TraceInfoManager", "MemoryTrace")):
            rel = "Code/BF2/Memory/%s.cpp" % current
            d = bf.bl.parse_file(rel, text="namespace {\n// ELF 0x%x.\n"
                                 "int get_current_thread_id() { return 1; } }" % addr)[0][0]
            r = row("(anonymous namespace)::get_current_thread_id()", addr=addr,
                    size=len(elf.data), mangled="_ZN_GLOBAL__N_Memory_%s.cppKEY21get_current_thread_idEv" % original)
            # Model the generic match that erased the encoded TU identity.
            r.update(status="done", file="Code/BF2/Memory/AllocInfo.cpp", evidence="")
            rows.append(r)
            ties.append(dict(address=hex(addr), mangled=r["mangled"],
                             sha256=hashlib.sha256(elf.data).hexdigest(), file=rel,
                             source_symbol=memory.signature(d), memory_address=""))
            definitions[rel] = [d]
        parser = lambda p: (definitions[p], [], [])
        self.assertEqual(rows, memory.match(rows, elf, parser, ties))
        self.assertEqual([t["file"] for t in ties], [r["file"] for r in rows])
        self.assertEqual(["memory-elf"] * 3, [r["evidence"] for r in rows])
        # A missing/wrong pinned TU must reopen, never fall back to the first definition.
        definitions[ties[1]["file"]] = definitions[ties[0]["file"]]
        memory.match(rows, elf, parser, ties)
        self.assertEqual(("todo", "", ""), (rows[1]["status"], rows[1]["file"], rows[1]["evidence"]))


class ConsoleOwnership(unittest.TestCase):
    def fixture(self):
        # Function-keyed anonymous namespace: these tests exercise independent
        # TU/list proofs for intentional splits without an encoded source path.
        namespace, cls = "_GLOBAL__N__ZN5Thing3runEv", "ConsoleClass10"
        mangled = "_ZN%d%s%d%s19executeObjectMethodEv" % (len(namespace), namespace, len(cls), cls)
        r = row("(anonymous namespace)::ConsoleClass10::executeObjectMethod()", addr=10, mangled=mangled)
        shape = dict(kind=0, min=0, max=0, dynamic=0, returns=0, active=1, range=0)
        site = dict(file="Code/BF2/Core/Split.cpp", line=100, name="run", prefix="test", shape=shape,
                    macro="BF2_CONSOLE_METHOD_0_STATIC", args=["run", "target"], members={"executeObjectMethod"})
        reg = dict(name="run", prefix="test", tu=0, init=1, instance=2, vtable=3)
        return r, site, {(namespace, 10): reg}, shape

    def match(self, rows, sites, regs, shape):
        ev = bf.evidence
        with mock.patch.object(ev, "load_binary", return_value=(None, {})), \
                mock.patch.object(ev, "registrations", return_value=regs), \
                mock.patch.object(ev, "binary_shape", return_value=shape), \
                mock.patch.object(ev, "source_bindings", return_value=sites):
            return ev.match_consoles(rows, ["Original.cpp", "Unrelated.cpp"], [], "unused", "unused")

    def test_body_tu_anchor_allows_split_file_and_rejects_inferred_or_weak(self):
        for weak, inferred, expected in ((False, 0, "done"), (True, 0, "todo"), (False, 1, "todo")):
            r, site, regs, shape = self.fixture()
            anchor = row("n::Thing::run()", addr=30, mangled="anchor", weak=weak, inferred=inferred,
                         status="done", tu=0, cands=[0], file=site["file"], why="address Split.cpp:5")
            self.match([r, anchor], [site], regs, shape)
            self.assertEqual(expected, r["status"])
        r, site, regs, shape = self.fixture()
        anchor = row("Thing::run()", addr=30, mangled="a", weak=False, inferred=0,
                     status="done", tu=0, cands=[0, 1], file=site["file"], why="name Split.cpp:5")
        self.match([r, anchor], [site], regs, shape)
        self.assertEqual("todo", r["status"])

    def test_conflicting_original_units_and_duplicate_sites_remain_open(self):
        r, site, regs, shape = self.fixture()
        anchors = [row("Thing::run()", addr=30 + tu, mangled="a", weak=False, inferred=0,
                       status="done", tu=tu, cands=[tu], file=site["file"], why="name Split.cpp:5") for tu in (0, 1)]
        report = self.match([r] + anchors, [site], regs, shape)
        self.assertEqual("todo", r["status"])
        self.assertIn("proven FILEs=0/1", report["classes"][0]["reason"])
        anchors.pop()
        report = self.match([r] + anchors, [site, dict(site, line=200)], regs, shape)
        self.assertEqual("todo", r["status"])
        self.assertIn("ambiguous invocations", report["classes"][0]["reason"])

    def test_attached_executor_citation_proves_tu_but_not_target(self):
        r, site, regs, shape = self.fixture()
        site["citations"] = {10}
        report = self.match([r], [site], regs, shape)
        self.assertEqual("console-name", r["evidence"])
        self.assertFalse(report["classes"][0]["target_proved"])
        r.update(status="todo", evidence="")
        site["shape"] = dict(shape, dynamic=1)
        self.match([r], [site], regs, shape)
        self.assertEqual("todo", r["status"])

    def test_marked_shape_difference_keeps_the_rows_open(self):
        r, site, regs, shape = self.fixture()
        site["shape"] = dict(shape, dynamic=1)
        site["difference_marker"] = site["file"] + ":90"
        report = self.match([r], [site], regs, shape)
        self.assertEqual("todo", r["status"])
        self.assertIn("marked difference:", report["classes"][0]["reason"])
        self.assertIn("marker " + site["file"] + ":90", report["classes"][0]["reason"])

    def test_overloaded_virtual_name_does_not_prove_one_specific_operation(self):
        r, site, regs, shape = self.fixture()
        site.update(file="Code/BF2/Core/Original.cpp")
        ev = bf.evidence
        elf = SimpleNamespace(syms=[])
        with mock.patch.object(ev, "load_binary", return_value=(elf, {})), \
                mock.patch.object(ev, "registrations", return_value=regs), \
                mock.patch.object(ev, "binary_shape", return_value=shape), \
                mock.patch.object(ev, "source_bindings", return_value=[site]), \
                mock.patch.object(ev, "receiver_accesses", return_value=({16}, set())), \
                mock.patch.object(ev, "virtual_targets", return_value={
                    (site["file"], site["line"]): ("Receiver", {"run": {16, 20}}, set())}), \
                mock.patch.object(ev, "type_parents", return_value={}):
            report = ev.match_consoles([r], ["Original.cpp"], [], "unused", "unused")
        self.assertEqual("console-name", r["evidence"])
        self.assertFalse(report["classes"][0]["target_proved"])

    def test_name_pass_rejects_wrong_cid_but_does_not_guess_unknown_receivers(self):
        ev = bf.evidence
        r, site, regs, shape = self.fixture()
        site.update(file="Code/BF2/Core/Original.cpp", receiver_type="Right")
        other = dict(site, file="Code/BF2/Core/Split.cpp", receiver_type="Wrong", citations={10})
        elf = SimpleNamespace(syms=[dict(addr=addr, size=4, mangled=name, dem="CID_" + name)
                                   for addr, name in ((100, "Right"), (200, "Wrong"), (300, "Base"))],
                              u32=lambda a: a + 65536)
        funcs = {10: [ev.gc.Insn(10, "movl", "0x64, %eax")]}
        def run():
            with mock.patch.object(ev, "load_binary", return_value=(elf, funcs)), \
                    mock.patch.object(ev, "registrations", return_value=regs), \
                    mock.patch.object(ev, "binary_shape", return_value=shape), \
                    mock.patch.object(ev, "source_bindings", return_value=[site, other]), \
                    mock.patch.object(ev, "virtual_targets", return_value={}), \
                    mock.patch.object(ev, "type_parents", return_value={"Right": {"Base"}}):
                return ev.match_consoles([r], ["Original.cpp"], [], "unused", "unused")
        report = run()
        self.assertEqual("console-name", r["evidence"])
        self.assertEqual(site["file"], r["file"])
        self.assertFalse(report["classes"][0]["target_proved"])
        r.update(status="todo", evidence="")
        site["receiver_type"] = "Base"
        run()
        self.assertEqual("todo", r["status"])
        r.update(status="todo", evidence="")
        site["receiver_type"] = "Right"
        other["receiver_type"] = "unknown_without_CID"
        report = run()
        self.assertEqual("todo", r["status"])
        self.assertIn("ambiguous invocations", report["classes"][0]["reason"])

    def test_same_prefix_in_distinct_default_objects_keeps_distinct_units(self):
        r, site, regs, shape = self.fixture()
        s2 = dict(site, line=200, name="other", prefix_block=200, citations={20})
        site.update(prefix_block=100, citations={10})
        r2 = dict(r, addr=20, mangled=r["mangled"].replace("ConsoleClass10", "ConsoleClass20"))
        r2["info"] = bf.bl.parse_demangled("(anonymous namespace)::ConsoleClass20::executeObjectMethod()")
        key = next(iter(regs))
        regs[(key[0], 20)] = dict(regs[key], name="other", tu=1)
        self.match([r, r2], [site, s2], regs, shape)
        self.assertEqual(["done", "done"], [r["status"], r2["status"]])

    def test_encoded_tu_rejects_an_otherwise_identical_binding_in_another_file(self):
        r, site, regs, shape = self.fixture()
        namespace = "_GLOBAL__N_Core_Original.cppAb1234"
        cls = "ConsoleClass10"
        r["mangled"] = "_ZN%d%s%d%s19executeObjectMethodEv" % (len(namespace), namespace, len(cls), cls)
        regs = {(namespace, 10): next(iter(regs.values()))}
        site["citations"] = {10}
        self.match([r], [site], regs, shape)
        self.assertEqual("todo", r["status"])
        site["file"] = "Code/BF2/Core/Original.cpp"
        self.match([r], [site], regs, shape)
        self.assertEqual("done", r["status"])

    def test_citation_scanner_does_not_attach_unrelated_earlier_comments(self):
        with tempfile.TemporaryDirectory() as root:
            rel = "Code/BF2/Core"
            os.makedirs(os.path.join(root, rel))
            with open(os.path.join(bf.REPO, rel, "ConsoleObjectMacro.h")) as f:
                header = f.read()
            with open(os.path.join(root, rel, "ConsoleObjectMacro.h"), "w") as f:
                f.write(header)
            with open(os.path.join(root, "Split.cpp"), "w") as f:
                f.write('// ELF 0x08050000\nvoid unrelated() {}\n'
                        '// ELF 0x08050010\nBF2_CONSOLE_OBJECT("Test", 1, 0)\n'
                        'BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(first, target, true, "tag")\n'
                        'BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(second, target, true, "tag")\n')
            sites = bf.evidence.source_bindings(["Split.cpp"], root)
        self.assertEqual([{0x08050010}, set()], [s["citations"] for s in sites])

    def test_source_scanner_keeps_image_arms_list_tags_and_explicit_markers(self):
        with tempfile.TemporaryDirectory() as root:
            rel = "Code/BF2/Core"
            os.makedirs(os.path.join(root, rel))
            with open(os.path.join(bf.REPO, rel, "ConsoleObjectMacro.h")) as f:
                header = f.read()
            with open(os.path.join(root, rel, "ConsoleObjectMacro.h"), "w") as f:
                f.write(header)
            with open(os.path.join(root, "Split.cpp"), "w") as f:
                f.write('const char* const tag = "list.tag";\nBF2_CONSOLE_OBJECT("Test", 1, 0)\n'
                        '#if DEDICATED\n// [CHOSEN, not recovered] The metadata registers run differently.\n'
                        'BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(run, target, true, tag)\n'
                        '#else\nBF2_CONSOLE_METHOD_0_STATIC_ACTIVE(run, target, true, tag)\n#endif\n')
            sites = bf.evidence.source_bindings(["Split.cpp"], root)
        self.assertEqual([True, False], [s["dedicated"] for s in sites])
        self.assertEqual(["list.tag", "list.tag"], [s["list_tag"] for s in sites])
        self.assertEqual([2, 2], [s["declaration_line"] for s in sites])
        self.assertEqual("Split.cpp:4", sites[0]["difference_marker"])


class ReceiverTypes(unittest.TestCase):
    def test_value_returning_adapter_retains_its_literal_receiver_query(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "Split.cpp")
            with open(path, "w") as f:
                f.write('std::string adapter() { return static_cast<BundleTemplate*>('
                        'getActiveTemplate(CID_BundleTemplate))->listTemplates(); }')
            sites = [dict(file="Split.cpp", line=1, macro="BF2_CONSOLE_METHOD_0_RET_ACTIVE",
                          args=["listTemplates", "adapter", "std::string", "true", '"tag"'])]
            with mock.patch.object(bf.bl, "REPO", root):
                bf.evidence.virtual_targets(SimpleNamespace(syms=[]), sites, root,
                                            ["Split.cpp"], parser=bf.bl.parse_file)
            self.assertEqual({"BundleTemplate"}, sites[0]["receiver_query_types"])

    def test_pure_secondary_interface_forwarder_retains_the_concrete_cid(self):
        helpers = {'activeFace': ['{ return static_cast<IItem*>(activeConcrete()); }'],
                   'activeConcrete': ['{ return static_cast<Concrete*>(getActiveTemplate(CID_Concrete)); }']}
        self.assertEqual({'Concrete'}, bf.evidence.receiver_queries('activeFace()', helpers))
        helpers['activeFace'] = ['{ update(); return activeConcrete(); }']
        self.assertEqual(set(), bf.evidence.receiver_queries('activeFace()', helpers))

    def test_externs_qualified_getters_adapters_and_rtti_interface_slots(self):
        ev = bf.evidence
        with tempfile.TemporaryDirectory() as root:
            source = '''extern IThing* thing;
struct Access {
    static IThing* active() { return thing; }
    static int get() { return active()->getValue(); }
    static void set(int value) { active()->setValue(value); }
};
void adapter(int value) { thing->setValue(value); }
struct Derived { /* +0x10 */ int m_value; };
'''
            with open(os.path.join(root, "Split.cpp"), "w") as f:
                f.write(source)
            with open(os.path.join(root, "Other.h"), "w") as f:
                f.write("extern IThing* thing;")
            sites = [dict(file="Split.cpp", line=n, args=["value", "int", expr, "setValue", "getValue"],
                          macro="BF2_CONSOLE_PROPERTY") for n, expr in enumerate(("thing", "Access::active()"))]
            sites.append(dict(file="Split.cpp", line=2, macro="BF2_CONSOLE_METHOD_1_STATIC_ACTIVE",
                              args=["setValue", "adapter", "thing != 0", "int", '"tag"']))
            sites.append(dict(file="Split.cpp", line=3, macro="BF2_CONSOLE_PROPERTY_FN",
                              args=["value", "int", "unknown() != 0", "Access::get()", "Access::set", '"tag"']))
            sites.append(dict(file="Split.cpp", line=4, macro="BF2_CONSOLE_FIELD",
                              args=["value", "int", "static_cast<Derived*>(thing)", "m_value", '"tag"']))
            syms = [dict(addr=100, size=16, mangled="_ZTVDerived", dem="vtable for Derived"),
                    dict(addr=200, size=12, mangled="_ZTIDerived", dem="typeinfo for Derived"),
                    dict(addr=300, size=8, mangled="_ZTIIThing", dem="typeinfo for IThing")]
            funcs = {1000 + 10 * n: [dict(flags="F", sec=".text", dem="Derived::%s(int)" % name)]
                     for n, name in enumerate(("setValue", "getValue"))}
            words = {108: 1000, 112: 1010, 208: 300}
            elf = SimpleNamespace(syms=syms, sym_at=lambda a: funcs.get(a, []), u32=lambda a: words.get(a, 0),
                                  word_symbol=lambda a: "__si_class_type_info" if a == 200 else "")
            with mock.patch.object(bf.bl, "REPO", root):
                result = ev.virtual_targets(elf, sites, root, ["Split.cpp", "Other.h"], parser=bf.bl.parse_file)
            self.assertEqual({("Split.cpp", n) for n in range(5)}, set(result))
            self.assertEqual({16}, result[("Split.cpp", 4)][2])
            self.assertEqual({"setValue": {0}, "getValue": {4}}, result[("Split.cpp", 0)][1])
            with open(os.path.join(root, "Other.h"), "w") as f:
                f.write("extern Other* thing;")
            with mock.patch.object(bf.bl, "REPO", root):
                result = ev.virtual_targets(elf, copy.deepcopy(sites), root, ["Split.cpp", "Other.h"], parser=bf.bl.parse_file)
            self.assertNotIn(("Split.cpp", 0), result)
            self.assertIn(("Split.cpp", 1), result)
            # The primary table cannot prove an operation on a secondary base.
            words.update({212: 1, 216: 300, 220: (8 << 8) | 2})
            syms[1]["size"] = 24
            elf.word_symbol = lambda a: "__vmi_class_type_info" if a == 200 else ""
            with mock.patch.object(bf.bl, "REPO", root):
                result = ev.virtual_targets(elf, copy.deepcopy(sites), root, ["Split.cpp"], parser=bf.bl.parse_file)
            self.assertEqual({("Split.cpp", 4)}, set(result))


if __name__ == "__main__":
    unittest.main()
