"""Small positive and rejection fixtures for exact server inventory identities."""

import os
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, os.path.dirname(__file__))
import bf2_identity as identity
import bf2_console_links as links
import bf2_statics as statics
import bf2_ledger as bf
import bf2_delta
from test_bf2_ledger import row


class BodyIdentities(unittest.TestCase):
    def test_concrete_specialization_requires_exact_template_arguments(self):
        source = '''namespace n {
template <class T> int generic(int x) { return x; }
template <> int pick<double>(int x) { return x; }
}'''
        ds = bf.bl.parse_file('Body.cpp', text=source)[0]
        rs = [row('int n::pick<double>(int)'), row('int n::pick<int>(int)'),
              row('int n::generic<int>(int)')]
        identity.match(rs, ds, [], '/unused')
        self.assertEqual(['done', 'todo', 'todo'], [r['status'] for r in rs])

    def test_only_exact_stl_defaults_are_removed(self):
        for old, new in (
            ("vector<int,allocator<int>>&", "vector<int>&"),
            ("map<int,int,less<int>,allocator<pair<int const,int>>>*", "map<int,int>*"),
            ("vector<vector<int,allocator<int>>,allocator<vector<int,allocator<int>>>>const&", "const vector<vector<int>>&"),
            ("basic_string<wchar_t,char_traits<wchar_t>,allocator<wchar_t>>const&", "const wstring&"),
            ("basic_istream<wchar_t,char_traits<wchar_t>>&", "wistream&")):
            self.assertEqual(new, identity.canonical_type(old))
        for value in ("vector<int,OtherAllocator<int>>", "map<int,int,greater<int>,allocator<pair<int const,int>>>"):
            self.assertEqual(value, identity.canonical_type(value))
        self.assertEqual("const ConfigValue&", identity.canonical_type("{anon}::ConfigValue const&"))
        self.assertEqual("map<IPlayer*,int>", identity.canonical_type(
            "map<IPlayer*,int,less<IPlayer*>,allocator<pair<IPlayer*const,int>>>"))

    def test_python_typedef_requires_the_written_upstream_declaration(self):
        with tempfile.TemporaryDirectory() as root:
            ds = bf.bl.parse_file("Python.cpp", text="namespace dice { namespace hfe { namespace python {\n"
                                  "int parse_arg(PyObject* object, double& out) { return 0; }\n} } }")[0]
            r = row("dice::hfe::python::parse_arg(_object*, double&)")
            identity.match([r], ds, [], root)
            self.assertEqual("todo", r["status"])
            header = os.path.join(root, "Code/BF2/External/python-embedded/py-src-2.3.4/Include/object.h")
            os.makedirs(os.path.dirname(header))
            with open(header, "w") as f:
                f.write("typedef struct _object { int ob_refcnt; } PyObject;")
            identity.match([r], ds, [], root)
            self.assertEqual("typedef-signature", r["evidence"])

    def test_typed_identity_citation_alias_and_rejections(self):
        with tempfile.TemporaryDirectory() as root:
            path = os.path.join(root, "Body.cpp")
            source = '''namespace n {
namespace Math { struct Vec { int get() { return 1; } }; }
typedef Math::Vec Vec;
// ELF 0x08050000 (oldName)
void Receiver::newName(int x) {}
void Receiver::query(std::vector<int>& values) {}
}
'''
            with open(path, "w") as f:
                f.write(source)
            ds = bf.bl.parse_file("Body.cpp", text=source)[0]
            rows = [row("n::Receiver::oldName(int)", addr=0x08050000), row("n::Vec::get()", addr=2),
                    row("n::Receiver::query(std::vector<int, std::allocator<int>>&)", addr=3),
                    row("other::Receiver::oldName(int)", addr=0x08050000),
                    row("n::Receiver::oldName(float)", addr=0x08050000),
                    row("n::Receiver::oldName(int) const", addr=0x08050000)]
            identity.match(rows, ds, ["Body.cpp"], root)
            self.assertEqual(["cited-identity", "typedef-scope", "typed-identity"], [r["evidence"] for r in rows[:3]])
            self.assertEqual(["todo"] * 3, [r["status"] for r in rows[3:]])
            duplicate = row("n::Receiver::oldName(int)", addr=0x08050000)
            identity.match([duplicate], ds + ds, ["Body.cpp"], root)
            # Repeated parse records at the same location are one definition.
            self.assertEqual("done", duplicate["status"])
            ds.append(dict(ds[1], line=99))
            duplicate["status"] = "todo"
            identity.match([duplicate], ds, ["Body.cpp"], root)
            self.assertEqual("todo", duplicate["status"])

    def test_foreign_data_and_unattached_citations_do_not_qualify(self):
        self.assertEqual({0x8050000, 0x8050010}, identity.citations(
            "// ELF 0x08050000; engine 0x08050010; PE 0x08050020\n// .data 0x08050030"))

    def test_existing_status_frontiers_and_chosen_are_preserved(self):
        source = "namespace n {\n// [CHOSEN, not recovered]\nvoid run() {}\nvoid stop() { /* [FRONTIER] */ abort(); }\n}"
        ds = bf.bl.parse_file("Body.cpp", text=source)[0]
        rs = [row("n::run()"), row("n::stop()"), row("n::run()", status="done", evidence="original")]
        identity.match(rs, ds, [], "/unused")
        self.assertEqual(["chosen", "stop", "done"], [r["status"] for r in rs])
        self.assertEqual("original", rs[2]["evidence"])


class ListOwnership(unittest.TestCase):
    def instructions(self, body):
        return [bf.evidence.gc.Insn(0x8050000 + n, mn, ops) for n, (mn, ops) in enumerate(body)]

    def test_insert_reference_module_argument_and_invalidation(self):
        ins = self.instructions([
            ("movl", "$0x9000, %eax"), ("movl", "%eax, -0x10(%ebp)"),
            ("leal", "-0x10(%ebp), %eax"), ("movl", "%eax, 0xc(%esp)"),
            ("movl", "$0xa000, 0x4(%esp)"),
            ("calll", "0x8060000 <_ZNSt4listIPConsoleObjectE6insertEv>"),
            ("movl", "$0xa000, 0x4(%esp)"),
            ("calll", "0x8060001 <_ZNConsoleObjects22registerConsoleObjectsEv>")])
        elf = SimpleNamespace(sym_at=lambda a: [dict(dem="n::ModuleIO::init()")])
        found, modules = links.binary_links(elf, {1: ins}, {})
        self.assertEqual({(0xa000, ins[5].addr)}, found[0x9000])
        self.assertEqual({("n::ModuleIO::init", 1, ins[7].addr)}, modules[0xa000])
        for invalid in (("calll", "0x9000000 <unknown>"), ("jmp", "0x8050090"), ("addl", "$4, %esp")):
            variant = ins[:5] + self.instructions([invalid]) + ins[5:]
            self.assertFalse(links.binary_links(elf, {1: variant}, {})[0])

    def test_source_accessor_tag_and_module_are_all_required(self):
        with tempfile.TemporaryDirectory() as root:
            raw = '''const char* const tag = "list.tag";
ConsoleObjectList& accessor() { return consoleBindingList(tag); }
bool ModuleIO::init() { consoleObjects()->registerConsoleObjects(accessor()); return true; }
'''
            with open(os.path.join(root, "Source.cpp"), "w") as f:
                f.write(raw)
            parser = lambda rel: bf.bl.parse_file(rel, text=raw)
            source = links.source_links(["Source.cpp"], parser, root)
            self.assertEqual("ModuleIO", next(iter(source["list.tag"]))[0])
            self.assertEqual("list.tag", links.literal_tag("tag", raw))
            self.assertIsNone(links.literal_tag("tag", raw + '\nconst char* tag = "other";'))

    def test_linked_rtti_address_point_and_nonprimary_bases(self):
        syms = [dict(addr=100, size=12, mangled="_ZTIDerived", dem="typeinfo for Derived"),
                dict(addr=200, size=8, mangled="_ZTIBase", dem="typeinfo for Base")]
        elf = SimpleNamespace(syms=syms, word_symbol=lambda a: "0x4008",
                              u32=lambda a: {100: 4008, 108: 200}.get(a),
                              sym_at=lambda a: [dict(mangled="_ZTVN10__cxxabiv120__si_class_type_infoE")] if a == 4000 else [])
        self.assertEqual({"Base"}, bf.evidence.type_parents(elf)["Derived"])


class DuplicateBindings(unittest.TestCase):
    def fixture(self):
        sites = [dict(file="Source.cpp", line=n, prefix_block=1, macro="METHOD", args=["run", "target"],
                      shape=dict(kind=0), members={"executeObjectMethod"}) for n in (10, 20, 30, 40)]
        at = {(s["file"], s["line"]): s for s in sites}
        regs, groups, report = {}, {}, []
        for n, line in ((100, 10), (110, 20), (120, 40)):
            key = ("original", n)
            regs[key] = dict(declaration=123)
            groups[key] = [row(addr=n)]
            report.append(dict(key=key, name="run", evidence="console-name" if n != 110 else "",
                               file="Source.cpp", source_line=line, owned_candidates=[sites[1], sites[3]],
                               shape=dict(kind=0), executor=n))
        return sites, at, regs, groups, report

    def test_order_requires_one_declaration_and_monotone_independent_anchors(self):
        sites, at, regs, groups, report = self.fixture()
        bf.evidence.resolve_duplicates(report, groups, regs, at, {}, None, set())
        self.assertEqual("console-order", report[1]["evidence"])
        self.assertEqual(20, report[1]["source_line"])
        for change in ("declaration", "order"):
            sites, at, regs, groups, report = self.fixture()
            if change == "declaration":
                regs[("original", 120)]["declaration"] = 456
            else:
                report[0]["source_line"], report[2]["source_line"] = 40, 10
            bf.evidence.resolve_duplicates(report, groups, regs, at, {}, None, set())
            self.assertEqual("", report[1]["evidence"])

    def test_identical_executors_count_multiplicity_and_preserve_literal_arguments(self):
        sites, at, regs, groups, report = self.fixture()
        report = [dict(report[1], key=("original", n), owned_candidates=sites[1:3], executor=n) for n in (110, 111)]
        groups[("original", 111)] = [row(addr=111)]
        regs[("original", 111)] = dict(declaration=123)
        sites[2]["args"] = ["run", "/* duplicate */ target"]
        ins = [bf.evidence.gc.Insn(1, "calll", "0x200 <target>")]
        bf.evidence.resolve_duplicates(report, groups, regs, at, {110: ins, 111: ins}, None, set())
        self.assertEqual(["console-identical"] * 2, [r["evidence"] for r in report])
        self.assertIn("multiplicity 2", report[0]["tu_evidence"])
        for r in report:
            r["evidence"] = ""
        sites[2]["args"] = ["run", '"different literal"']
        bf.evidence.resolve_duplicates(report, groups, regs, at, {110: ins, 111: ins}, None, set())
        self.assertEqual([""] * 2, [r["evidence"] for r in report])


class StaticNames(unittest.TestCase):
    def test_only_unambiguous_static_storage_citations_count(self):
        raw = '''namespace dice { namespace hfe {
int source = 0; // 0x08050000
int same = 0; // 0x08050010
void run() {
 int automatic = 0; // 0x08050000
 static int local = 0; // ELF 0x08050020
}
// 0x08050000 / 0x08050010
int group = 0;
int foreign = 0; // PE 0x08050000
} }
'''
        with tempfile.TemporaryDirectory() as root:
            with open(os.path.join(root, "Static.cpp"), "w") as f:
                f.write(raw)
            rs, counts = statics.report({0x8050000: {"dice::hfe::original"}, 0x8050010: {"dice::hfe::same"},
                                        0x8050020: {"dice::hfe::originalLocal"}}, ["Static.cpp"], root)
        self.assertEqual(["source", "local"], [r["source_name"] for r in rs])
        self.assertEqual(dict(symbols=3, cited=3, renamed=2, declarations=2), counts)


class DeltaSamples(unittest.TestCase):
    def test_fixed_seed_twenty_per_rule_and_smaller_groups_are_complete(self):
        before, after = {}, {}
        for n in range(50):
            r = {k: "" for k in bf.FIELDS}
            r.update(address=str(n), status="todo")
            before[str(n)] = r
            after[str(n)] = dict(r, status="done", evidence="one" if n < 45 else "two")
        groups, sample = bf2_delta.select(before, after, 20261128)
        self.assertEqual((45, 5), (len(groups["one"]), len(groups["two"])))
        self.assertEqual((20, 5), (len(sample["one"]), len(sample["two"])))
        self.assertEqual(sample, bf2_delta.select(dict(reversed(list(before.items()))),
                                                dict(reversed(list(after.items()))), 20261128)[1])


if __name__ == "__main__":
    unittest.main()
