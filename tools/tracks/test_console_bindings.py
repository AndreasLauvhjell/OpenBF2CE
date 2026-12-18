#!/usr/bin/env python3
"""Synthetic console metadata fixtures; no game content or image strings."""
import collections
import csv
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import console_bindings as c
import name_map as n


def ins(mn, *ops, address=1):
    return c.Insn(address, mn, ops)


def binding(name="fixture.run", image=c.CLIENT, base=1000):
    r = dict.fromkeys(c.FIELDS, "")
    r.update(image=image, console_name=name, constructor=c.hx(base - 1),
             instance=c.hx(base + 100), vtable=c.hx(base + 200),
             type="0", min_args="1", max_args="1", dynamic="1",
             slots=";".join(c.hx(base + i) for i in range(len(c.SLOTS))))
    return r


def site(name="run", path="Code/BF2/Fixture.cpp", **extra):
    return dict(prefix="fixture", name=name, file=path, line=10,
                macro="BF2_CONSOLE_METHOD_1", members=set(c.SLOTS[22:31]) | {"~ConsoleClass", "ConsoleClass"},
                shape=("0", "1", "1"), **extra)


class ConsoleBindings(unittest.TestCase):
    def test_constants_aliases_volatile_calls_and_control_flow(self):
        result = c.walk([
            ins("MOV", "ESI", "ECX"), ins("MOV", "EAX", "0x1234"),
            ins("MOV", "dword ptr [ESI + 0xc]", "EAX"),
            ins("CALL", "0x40"), ins("MOV", "dword ptr [ESI + 0x10]", "EAX"),
            ins("MOV", "EAX", "0x1"), ins("MOV", "AL", "byte ptr [EDX]"),
            ins("MOV", "dword ptr [ESI + 0x14]", "EAX"),
            ins("JNZ", "0x50"), ins("MOV", "dword ptr [ESI + 0x18]", "0x99"),
        ], {"ECX": c.SENTINEL})
        self.assertEqual(dict(result), {c.SENTINEL + 12: {0x1234}})
        self.assertEqual(c.walk([ins("MOV", "EAX", "0x1"), ins("AND", "EAX", "EAX"),
                                ins("MOV", "[0x100]", "EAX")]), {})

    def test_metadata_stores_keep_global_tokens_and_zero(self):
        result = c.walk([ins("MOV", "ESI", "ECX"), ins("MOV", "EAX", "[0x100]"),
                         ins("MOV", "dword ptr [ESI + 0x8]", "EAX"),
                         ins("AND", "dword ptr [ESI + 0x18]", "0x0")], {"ECX": c.SENTINEL})
        self.assertEqual(result[c.SENTINEL + 8], {("global", 0x100)})
        self.assertEqual(result[c.SENTINEL + 24], {0})

    def test_crt_uses_import_thunk_and_actual_pointer_range(self):
        class PE:
            imports = {0x700: "fixture!_initterm"}
            def dword(self, a):
                return {0x800: 10, 0x804: 0, 0x808: 20}[a]
        funcs = {1: [ins("JMP", "dword ptr [0x700]")],
                 2: [ins("PUSH", "0x80c"), ins("PUSH", "0x800"), ins("CALL", "0x1")]}
        self.assertEqual(c.crt_initializers(PE(), funcs), [(0x800, 10), (0x808, 20)])
        with self.assertRaises(ValueError):
            c.crt_initializers(PE(), {1: funcs[1], 2: [ins("CALL", "0x1")]})

    def test_macro_shape_follows_wrapper_and_optional_args(self):
        defs = c.macro_definitions("""#define BF2_CC_HEAD(name, kind, lo, hi, ret, dyn) ignored
#define BF2_CONSOLE_METHOD_1_2(name, target) BF2_CC_HEAD(name, 0, 1, 2, void, true)
#define WRAPPER(name, target) BF2_CONSOLE_METHOD_1_2(name, target)
#define LOOP(name) LOOP(name)
""")
        shape = c.macro_shape("WRAPPER", ["run", "target"], defs)
        self.assertEqual(shape, ("0", "1", "2"))
        self.assertIsNone(c.macro_shape("LOOP", ["run"], defs))
        self.assertIsNone(c.macro_shape('BF2_CC_HEAD', ['run'], defs, dynamic=True))
        self.assertEqual(c.macro_shape('BF2_CC_HEAD', ['run', '0', '1', '1', 'void', 'false'],
                                      defs, dynamic=True), ('0', '1', '1', '0'))
        r = binding()
        s = site()
        s["shape"] = shape
        self.assertFalse(c.compatible(r, s))
        r["max_args"] = "2"
        self.assertTrue(c.compatible(r, s))

    def test_macro_args_arrows_comparisons_nested_types_and_strings(self):
        self.assertEqual(c.split_args('run, std::pair<int, float>, obj->field, a > 0, "a,b", f(1, 2)'),
                         ['run', 'std::pair<int, float>', 'obj->field', 'a > 0', '"a,b"', 'f(1, 2)'])

    def test_source_scan_adjacent_definitions_and_arrow_arguments(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            header = root / "Code/BF2/Core/ConsoleObjectMacro.h"
            header.parent.mkdir(parents=True)
            header.write_text("""#define BF2_CC_HEAD(name, kind, lo, hi, ret, dyn) ignored
#define BF2_CONSOLE_METHOD_1(name, target, T, tag) class BF2_CC_NAME { BF2_CC_HEAD(name, 0, 1, 1, void, true) };
#define BF2_CONSOLE_PROPERTY(name, T, active, get, set, tag) class BF2_CC_NAME { BF2_CC_HEAD(name, 1, 0, 1, T, true) };
""")
            path = root / "Code/BF2/Fixture.cpp"
            path.write_text("""BF2_CONSOLE_OBJECT("Fixture", 2, 0)
// BF2_CONSOLE_METHOD_1(commentOnly, target, int, tag)
BF2_CONSOLE_METHOD_1(run, receiver->run, int, tag)
BF2_CONSOLE_PROPERTY(value, int, receiver != 0, receiver->value, receiver->setValue, tag)
""")
            sites = c.source_sites(root)
            self.assertEqual([(s["prefix"], s["name"], s["shape"]) for s in sites],
                             [("fixture", "run", ("0", "1", "1")), ("fixture", "value", ("1", "0", "1"))])
            self.assertEqual(len(sites[1]["args"]), 6)

    def test_macro_spelling_alone_does_not_establish_shape(self):
        s = site()
        s.pop("shape")
        self.assertFalse(c.compatible(binding(), s))

    def test_name_is_exact_and_duplicate_invocations_are_not_disambiguated(self):
        r = binding()
        c.tie_source(r, c.source_index([site()]))
        self.assertEqual(r["file"], "Code/BF2/Fixture.cpp")
        c.tie_source(r, c.source_index([site(), site(path="Code/BF2/Other.cpp")]))
        self.assertEqual(r["source_reason"], "duplicate name")
        r["console_name"] = "Fixture.run"
        c.tie_source(r, c.source_index([site()]))
        self.assertEqual(r["source_reason"], "no invocation")

    def test_source_fold_requires_every_owner_and_rescans_source(self):
        a, b = binding(), binding("fixture.other", base=2000)
        slots = b["slots"].split(";")
        slots[23] = c.hx(1023)  # one physical executor shared by both classes
        b["slots"] = ";".join(slots)
        with patch.object(c, "read_rows", return_value=[a, b]), \
             patch.object(c, "source_sites", return_value=[site()]):
            claims, _, mixed = c.source_claims(Path("unused"))
        self.assertNotIn(1023, claims)
        self.assertIn(1023, mixed)
        self.assertIn(999, claims)  # the uniquely owned constructor
        with patch.object(c, "read_rows", return_value=[a, b]), \
             patch.object(c, "source_sites", return_value=[site(), site("other")]):
            claims, _, mixed = c.source_claims(Path("unused"))
        self.assertEqual(len(claims[1023]), 2)
        self.assertNotIn(1023, mixed)
        with patch.object(c, "read_rows", return_value=[a]), \
             patch.object(c, "source_sites", return_value=[]):
            claims, _, _ = c.source_claims(Path("unused"))
        self.assertEqual(claims, {})  # stale CSV file/line must never establish a body

    def test_handwritten_override_also_checks_inheriting_folded_owners(self):
        a, b = binding(), binding("fixture.other", base=2000)
        slots = b["slots"].split(";")
        slots[21] = c.hx(1021)
        b["slots"] = ";".join(slots)
        source = site()
        source["members"].add("execute")
        with patch.object(c, "read_rows", return_value=[a, b]), \
             patch.object(c, "source_sites", return_value=[source]):
            claims, _, mixed = c.source_claims(Path("unused"))
        self.assertNotIn(1021, claims)
        self.assertIn(1021, mixed)

    def test_console_slots_fold_relations_and_unique_direct_target(self):
        names, words, linux = {}, {}, []
        for k, name in enumerate(("fixture.run", "fixture.other")):
            va = 0x8000 + k * 1000
            addrs = [10000 + k * 1000 + j for j in range(34)]
            for j, a in enumerate(addrs):
                method = "~ConsoleClass1" if j < 2 else c.SLOTS[j - 1]
                names[a] = "Fixture::(anonymous namespace)::ConsoleClass1::" + method + "()"
                words[va + 4 * j] = a
            linux.append(dict(console_name=name, vtable=c.hx(va), target="Fixture::target()", binary_calls="Fixture::target()"))
        names[30000] = "Fixture::target()"
        a, b = binding(), binding("fixture.other")  # all PE slots folded across classes
        a["direct_calls"] = c.hx(5000)
        b["tail_calls"] = c.hx(5001)
        class ELF:
            def word(self, va):
                return words[va]
        with patch.object(c, "read_rows", return_value=[a, b]), patch.object(n, "table", return_value=linux):
            pairs, relations = n.console_pairs(Path("unused"), ELF(), names)
        self.assertEqual({p.address for p in pairs}, {5000, 5001})
        self.assertEqual(len(relations), 2 * (len(c.SLOTS) - 1) + 2)
        self.assertFalse(n.resolve(pairs)[1])  # folds are recorded, never conflicts
        a["indirect_calls"] = "dword ptr [EAX + 0x4]"
        with patch.object(c, "read_rows", return_value=[a]), patch.object(n, "table", return_value=linux):
            pairs, _ = n.console_pairs(Path("unused"), ELF(), names)
        self.assertNotIn(5000, {p.address for p in pairs})  # receiver getter is not a virtual bound target

    def test_console_holdout_does_not_reseed_its_truth(self):
        consoles = [n.Pair(c.CLIENT, 1, 101, "console", "fixture")]
        strings = {c.CLIENT: {"a": {1}, "b": {1}}, "bf2": {"a": {999}, "b": {999}}}
        stats = n.measure([], [], {}, strings, {}, {}, {"console", "string"}, consoles=consoles)
        self.assertIn(("console", "string", 1, 1, 0), stats)
        self.assertFalse(any(label == evidence == "console" for label, evidence, *_ in stats))

    def test_csv_is_repeatable_and_has_only_public_schema(self):
        a, b = binding(), binding("fixture.other")
        text = c.csv_text([a, b])
        self.assertEqual(text, c.csv_text([b, a]))
        self.assertEqual(csv.DictReader(io.StringIO(text)).fieldnames, c.FIELDS)

    def test_public_table_omits_operands_and_only_keeps_proved_target(self):
        a = binding()
        a.update(linux_class="Fixture", direct_calls=c.hx(5000), fields="dword ptr [EAX + 0x4]")
        linux = [dict(console_name="fixture.run", target="Fixture::run()", binary_calls="Fixture::run()")]
        text = c.public_csv([a], linux)
        self.assertNotIn("dword ptr", text)
        r = list(csv.DictReader(io.StringIO(text)))[0]
        self.assertEqual(tuple(r), tuple(c.PUBLIC_FIELDS))
        self.assertEqual(r["target"], c.hx(5000))
        a["indirect_calls"] = "dword ptr [EAX + 0x4]"
        self.assertEqual(list(csv.DictReader(io.StringIO(c.public_csv([a], linux))))[0]["target"], "")


if __name__ == "__main__":
    unittest.main()
