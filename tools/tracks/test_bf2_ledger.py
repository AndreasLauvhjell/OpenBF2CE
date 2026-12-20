#!/usr/bin/env python3
"""Whole-server ledger tests using small symbol and source fixtures."""

import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bf2_ledger as bf


def symbol(addr, name, fileno=None, weak=False, size=16):
    return dict(addr=addr, size=size, mangled=name, demangled=name, fileno=fileno, weak=weak)


def row(name="dice::hfe::Thing::run()", **changes):
    value = dict(addr=0x08050000, size=16, symbol=name, info=bf.bl.parse_demangled(name),
                 tu=None, cands=None, status="todo", file="", inferred=1, tuname="")
    value.update(changes)
    return value


class Policies(unittest.TestCase):
    def test_local_macro_accepts_space_before_arguments(self):
        text = '#define BODY(cls) bool cls::init() { return true; }\nBODY (Module) // original (ELF)\n'
        defs = bf.bl.parse_file('fixture.cpp', text=bf.expand_local_macros(text))[0]
        self.assertEqual([['Module', 'init']], [d['comps'] for d in defs])

    def test_precedence(self):
        for status in ("generated", "stop", "chosen", "done", "todo"):
            r = row(status=status)
            self.assertEqual("library", bf.status_of(r, "tinyxml"))
            r["info"]["thunk"] = True
            self.assertEqual("skip", bf.status_of(r, ""))
            r["info"]["thunk"] = False
            self.assertEqual(status, bf.status_of(r, ""))

    def test_library_tu_and_namespace_not_loose_prefix(self):
        files = ["tinyxml.cpp", "GameSpyBackend.cpp", "zip.c", "BfSound.cpp"]
        self.assertEqual("tinyxml", bf.library_of(row(tu=0), files))
        self.assertEqual("zlib/minizip", bf.library_of(row(cands=[2]), files))
        self.assertEqual("", bf.library_of(row("gpiGameFunction()", tu=1), files))
        self.assertEqual("", bf.library_of(row(cands=[0, 1]), files))
        self.assertEqual("libstdc++", bf.library_of(row("std::vector<Game>::size() const"), files))
        self.assertEqual("", bf.library_of(row("dice::Store<std::string>::size() const"), files))
        self.assertEqual("libstdc++", bf.library_of(row("operator new(unsigned int)"), files))
        self.assertEqual("crt", bf.library_of(row("_start"), files))
        self.assertIsNone(bf.tu_library("Game/zip.c"))
        self.assertEqual("zlib/minizip", bf.tu_library("External/zlib-1.2.3/contrib/minizip/zip.c"))

    def test_punkbuster_sdk_requires_file_and_exact_identity(self):
        sdk = row("stPbSv::LoadServerDll()", addr=0x084f6bd0,
                  mangled="_ZN6stPbSv13LoadServerDllEv", fileno=None, weak=True)
        wrong_symbol = dict(sdk, mangled="_ZN6stPbSv13OtherServerEv")
        wrong_address = dict(sdk, addr=0x084f6bd1)
        hook = row("(anonymous namespace)::HandleCommandHookPB(char const*, int)",
                   addr=0x0812e690, mangled="HandleCommandHookPB", fileno=None, weak=False)
        bf.refine_libraries([sdk, wrong_symbol, wrong_address, hook], ["pbsv.cpp"], {})
        self.assertEqual("punkbuster", sdk["library"])
        for r in (wrong_symbol, wrong_address, hook):
            self.assertNotIn("library", r)
        missing_file = dict(sdk)
        missing_file.pop("library")
        bf.refine_libraries([missing_file], ["PunkBuster.cpp"], {})
        self.assertNotIn("library", missing_file)
        self.assertEqual("punkbuster", bf.tu_library("pbmd5.cpp"))
        self.assertIsNone(bf.tu_library("Game/pbsv.cpp"))

    def test_punkbuster_md5_is_not_gamespy(self):
        r = row("MD5Init(MD5_CTX*, unsigned long)", addr=0x084f5e20,
                mangled="_Z7MD5InitP7MD5_CTXm", fileno=None,
                file="Code/BF2/External/GameSpy/md5c.c", library="gamespy")
        bf.refine_libraries([r], ["md5c.c", "pbmd5.cpp"], {})
        self.assertEqual("punkbuster", r["library"])
        self.assertEqual("pbmd5.cpp", r["tuname"])
        self.assertEqual("", r["file"])
        self.assertEqual("library", bf.status_of(r, r["library"]))

    def test_matched_sdk_body_stays_done(self):
        r = row("PbSvAddEvent", status="done", file="Code/BF2/Game/PunkBuster/PbServer.cpp")
        self.assertEqual("done", bf.status_of(r, "punkbuster"))
        r["library"] = "punkbuster"
        actual = bf.make_ledger([r], [], {}, {}, "head")[0]
        self.assertEqual("done", actual["status"])
        self.assertEqual("feat", actual["owner"])
        r.update(status="todo", file="")
        self.assertEqual("library", bf.status_of(r, "punkbuster"))

    def test_owner_exceptions(self):
        for path, expected in (("Game/GameServer/GameServer.cpp", "srv"),
                               ("Game/GameServer/VoipServer.cpp", "feat"),
                               ("Game/Objects/Soldier.cpp", "game"),
                               ("Game/DemoRecorder/Demo.cpp", "feat"),
                               ("Game/MatchMaking/Server.cpp", "online"),
                               ("Game/Persistence/Stats.cpp", "online"),
                               ("Menu/HudVoip.cpp", "feat"),
                               ("Scene/Object.cpp", "rend"),
                               ("Platform/Gfx/Device.cpp", "rend"),
                               ("Core/Thread.cpp", "srv"), ("Core/Timer.cpp", "srv"),
                               ("Core/EventManager.cpp", "game"),
                               ("External/gameswf/swf.cpp", "swf"),
                               ("AI/AI.cpp", "ai"), ("Math/Vec3.cpp", "shared")):
            with self.subTest(path=path):
                self.assertEqual(expected, bf.path_owner("Code/BF2/" + path))

    def test_original_tu_wins_and_commits_survive(self):
        r = row(tu=0, tuname="Thing.cpp", status="done", file="Code/BF2/Core/Thing.cpp", inferred=0)
        first = bf.make_ledger([r], ["Thing.cpp"], {0: "rend"}, {}, "first")[0]
        second = bf.make_ledger([r], ["Thing.cpp"], {0: "rend"}, {first["address"]: first}, "later")[0]
        self.assertEqual(first, second)
        self.assertEqual("rend", first["owner"])
        r["status"] = "stop"
        self.assertEqual("", bf.make_ledger([r], ["Thing.cpp"], {0: "rend"}, {}, "head")[0]["commit"])

    def test_embedded_original_directory_supplies_weak_owner(self):
        r = row(mangled="_ZN_GLOBAL__N_Game_Objects_Fx_ModuleWorldObjTemplFx.cppABC15ConsoleClass123E")
        actual = bf.make_ledger([r], [], {}, {}, "head")[0]
        self.assertEqual("game", actual["owner"])
        self.assertEqual("", actual["tu"])
        self.assertEqual("", actual["file"])

    def test_original_module_blocks_disambiguate_repeated_names(self):
        files = ["Module.cpp", "ModuleIDs.cpp", "ModuleWorld.cpp", "ModuleToolObject.cpp"]
        with mock.patch.object(bf.srv, "span_owner", return_value={}):
            self.assertEqual({0: "rend", 1: "rend", 2: "rend", 3: "rend"}, bf.tu_owners(files, []))

    def test_srv_consistency_rejects_each_disagreement(self):
        old = dict(address="0x08050000", status="stop")
        current = dict(old, owner="srv")
        bf.check_srv([current], [old])
        for values in ([], [dict(current, owner="game")], [dict(current, status="done")]):
            with self.assertRaisesRegex(ValueError, "0x08050000"):
                bf.check_srv(values, [old])

    def test_committed_srv_rows_agree(self):
        # Committed CSV inputs require no binary or disassembler.
        bf.check_srv(bf.read_ledger(bf.LEDGER).values(), bf.read_ledger(bf.srv.LEDGER).values())

    def test_srv_todo_accepts_only_documented_differences(self):
        old = dict(address="0x08050000", status="todo")
        for status, evidence in (("generated", "implicit-member"), ("done", "console-binding"),
                                 ("done", "console-name"), ("done", "console-list"),
                                 ("done", "console-order"), ("done", "console-identical")):
            bf.check_srv([dict(old, owner="srv", status=status, evidence=evidence)], [old])
        for status, evidence in (("done", ""), ("done", "similar-name"), ("chosen", "console-binding"), ("library", "")):
            with self.assertRaises(ValueError):
                bf.check_srv([dict(old, owner="srv", status=status, evidence=evidence)], [old])


class CompilerEvidence(unittest.TestCase):
    def test_stl_lookup_is_not_a_bound_operation(self):
        ev = bf.evidence
        insns = [ev.gc.Insn(1, "calll", "0x10 <_ZNSt8_Rb_tree4findERKSs>"),
                 ev.gc.Insn(2, "calll", "0x20 <real_target>")]
        names = {"_ZNSt8_Rb_tree4findERKSs": "std::_Rb_tree::find(std::string const&)",
                 "real_target": "Thing::setValue(int)"}
        self.assertEqual(["Thing::setValue(int)"], ev.executor_calls(insns, names))

    def test_receiver_lookup_is_not_a_field_target(self):
        ev = bf.evidence
        site = dict(macro="BF2_AI_PLUGIN_FIELD", args=["vehicleNumber", "int", "AITemplateMobile", "3", "m_vehicleNumber"],
                    params=["fnName", "T", "Class", "id", "member"],
                    expanded="void executeObjectMethod() { getActiveTemplatePlugInIfMatch<C>::get(3)->m_vehicleNumber = 1; }")
        self.assertEqual(set(), ev.target_names(site))
        site.update(macro="handwritten X", expanded="void executeObjectMethod() { getActiveWeaponTemplate()->setValue(1); }")
        self.assertEqual({"setValue"}, ev.target_names(site))

    def test_same_method_name_on_unrelated_receivers_is_not_evidence(self):
        parents = {"TrailSystemTemplate": {"ParticleSystemTemplateBase"}}
        self.assertTrue(bf.evidence.receiver_type_agrees("TrailSystemTemplate", "ParticleSystemTemplateBase", parents))
        self.assertFalse(bf.evidence.receiver_type_agrees("DecalTemplate", "TrailSystemTemplate", parents))

    def test_binding_requires_the_called_receiver_type_within_original_tu(self):
        from types import SimpleNamespace
        ev = bf.evidence
        namespace = "_GLOBAL__N_Game_Objects_Fx_ModuleWorldObjTemplFx.cppABC123"
        cls = "ConsoleClass342"
        mangled = "_ZN4dice3hfe%d%s%d%s19executeObjectMethodEv" % (len(namespace), namespace, len(cls), cls)
        rows = [row("dice::hfe::(anonymous namespace)::ConsoleClass342::executeObjectMethod()", addr=10, mangled=mangled),
                row("dice::hfe::world::TrailSystemTemplate::setAnimationFrameWidthRelative(float)",
                    addr=20, mangled="trail"),
                row("dice::hfe::world::DecalTemplate::setAnimationFrameWidthRelative(float)",
                    addr=30, mangled="decal")]
        sites = [dict(file="Code/BF2/Game/Objects/Fx/ModuleWorldObjTemplFx.cpp", line=line, name="setAnimationFrameWidthRelative",
                      macro="BF2_CONSOLE_METHOD_1_STATIC_ACTIVE", receiver_type=receiver,
                      args=["setAnimationFrameWidthRelative", "active()->setAnimationFrameWidthRelative"],
                      members={"executeObjectMethod"}) for line, receiver in (
                          (1, "DecalTemplate"), (2, "TrailSystemTemplate"))]
        elf = SimpleNamespace(syms=[dict(addr=n, size=8, mangled="_ZTI" + name,
                                        dem="typeinfo for " + name) for n, name in (
                                            (100, "DecalTemplate"), (200, "TrailSystemTemplate"))],
                              word_symbol=lambda a: "")
        regs = {(namespace, 342): dict(name="setAnimationFrameWidthRelative", tu=0, init=1, instance=2, vtable=3)}
        funcs = {10: [ev.gc.Insn(10, "calll", "0x20 <trail>")]}
        with mock.patch.object(ev, "load_binary", return_value=(elf, funcs)), \
                mock.patch.object(ev, "registrations", return_value=regs), \
                mock.patch.object(ev, "source_bindings", return_value=sites), \
                mock.patch.object(ev, "virtual_targets", return_value={}), \
                mock.patch.object(ev.gc, "demangle", return_value=[rows[1]["symbol"]]):
            report = ev.match_consoles(rows, ["ModuleWorldObjTemplFx.cpp"], [], "unused", "unused")
        self.assertEqual("console-binding", rows[0]["evidence"])
        self.assertEqual(sites[1]["file"], rows[0]["file"])
        self.assertEqual(sites[1]["line"], report["classes"][0]["source_line"])

    def test_out_of_line_constructor_stores_are_relative_to_proven_this(self):
        make = lambda mn, ops: bf.evidence.gc.Insn(0, mn, ops)
        insns = [make("movl", "0x8(%ebp), %esi"), make("movl", "$0x900, (%esi)"),
                 make("movl", "$0x950, 0xc(%esi)")]
        self.assertEqual({}, dict(bf.evidence.constant_stores(insns)))
        self.assertEqual({0x100000000: {0x900}, 0x10000000c: {0x950}},
                         dict(bf.evidence.constant_stores(insns, this_base=1 << 32)))

    def test_static_defaults_follow_parameter_comparisons(self):
        from types import SimpleNamespace
        elf = SimpleNamespace(syms=[dict(addr=0x900, mangled="mDefaultDynamicObjectNameE")],
                              cstr=lambda a: "ObjectTemplate" if a == 0x950 else None)
        ops = [("movl", "0xc(%ebp), %esi"), ("cmpl", "$0xffff, %esi"), ("jne", "0x10"),
               ("movl", "$0x950, 0x4(%esp)"),
               ("calll", "0x500 <_ZN4dice3hfe23SetConsoleClassDefaultsC1EPKcjh>"),
               ("movl", "0x900, %eax"), ("movl", "%eax, 0xa08"), ("retl", "")]
        insns = [bf.evidence.gc.Insn(n, mn, operands) for n, (mn, operands) in enumerate(ops)]
        self.assertEqual({0xa08: "objectTemplate"}, bf.evidence.registration_prefixes(elf, insns))

    def test_stack_counter_loop_and_out_of_line_constructor_keep_defaults(self):
        from types import SimpleNamespace
        ev = bf.evidence
        elf = SimpleNamespace(syms=[dict(addr=0x900, mangled="mDefaultDynamicObjectNameE")],
                              cstr=lambda a: "PythonHost" if a == 0x950 else None)
        namespace = "_GLOBAL__N_Test.cppABC123"
        ctor = "_ZN%d%s15ConsoleClass626C1Ev" % (len(namespace), namespace)
        ops = [("movl", "$0x950, 0x4(%esp)"),
               ("calll", "0x500 <_ZN4dice3hfe23SetConsoleClassDefaultsC1EPKcjh>"),
               ("movl", "$0x3, -0x150(%ebp)"),
               ("decl", "-0x150(%ebp)"), ("cmpl", "$-0x1, -0x150(%ebp)"),
               ("jne", "0x3"), ("movl", "$0xa00, (%esp)"),
               ("calll", "0x600 <%s>" % ctor), ("retl", "")]
        body = [("movl", "0x8(%ebp), %esi"), ("movl", "0x900, %eax"),
                ("movl", "%eax, 0x8(%esi)"), ("retl", "")]
        make = lambda seq: [ev.gc.Insn(n, mn, operands) for n, (mn, operands) in enumerate(seq)]
        self.assertEqual({0xa08: "pythonHost"}, ev.registration_prefixes(elf, make(ops), funcs={0x600: make(body)}))

    def test_itanium_lengths_separate_class_number_from_method_length(self):
        namespace = "_GLOBAL__N_Core_Test.cppAb1234"
        prefix = "_ZN4dice3hfe%d%s15ConsoleClass162" % (len(namespace), namespace)
        for suffix in ("19executeObjectMethodEv", "D0Ev", "D1Ev", "22getReturnValueAsStringEv", "E"):
            self.assertEqual((namespace, 162), bf.evidence.console_key(prefix + suffix))

    def test_constant_stores_do_not_guess_through_calls_or_joins(self):
        insns = [bf.evidence.gc.Insn(n, mn, ops) for n, (mn, ops) in enumerate([
            ("movl", "$0x123, %eax"), ("movl", "%eax, 0x800"),
            ("calll", "0x500 <target>"), ("movl", "%eax, 0x804"),
            ("movl", "$0x456, %eax"), ("je", "0x600"),
            ("movl", "%eax, 0x808")])]
        self.assertEqual({0x800: {0x123}}, dict(bf.evidence.constant_stores(insns)))

    def test_implicit_members_require_qualified_definition_and_no_declaration(self):
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.h"), "w") as f:
                f.write('namespace n { struct A { A(); int x; }; struct B { ~B(); }; }')
            rows = [row("n::A::~A()"), row("n::A::A()"), row("n::B::~B()"),
                    row("other::A::~A()"), row("n::Missing::~Missing()"),
                    row("__tcf_3()", tuname="A.cpp"), row("__tcf_game()")]
            bf.evidence.mark_generated(rows, ["A.h"], root)
            self.assertEqual(["generated", "todo", "todo", "todo", "todo", "generated", "todo"],
                             [r["status"] for r in rows])
            self.assertEqual("A.h", rows[0]["file"])
            self.assertEqual("A.cpp", rows[5]["tuname"])

    def test_macro_member_inventory_includes_only_emitted_hooks(self):
        with open(os.path.join(bf.REPO, "Code/BF2/Core/ConsoleObjectMacro.h")) as f:
            defs = bf.evidence.macro_definitions(f.read())
        common = {"ConsoleClass", "~ConsoleClass", "getReturnValueAsString", "isObjectActive", "objectHasRange",
                  "getObjectRange", "getObjectRangeAsString", "checkObjectRange", "setArgFromString",
                  "executeObjectMethod"}
        self.assertEqual(common, bf.evidence.macro_members("BF2_CONSOLE_METHOD_1", defs))
        self.assertNotIn("getObjectDeltaAsString", bf.evidence.macro_members("BF2_CONSOLE_PROPERTY_FN", defs))
        self.assertIn("getObjectDeltaAsString", bf.evidence.macro_members("BF2_CONSOLE_PROPERTY_FN_RANGED_T", defs))

    def test_name_pairing_requires_shape_and_tu_but_never_line_order(self):
        namespace = "_GLOBAL__N_Core_Test.cppAb1234"
        rows = []
        for n in (10, 20):
            cls = "ConsoleClass%d" % n
            mangled = "_ZN4dice3hfe%d%s%d%s19executeObjectMethodEv" % (len(namespace), namespace, len(cls), cls)
            rows.append(row("dice::hfe::(anonymous namespace)::%s::executeObjectMethod()" % cls,
                            addr=n, mangled=mangled))
        regs = {(namespace, n): dict(key=(namespace, n), name=name, tu=0, init=100, instance=n, vtable=200)
                for n, name in ((10, "first"), (20, "second"))}
        sites = [dict(file="Code/BF2/Core/Test.cpp", line=n, name=name, macro="BF2_CONSOLE_METHOD_1",
                      args=[name, "target"], members={"executeObjectMethod"})
                 for n, name in ((1, "first"), (2, "second"))]
        shape = dict(kind=0, min=1, max=1, dynamic=1, returns=0, active=1, range=0)
        for site in sites:
            site["prefix"], site["shape"] = "test", dict(shape)
        for reg in regs.values():
            reg["prefix"] = "test"
        ev = bf.evidence
        with mock.patch.object(ev, "load_binary", return_value=(None, {})), \
                mock.patch.object(ev, "registrations", return_value=regs), \
                mock.patch.object(ev, "binary_shape", return_value=shape), \
                mock.patch.object(ev, "source_bindings", return_value=sites):
            ev.match_consoles(rows, ["Test.cpp"], [], "unused", "unused")
            self.assertEqual(["console-name"] * 2, [r["evidence"] for r in rows])
            for r in rows:
                r.update(status="todo", evidence="")
            sites.append(dict(sites[0], line=3, name="clientExtra"))
            sites[0]["shape"]["max"] = 2
            sites[1]["file"] = "Code/BF2/Core/Other.cpp"
            rows[0]["status"] = "done"  # A retained ConsoleClassN name is insufficient.
            ev.match_consoles(rows, ["Test.cpp"], [], "unused", "unused")
            self.assertEqual(["todo"] * 2, [r["status"] for r in rows])

    def test_macro_arguments_follow_preprocessor_parentheses(self):
        args = bf.evidence.macro_args('active, int, obj->get() != 0, fn(a, b), "x,y"')
        self.assertEqual(['active', 'int', 'obj->get() != 0', 'fn(a, b)', '"x,y"'], args)

    def test_binding_families_explicit_class_and_zero_arguments(self):
        ev = bf.evidence
        with open(os.path.join(bf.REPO, "Code/BF2/Core/ConsoleObjectMacro.h")) as f:
            header = f.read()
        with tempfile.TemporaryDirectory() as root:
            directory = os.path.join(root, "Code/BF2/Core")
            os.makedirs(directory)
            with open(os.path.join(directory, "ConsoleObjectMacro.h"), "w") as f:
                f.write(header)
            with open(os.path.join(root, "Test.cpp"), "w") as f:
                f.write('''
BF2_CONSOLE_OBJECT("Test", 2, 0)
#define EXPLICIT(Class, literal, target) class Class : public ConsoleObjectBaseImpl { \\
Class() { m_functionName = literal; m_type = 0; m_minNoArgs = 1; m_maxNoArgs = 1; m_isDynamic = false; m_returnType = "void"; } \\
void executeObjectMethod() { target(); } };
EXPLICIT(Named, "named", callTarget)
#define ZERO() class BF2_CC_NAME : public ConsoleObjectBaseImpl { \\
BF2_CC_HEAD(zero, 0, 0, 0, "void", false) BF2_CC_TAIL(0, "tag") \\
void executeObjectMethod() {} BF2_CC_COMMON_HOOKS };
ZERO()
''')
            sites = ev.source_bindings(["Test.cpp"], root)
        self.assertEqual(["named", "zero"], [s["name"] for s in sites])
        self.assertEqual({"callTarget"}, ev.target_names(sites[0]))
        self.assertEqual(0, sites[1]["shape"]["max"])

    def test_conditional_boolean_hook_cannot_be_a_linear_last_literal(self):
        ev = bf.evidence
        r = row("C::isObjectActive()", addr=1)
        insns = [ev.gc.Insn(i, op, args) for i, (op, args) in enumerate([
            ("je", "0x10"), ("movl", "$1, %eax"), ("retl", "")])]
        self.assertEqual("conditional", ev.binary_shape({}, [r], {1: insns})["active"])

    def test_receiver_evidence_excludes_this_and_streams(self):
        insns = [bf.evidence.gc.Insn(n, mn, ops) for n, (mn, ops) in enumerate([
            ("movl", "0x8(%ebp), %eax"), ("movl", "(%eax), %edx"),
            ("calll", "*0x20(%edx)"),
            ("calll", "0x500 <_ZN4dice3hfe17getActiveTemplateEj>"),
            ("movl", "0x100(%eax), %edx"), ("movl", "(%eax), %edx"),
            ("calll", "*0x40(%edx)"),
            ("calll", "0x600 <_ZNSsC1Ev>"), ("movl", "(%eax), %edx"),
            ("calll", "*0x80(%edx)")])]
        self.assertEqual(({0x40}, {0x100}), bf.evidence.receiver_accesses(insns))

    def test_local_binding_macros_are_checked_through_header_helpers(self):
        raw = '#define HEAD() class BF2_CC_NAME {\n#define HOOKS bool isObjectActive() const { return true; }\n#define BIND(name) HEAD() HOOKS void executeObjectMethod() {}\n'
        defs = bf.evidence.macro_definitions(raw)
        self.assertEqual({"~ConsoleClass", "isObjectActive", "executeObjectMethod"},
                         bf.evidence.macro_members("BIND", defs))


class SourceFixtures(unittest.TestCase):
    def test_image_branches_do_not_hide_later_functions(self):
        raw = '''namespace n { void A::update() {
#if !DEDICATED
if (client) {
#else
if (server) {
#endif
work(); } }
int A::value() const { return 3; }
}'''
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.cpp"), "w") as f:
                f.write(raw)
            with mock.patch.object(bf.srv, "REPO", root), mock.patch.object(bf.bl, "REPO", root):
                before = bf.bl.parse_file("A.cpp")
                after = bf.bf2_open.branch_parser("A.cpp", bf.bl.parse_file)
        self.assertNotIn("A::value", [d["qual"] for d in before[0]])
        self.assertIn("A::value", [d["qual"] for d in after[0]])
        self.assertEqual(raw.count("\n"), bf.bf2_open.image_view(raw, 1).count("\n"))
        unknown = '#if DEDICATED\na();\n#elif PLATFORM\nb();\n#else\nc();\n#endif\n'
        view = bf.bf2_open.image_view(unknown, 0)
        self.assertIn('b();', view)
        self.assertIn('c();', view)

    def test_open_work_list_is_disjoint_complete_and_sorted(self):
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.h"), "w") as f:
                f.write('namespace n { struct A { void existing(int x) {} }; } '
                        'namespace other { struct Gone { int x; }; }')
            symbols = ["n::A::missing()", "n::Missing::run()", "n::A::existing(float)",
                       "n::helper()", "n::Gone::run()", "n::operator<<(int)"]
            rows = [dict(address="0x%08x" % (10 - n), size=7, symbol=name, tu="A.cpp" if n == 3 else "",
                         owner="game", status="todo", file="") for n, name in enumerate(symbols)]
            with mock.patch.object(bf.srv, "REPO", root), mock.patch.object(bf.bl, "REPO", root):
                work = bf.bf2_open.classify(rows, ["A.h"], bf.bl.parse_file)
        self.assertEqual(6, len(work))
        self.assertEqual(6, len({r["group"] for r in work}))
        self.assertEqual(sorted(work, key=lambda r: (r["owner"], r["tu"], r["address"])), work)
        self.assertEqual(42, sum(r["size"] for r in work))

    def test_fixed_seed_sample_has_the_requested_populations(self):
        import bf2_sample
        import collections
        rows = [dict(address="0x%08x" % (kind * 1000 + n), status=status, evidence=ev)
                for kind, (status, ev) in enumerate((("todo", ""), ("done", ""), ("done", "console-name"),
                                                     ("done", "console-binding"), ("generated", "static-helper")))
                for n in range(100)]
        selected = bf2_sample.select(rows, 20261128)
        self.assertEqual(selected, bf2_sample.select(list(reversed(rows)), 20261128))
        self.assertEqual(dict(todo=60, **{"ordinary-done": 60, "console-name": 40, "console-binding": 20,
                                       "generated": 20}), dict(collections.Counter(k for k, _ in selected)))

    def test_cached_source_parses_preserve_types_and_invalidate_source_changes(self):
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.h"), "w") as f:
                f.write('namespace n { struct A { void run(int value) {} }; }')
            with mock.patch.object(bf, "REPO", root):
                first = bf.cached_parser(os.path.join(root, "cache"))("A.h")
                self.assertEqual(first, bf.cached_parser(os.path.join(root, "cache"))("A.h"))
                with open(os.path.join(root, "A.h"), "w") as f:
                    f.write('namespace n { struct A { void run(float value) {} }; }')
                self.assertNotEqual(first, bf.cached_parser(os.path.join(root, "cache"))("A.h"))

    def test_extra_matches_keep_constness_typed_overloads_and_srv_protection(self):
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.cpp"), "w") as f:
                f.write('namespace n { namespace { void helper(int value) {} } '
                        'int A::get(int x) { return x; } int A::get(int x) const { return x; } }')
            rows = [row("n::A::get(int)", addr=1, weak=False),
                    row("(anonymous namespace)::helper(int)", addr=2, weak=False, tuname="A.cpp"),
                    row("n::A::get(float)", addr=3, weak=False),
                    row("n::A::get(int) const", addr=4, weak=False)]
            with mock.patch.object(bf, "REPO", root), mock.patch.object(bf.bl, "REPO", root):
                bf.bf2_open.match_bodies(rows, ["A.cpp"], bf.parse_source, {4})
        self.assertEqual(["done", "done", "todo", "todo"], [r["status"] for r in rows])

    def test_argument_metadata_and_chained_arity_are_not_silently_dropped(self):
        site = bf.evidence.binding_body('''class C {
        C() { m_functionName = "run"; m_type = 0; m_minNoArgs = m_maxNoArgs = 2;
              m_isDynamic = false; m_returnType = "void"; arguments("std::string", "float"); }
        void executeObjectMethod() {} };''')
        self.assertEqual(2, site["shape"]["min"])
        self.assertEqual(2, site["shape"]["max"])
        self.assertEqual("float", site["shape"]["arg2"])
        self.assertIn("arg2", bf.evidence.shape_disagreement({"arg2": "int"}, site, []))

    def test_template_instances_supply_names_without_line_number_pairing(self):
        ev = bf.evidence
        with open(os.path.join(bf.REPO, "Code/BF2/Core/ConsoleObjectMacro.h")) as f:
            header = f.read()
        with tempfile.TemporaryDirectory() as root:
            directory = os.path.join(root, "Code/BF2/Core")
            os.makedirs(directory)
            with open(os.path.join(directory, "ConsoleObjectMacro.h"), "w") as f:
                f.write(header)
            with open(os.path.join(root, "A.cpp"), "w") as f:
                f.write('''BF2_CONSOLE_OBJECT("Object", 2, 0)
template<int N> class Curve : public ConsoleObjectBaseImpl {
explicit Curve(const char* name) { m_functionName = name; }
void executeObjectMethod() {} };
Curve<7> first("first"); Curve<9> second("second");
''')
            sites = ev.source_bindings(["A.cpp"], root)
        self.assertEqual(["first", "second"], [s["name"] for s in sites])


    def test_library_test_programs_are_not_game_bodies(self):
        with tempfile.TemporaryDirectory() as root:
            directory = os.path.join(root, "Code/BF2/External/TinyXML")
            os.makedirs(directory)
            for name in ("tinyxml.cpp", "tinyxml.h", "xmltest.cpp"):
                with open(os.path.join(directory, name), "w") as f:
                    f.write("int main() { return 0; }")
            with mock.patch.object(bf, "REPO", root):
                paths = bf.source_files()
            self.assertEqual(["tinyxml.cpp", "tinyxml.h"], [os.path.basename(p) for p in paths])
        self.assertEqual("tinyxml", bf.library_of(row(file="Code/BF2/External/TinyXML/tinyxml.h"), []))

    def test_defaulted_special_member_is_a_definition(self):
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "A.cpp"), "w") as f:
                f.write('namespace n { struct A { ~A() = default; }; }')
            with mock.patch.object(bf, "REPO", root):
                defs, _, _ = bf.parse_source("A.cpp")
            self.assertEqual(["A", "~A"], defs[0]["comps"])

    def test_local_macro_bodies_and_token_pasting(self):
        text = """
namespace dice { namespace hfe {
#define ACCESSOR(Class, Name) \\
int Class::get##Name() const { return 7; } \\
void Class::set##Name(int v) { put(v); }
// [CHOSEN, not recovered]
ACCESSOR(Thing, Value)
#undef ACCESSOR
} }
"""
        defs, _, _ = bf.bl.parse_file("fixture.cpp", text=bf.expand_local_macros(text))
        self.assertEqual(["Thing::getValue", "Thing::setValue"], [d["qual"] for d in defs])
        self.assertIn(bf.srv.CHOSEN, defs[0]["comment"])

    def test_macro_does_not_expand_literals_or_unknown_bindings(self):
        text = '#define BODY(name) void name() { log("name"); }\nBODY(run)\nUNKNOWN(foo)\n'
        expanded = bf.expand_local_macros(text)
        self.assertIn('void run() { log("name"); }', expanded)
        self.assertIn('UNKNOWN(foo)', expanded)
        self.assertEqual('BODY(run)\n', bf.expand_local_macros('BODY(run)\n'))

    def test_object_class_macro_keeps_each_namespace_and_template_body(self):
        text = '#define FACTORY \\\n+template<class T> struct Factory { static void create() {} }\nnamespace a { FACTORY; }\nnamespace b { FACTORY; }\n'
        defs, _, _ = bf.bl.parse_file("fixture.h", text=bf.expand_local_macros(text))
        self.assertEqual([["a"], ["b"]], [d["namespaces"] for d in defs])
        self.assertEqual([["Factory", "create"]] * 2, [d["comps"] for d in defs])

    def test_library_definition_resolves_layout_gap_without_name_prefixes(self):
        r = row("zipRead", cands=[1], fileno=None, weak=False)
        fake = row("zipGame", cands=[1], fileno=None, weak=False)
        idx = {"zipRead": {("Code/BF2/External/zip.c", "zlib/minizip", "zip.c")}}
        bf.refine_libraries([r, fake], ["zip.c", "Sound.cpp"], idx)
        self.assertEqual("zlib/minizip", bf.library_of(r, ["zip.c", "Sound.cpp"]))
        self.assertEqual("zip.c", r["tuname"])
        self.assertEqual("", bf.library_of(fake, ["zip.c", "Sound.cpp"]))

    def test_aliases_status_rules_and_unmatched_rows(self):
        with tempfile.TemporaryDirectory() as root:
            rel = "Code/BF2/Core/Thing.cpp"
            os.makedirs(os.path.dirname(os.path.join(root, rel)))
            with open(os.path.join(root, rel), "w") as f:
                f.write("""
namespace dice { namespace hfe {
struct Thing {
// ELF 0x08050000
void run() { int x = 1; }
// [CHOSEN, not recovered]
void replacement() { int x = 2; }
// [CHOSEN, not recovered]
void stop() { abort(); /* [FRONTIER] */ }
// [FRONTIER]
void pending();
};
} }
""")
            syms = [symbol(0x08050000, "dice::hfe::Thing::run()", 0),
                    symbol(0x08050000, "dice::hfe::Thing::runAlias()", 0, size=32),
                    symbol(0x08050020, "dice::hfe::Thing::replacement()", 0),
                    symbol(0x08050040, "dice::hfe::Thing::stop()", 0),
                    symbol(0x08050060, "dice::hfe::Thing::pending()", 0),
                    symbol(0x08050080, "dice::hfe::Thing::missing()", 0),
                    symbol(0x080500a0, "non-virtual thunk to dice::hfe::Thing::run()", 0)]
            with mock.patch.object(bf.bl, "REPO", root), mock.patch.object(bf.srv, "REPO", root), \
                    mock.patch.object(bf.srv, "span_owner", return_value={0: "Core"}):
                rows, _, _, _, _, _ = bf.srv.analyse(["Thing.cpp"], syms, paths=[rel], whole=True)
            self.assertEqual(6, len(rows))
            self.assertEqual(32, rows[0]["size"])
            self.assertEqual("dice::hfe::Thing::run() | dice::hfe::Thing::runAlias()", rows[0]["symbol"])
            self.assertEqual(["done", "chosen", "stop", "stop", "todo", "skip"],
                             [r["status"] for r in rows])
            self.assertEqual("library", bf.status_of(rows[2], "tinyxml"))

    def test_loader_keeps_other_sections_and_file_order(self):
        listing = "\n".join((
            "00000000 l    df *ABS*\t00000000 init.c",
            "0804dfa0 g     F .init\t00000010 _init",
            "00000000 l    df *ABS*\t00000000 Thing.cpp",
            "08050000 l     F .text\t00000010 helper",
            "088842b0 g     F .fini\t00000010 _fini",
            "088842d0 g     F .custom\t00000010 extra",
            "088842e0 g       .text\t00000000 label"))
        def run(argv, **kwargs):
            from types import SimpleNamespace
            return SimpleNamespace(stdout=listing if argv[0] == "objdump" else kwargs["input"])
        with mock.patch.object(bf.srv.subprocess, "run", side_effect=run):
            files, syms = bf.srv.load_symbols("fixture", all_functions=True)
            _, default = bf.srv.load_symbols("fixture")
        self.assertEqual(["init.c", "Thing.cpp"], files)
        self.assertEqual(4, len(syms))
        self.assertEqual(1, syms[1]["fileno"])
        self.assertEqual(["helper"], [s["mangled"] for s in default])


if __name__ == "__main__":
    unittest.main()
