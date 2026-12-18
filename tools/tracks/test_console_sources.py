"""Synthetic source metadata; no retail strings or images."""
import unittest
from pathlib import Path
import tempfile

import console_sources as s
import console_bindings as c


class HandwrittenSources(unittest.TestCase):
    def test_named_defaults_apply_to_macro_bindings(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            core = root / "Code/BF2/Core"
            core.mkdir(parents=True)
            (core / "ConsoleObjectMacro.h").write_text(
                '#define BF2_CONSOLE_METHOD(fn, target) class BF2_CC_NAME : public ConsoleObjectBaseImpl { '
                'BF2_CC_HEAD(fn, 0, 1, 1, "void", false) void executeObjectMethod() {} };\n')
            (root / "Code/BF2/Fixture.cpp").write_text('''
SetConsoleClassDefaults defaults("First", 2, 0);
BF2_CONSOLE_METHOD(run, firstTarget)
BF2_CONSOLE_OBJECT("Second", 1, 0)
BF2_CONSOLE_METHOD(run, secondTarget)
SetConsoleClassDefaults moreDefaults("Third", 2, 0);
BF2_CONSOLE_METHOD(run, thirdTarget)
''')
            rows = [r for r in c.source_sites(root) if r["file"] == "Code/BF2/Fixture.cpp"]
            self.assertEqual([(r["prefix"], r["name"], r["shape"]) for r in rows],
                             [(name, "run", ("0", "1", "1")) for name in ("first", "second", "third")])

    def test_inherited_constructor_defaults_and_template_instance(self):
        raw = '''
SetConsoleClassDefaults defaults("Fixture", 2, 0);
class Base : public ConsoleObjectBaseImpl {
public:
 Base(const char* name, int kind, int low, int high, int extra = 0) {
  m_objectName = consoleDefaultName(); m_functionName = name;
  m_type = kind; m_minNoArgs = low; m_maxNoArgs = high;
 }
 bool isObjectActive() const override { return true; }
};
template<class T> class Derived final : public Base {
public:
 using Base::Base;
 void setArgFromString(int, const std::string&) override {}
};
Derived<int> binding("run", 0, 1, 2);
'''
        rs = s.sites(raw, "fixture.cpp", {})
        self.assertEqual(len(rs), 1)
        self.assertEqual((rs[0]["prefix"], rs[0]["name"], rs[0]["shape"]), ("fixture", "run", ("0", "1", "2")))
        self.assertEqual(rs[0]["members"], {"isObjectActive", "setArgFromString"})
        self.assertEqual(rs[0]["line"], raw[:raw.index('Derived<int> binding')].count('\n') + 1)

    def test_explicit_base_initializer_and_default_constructor(self):
        raw = '''
SetConsoleClassDefaults defaults("Fixture", 2, 0);
class Base : public ConsoleObjectBaseImpl {
public:
 Base(const char* name, int count) {
  m_objectName = consoleDefaultName(); m_functionName = name;
  m_type = 0; m_minNoArgs = m_maxNoArgs = count;
 }
};
class Derived : public Base {
public:
 Derived() : Base("run", 3) {}
 void executeObjectMethod() {}
};
static Derived binding;
'''
        rs = s.sites(raw, "fixture.cpp", {})
        self.assertEqual([(r["name"], r["shape"]) for r in rs], [("run", ("0", "3", "3"))])
        raw = raw.replace('Base("run", 3)', 'Base("run", computed())')
        self.assertEqual(s.sites(raw, "fixture.cpp", {}), [])

    def test_duplicate_source_spelling_remains_ambiguous(self):
        site = dict(prefix="fixture", name="run", shape=("0", "1", "1"), file="fixture.cpp", line=1,
                    macro="class:Binding", members={"setArgFromString"})
        row = dict(console_name="fixture.run", type=0, min_args=1, max_args=1)
        c.tie_source(row, c.source_index([site, site]))
        self.assertEqual(row["source_reason"], "duplicate name")
        self.assertFalse(row["file"])


if __name__ == "__main__":
    unittest.main()
