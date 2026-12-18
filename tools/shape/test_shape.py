"""Synthetic instruction fixtures for cross-architecture shape extraction."""
import collections
import contextlib
import dataclasses
import importlib.util
import io
import struct
import sys
import tempfile
import unittest
from unittest import mock
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import shape


class Image:
    def __init__(self, bits=32):
        self.bits = bits
        self.data = {0x9000: struct.pack("<f", 100.0), 0x9010: struct.pack("<d", 0.25),
                     0x9020: b"example\0"}

    def read(self, address, width, readonly=False):
        data = self.data.get(address)
        return data[:width] if data and len(data) >= width else None

    def section(self, address):
        return True if address in self.data else None

    def string(self, address):
        return "example" if address == 0x9020 else None


def extract(text, bits=32, size=0x100):
    instructions = []
    for line in text.strip().splitlines():
        address, instruction = line.strip().split(":", 1)
        parts = instruction.strip().split(None, 1)
        instructions.append((int(address, 16), parts[0], parts[1] if len(parts) > 1 else ""))
    return shape.extract(shape.Symbol(0x1000, size, "_ZN4Test1fEv", "Test::f()"), instructions, Image(bits), {})


class ExtractionTests(unittest.TestCase):
    def test_packed_add_counts_every_register_lane(self):
        for register, lanes in (("xmm", 4), ("ymm", 8), ("zmm", 16)):
            with self.subTest(register=register):
                scalar = extract("\n".join(f"{0x1000 + i * 4:x}: addss xmm0,xmm1" for i in range(lanes)), bits=64)
                packed = extract(f"1000: vaddps {register}0,{register}0,{register}1", bits=64)
                self.assertEqual(packed.arithmetic["add"], lanes)
                self.assertEqual(shape.compare(scalar, packed)[2]["arithmetic"], "equal")
                self.assertEqual(shape.compare(scalar, packed)[0], "equal")
                doubles = extract(f"1000: vaddpd {register}0,{register}0,{register}1", bits=64)
                self.assertEqual(doubles.arithmetic["add"], lanes // 2)
        legacy = extract("1000: addps xmm0,xmm1", bits=64)
        self.assertEqual(legacy.arithmetic["add"], 4)
        scalar = extract("1000: vaddss xmm0,xmm0,xmm1", bits=64)
        self.assertEqual(scalar.arithmetic["add"], 1)

    def test_wide_constants_include_upper_lanes(self):
        for register, size, lanes, suffix, fmt in (("ymm", "YMMWORD", 8, "ps", "f"),
                                                  ("zmm", "ZMMWORD", 8, "pd", "d")):
            with self.subTest(register=register):
                image = Image(64)
                instructions = [(0x1000, "vmovu" + suffix, f"{register}0,{size} PTR [rip+0x8000] # 9040 <constant>")]
                symbol = shape.Symbol(0x1000, 16, "f", "Test::f()")
                values = list(range(1, lanes + 1))
                image.data[0x9040] = struct.pack("<" + fmt * lanes, *values)
                a = shape.extract(symbol, instructions, image, {})
                values[-1] = 100
                image.data[0x9040] = struct.pack("<" + fmt * lanes, *values)
                b = shape.extract(symbol, instructions, image, {})
                self.assertEqual(len(a.floats), lanes)
                self.assertEqual(a.floats[:lanes // 2], b.floats[:lanes // 2])
                self.assertEqual(shape.compare(a, b)[2]["floats"], "different")
                self.assertEqual(shape.compare(a, b)[0], "different")

    def test_scalar_and_conversion_memory_widths(self):
        for mnemonic, register, size, fmt, lanes in (
                ("vaddss", "xmm", "DWORD", "f", 1), ("vaddsd", "xmm", "QWORD", "d", 1),
                ("vaddps", "ymm", "YMMWORD", "f", 8), ("vaddpd", "ymm", "YMMWORD", "d", 4),
                ("vcvttps2dq", "ymm", "YMMWORD", "f", 8)):
            with self.subTest(mnemonic=mnemonic):
                image = Image(64)
                image.data[0x9040] = struct.pack("<" + fmt * lanes, *range(1, lanes + 1))
                operands = f"{register}0," + (f"{register}1," if "add" in mnemonic else "")
                operands += f"{size} PTR [rip+0x8000] # 9040 <constant>"
                s = shape.extract(shape.Symbol(0x1000, 16, "f", "Test::f()"),
                                  [(0x1000, mnemonic, operands)], image, {})
                self.assertEqual(len(s.floats), lanes)
                self.assertFalse(s.unsupported)
                self.assertEqual(s.arithmetic["add" if "add" in mnemonic else "to_integer"], lanes)

    def test_scalar_float_conversion_uses_source_precision(self):
        for mnemonic, size, fmt in (("cvtss2sd", "DWORD", "f"), ("cvtsd2ss", "QWORD", "d")):
            image = Image(64)
            image.data[0x9040] = struct.pack("<" + fmt, 1.0)
            s = shape.extract(shape.Symbol(0x1000, 16, "f", "Test::f()"),
                              [(0x1000, mnemonic, f"xmm0,{size} PTR [rip+0x8000] # 9040 <constant>")], image, {})
            self.assertFalse(s.unsupported)
            self.assertEqual(s.floats, [f"f{8 * struct.calcsize(fmt)}:" + image.data[0x9040][::-1].hex()])

    def test_unknown_instructions_and_operand_forms_are_not_compared(self):
        for instruction in ("vfmadd132ps ymm0,ymm1,ymm2", "vaddps zmm0{k1},zmm1,zmm2",
                            "vaddps zmm0,zmm1,DWORD PTR [rax]{1to16}", "vaddss ymm0,ymm1,ymm2",
                            "vaddps ymm0,xmm1,ymm2", "vaddps ymm0,ymm1,XMMWORD PTR [rax]",
                            "vaddps ymm0,ymm1", "vaddps ymm0,ymm1,YMMWORD PTR [ymm2]",
                            "addps ymm0,ymm1", "paddd xmm0,xmm1", "madeup eax,ebx",
                            "vcvttpd2dq xmm0,ymm1",
                            "vcmpmadeupps ymm0,ymm1,ymm2",
                            "lock madeup DWORD PTR [rax],ebx", "(bad)"):
            with self.subTest(instruction=instruction):
                s = extract("1000: " + instruction, bits=64)
                self.assertTrue(s.unsupported)
                verdict, _, components, _, _ = shape.compare(s, s)
                self.assertEqual(verdict, "not_compared")
                self.assertEqual(set(components.values()), {"not_compared"})

    def test_target_names_do_not_change_instruction_coverage(self):
        s = extract("1000: call 2000 <Example::{lambda(mm0)#1}::operator()()>", bits=64)
        self.assertFalse(s.unsupported)
        s = extract("1000: cvttss2si eax,DWORD PTR [rdi]", bits=64)
        self.assertFalse(s.unsupported)
        self.assertEqual(s.arithmetic["to_integer"], 1)

    def test_unsupported_body_cannot_be_hidden_by_folding(self):
        unknown = extract("1000: vfmadd132ps ymm0,ymm1,ymm2", bits=64)
        wrapper = shape.Shape(calls=["helper"], instructions=1)
        self.assertEqual(shape.fold(wrapper, unknown, {"helper": unknown})[1], [])
        expansion = dataclasses.replace(unknown, structural_folds=["outline:helper"])
        self.assertEqual(shape.compare(wrapper, wrapper, entry_a=expansion)[0], "not_compared")

    def test_vector_and_tail_byte_reconstruct_one_literal(self):
        image = Image(64)
        image.data[0x9040] = b"LookAroundTrigge"
        instructions = [(0x1000, "mov", "QWORD PTR [rsp+0x8],0x11"),
                        (0x1005, "movdqa", "xmm0,XMMWORD PTR [rip+0x8000] # 9040 <literal>"),
                        (0x100a, "mov", "BYTE PTR [rax+0x10],0x72"),
                        (0x100e, "movups", "XMMWORD PTR [rax],xmm0")]
        s = shape.extract(shape.Symbol(0x1000, 0x100, "f", "Test::f()"), instructions, image, {})
        self.assertEqual(s.strings, ["LookAroundTrigger"])
        self.assertTrue(s.string_wrapper)

    def test_entry_jump_is_distinct_from_conditional_tail_call(self):
        a = extract("1000: sub rdi,0x144\n1007: jmp 2000 <Target::f()>", bits=64)
        self.assertEqual(a.entry_target, "Target::f()")
        b = extract("1000: jne 1008 <Test::f()+0x8>\n1004: jmp 2000 <Target::f()>\n1008: ret", bits=64)
        self.assertEqual(b.entry_target, "")
        c = extract("1000: mov DWORD PTR [rdi+0x20],0x64\n1007: jmp 2000 <Target::f()>", bits=64)
        self.assertEqual(c.entry_target, "")
        d = extract("1000: push ebp\n1001: mov ebp,esp\n1003: pop ebp\n1004: jmp 2000 <Target::f()>")
        self.assertEqual(d.entry_target, "Target::f()")

    def test_conditional_cold_edge_is_attached_to_parent(self):
        s = extract("1000: jne 2000 <Test::f() [clone .cold]+0x12>\n1004: ret")
        self.assertEqual(s.outline_targets, ["Test::f() [clone .cold]"])
        cold = shape.Shape(calls=["cleanup"], instructions=400)
        syms = [dict(address=0x1000, size=10, raw="f", name="Test::f()"),
                dict(address=0x2000, size=10, raw="cold", name=s.outline_targets[0])]
        d = shape.definitions({"symbols": syms, "shapes": {
            "1000:f": dataclasses.asdict(s), "2000:cold": dataclasses.asdict(cold)}})
        self.assertEqual(d["Test::f()"].calls, ["cleanup"])

    def test_guard_records_compared_virtual_slot_not_first_inline_call(self):
        image = Image(64)
        syms = {0x2000: [shape.Symbol(0x2000, 1, "setter", "Setter::f()") ]}
        instructions = [(0x1000, "mov", "rax,QWORD PTR [rdi]"),
                        (0x1003, "mov", "rcx,QWORD PTR [rax+0x30]"),
                        (0x1007, "mov", "rdx,0x2000"), (0x100b, "cmp", "rcx,rdx"),
                        (0x100f, "call", "QWORD PTR [rax+0x10]"),
                        (0x1014, "mov", "rax,QWORD PTR [rdi]"),
                        (0x1017, "call", "QWORD PTR [rax+0x30]")]
        # Save the fallback register across a call using a callee-saved register.
        instructions[1] = (0x1003, "mov", "rbx,QWORD PTR [rax+0x30]")
        instructions[3] = (0x100b, "cmp", "rbx,rdx")
        instructions[-1] = (0x1017, "jmp", "rbx")
        s = shape.extract(shape.Symbol(0x1000, 0x100, "f", "Test::f()"), instructions, image, syms)
        self.assertEqual(s.guards, [["virtual, slot 6", "Setter::f()"]])

    def test_x87_and_sse_operation_classes(self):
        x87 = extract("""
        1000: fadd st,st(0)
        1002: fsubrp st(1),st
        1004: fmulp st(1),st
        1006: fdiv DWORD PTR [eax]
        1008: fsqrt
        100a: fucomip st,st(1)
        100c: fistp DWORD PTR [esp]
        """)
        sse = extract("""
        1000: addss xmm0,xmm1
        1004: subss xmm0,xmm1
        1008: mulss xmm0,xmm1
        100c: divss xmm0,xmm1
        1010: sqrtss xmm0,xmm0
        1014: ucomiss xmm0,xmm1
        1018: cvttss2si eax,xmm0
        """, bits=64)
        self.assertEqual(x87.arithmetic, dict.fromkeys(shape.OPS, 1))
        self.assertEqual(x87.arithmetic, sse.arithmetic)

    def test_multiply_instead_of_add_is_detected(self):
        expected = extract("1000: fadd st,st(0)")
        corrected = extract("1000: addss xmm0,xmm0", bits=64)
        wrong = extract("1000: mulss xmm0,xmm0", bits=64)
        self.assertEqual(shape.compare(expected, corrected)[0], "equal")
        self.assertEqual(shape.compare(expected, wrong)[2]["arithmetic"], "different")

    def test_readonly_float_bit_patterns_and_immediate_candidates(self):
        s = extract("""
        1000: fld DWORD PTR ds:0x9000
        1006: fadd QWORD PTR ds:0x9010
        100c: mov DWORD PTR [eax+0x20],0x42c80000
        """)
        self.assertEqual(s.floats, ["f32:42c80000", "f64:3fd0000000000000", "candidate_f32:42c80000"])

    def test_default_constant_changes_are_detected(self):
        a = extract("1000: mov DWORD PTR [eax+0x20],0x42c80000")
        b = extract("1000: mov DWORD PTR [eax+0x40],0x43fa0000", bits=64)
        self.assertEqual(shape.compare(a, b)[2]["floats"], "different")
        self.assertEqual(shape.compare(a, b)[2]["integers"], "different")

    def test_rip_relative_constants_and_strings(self):
        s = extract("""
        1000: movss xmm0,DWORD PTR [rip+0x7ff8] # 9000 <constant>
        1008: lea rsi,[rip+0x8011] # 9020 <literal>
        """, bits=64)
        self.assertEqual(s.floats, ["f32:42c80000"])
        self.assertEqual(s.strings, ["example"])

    def test_register_immediate_moved_to_float_register(self):
        s = extract("""
        1000: mov eax,0x42c80000
        1005: movd xmm0,eax
        """, bits=64)
        self.assertEqual(s.floats, ["f32:42c80000"])

    def test_provenance_at_join_after_return_has_no_false_fallthrough(self):
        s = extract("""
        1000: mov rbx,rdi
        1003: test eax,eax
        1005: jne 1010 <Test::f()+0x10>
        1007: ret
        1010: mov DWORD PTR [rbx+0x40],0x0
        """, bits=64)
        self.assertEqual(s.fields_written, [0x40])

    def test_integer_filter_excludes_stack_addresses_masks_small_bounds(self):
        s = extract("""
        1000: sub esp,0x80
        1004: mov eax,0x9020
        1008: cmp eax,0x10
        100c: and eax,0x7fffffff
        1010: cmp eax,0x64
        1014: mov DWORD PTR [ebp-0x60],0x1f4
        """)
        self.assertEqual(s.integers, [100, 500])
        self.assertEqual(s.strings, ["example"])

    def test_virtual_slot_is_scaled_by_pointer_width(self):
        a = extract("""
        1000: push ebp
        1001: mov ebp,esp
        1003: mov esi,DWORD PTR [ebp+0x8]
        1006: mov eax,DWORD PTR [esi]
        1008: call DWORD PTR [eax+0x38]
        """)
        b = extract("""
        1000: mov rax,QWORD PTR [rdi]
        1003: call QWORD PTR [rax+0x70]
        """, bits=64)
        self.assertEqual(a.calls, ["virtual, slot 14"])
        self.assertEqual(a.calls, b.calls)

    def test_loaded_virtual_register_and_unknown_function_pointer(self):
        s = extract("""
        1000: mov rax,QWORD PTR [rdi]
        1003: mov rax,QWORD PTR [rax+0x70]
        1007: call rax
        1009: call rdx
        """, bits=64)
        self.assertEqual(s.calls, ["virtual, slot 14", "indirect, unresolved"])
        self.assertEqual(s.unknown_indirect, 1)

    def test_this_field_offsets_are_reported_but_compared_by_count(self):
        a = extract("""
        1000: push ebp
        1001: mov ebp,esp
        1003: mov esi,DWORD PTR [ebp+0x8]
        1006: fld DWORD PTR [esi+0x20]
        1009: fstp DWORD PTR [esi+0x24]
        """)
        b = extract("""
        1000: movss xmm0,DWORD PTR [rdi+0x40]
        1005: movss DWORD PTR [rdi+0x48],xmm0
        """, bits=64)
        self.assertEqual(a.fields_read, [0x20])
        self.assertEqual(b.fields_written, [0x48])
        self.assertEqual(shape.compare(a, b)[0], "equal")
        # A write to the wrong member, keeping the number of accesses, is a
        # deliberate blind spot of a count-only cross-architecture comparison.
        c = dataclasses.replace(b, fields_written=[0x50])
        self.assertEqual(shape.compare(b, c)[0], "equal")

    def test_ignored_argument_can_have_the_same_shape_as_stored_argument(self):
        a = extract("1000: mov DWORD PTR [rdi+0x20],0x0", bits=64)
        b = extract("1000: mov DWORD PTR [rdi+0x20],esi", bits=64)
        self.assertEqual(shape.compare(a, b)[0], "equal")

    def test_branches_and_back_edges(self):
        s = extract("""
        1000: test eax,eax
        1002: je 1010 <Test::f()+0x10>
        1004: sub eax,0x1
        1007: jne 1004 <Test::f()+0x4>
        1009: jmp 1000 <Test::f()>
        """)
        self.assertEqual((s.branches, s.loops), (2, 2))
        self.assertEqual(s.calls, [])

    def test_direct_calls_plt_and_tail_calls(self):
        s = extract("""
        1000: call 2000 <Example::a()>
        1005: call 2010 <sqrtf@plt>
        100a: jmp 2020 <Example::b()>
        """)
        self.assertEqual(s.calls, ["Example::a()", "sqrtf", "Example::b()"])


class ComparisonTests(unittest.TestCase):
    def test_public_literals_do_not_publish_machine_paths(self):
        prefix = "/" + "home" + "/example/checkout/"
        self.assertEqual(shape.public_literal(prefix + "Code/BF2/Core/../Math/Test.h"), "Code/BF2/Math/Test.h")
        self.assertTrue(shape.public_literal(prefix + "other/file").startswith("<absolute-path:"))
        self.assertNotEqual(shape.public_literal(prefix + "a"), shape.public_literal(prefix + "b"))
        self.assertEqual(shape.public_literal("Game/Objects/File.cpp"), "Game/Objects/File.cpp")

    def test_matching_forwarders_do_not_inherit_callee_noise(self):
        raw = shape.Shape(calls=["helper"], instructions=10)
        expanded = shape.Shape(calls=["allocation"], integers=[100], instructions=200,
                               structural_folds=["entry:helper"])
        self.assertEqual(shape.compare(raw, raw, entry_b=expanded)[0], "equal")
        self.assertEqual(shape.compare(raw, shape.Shape(instructions=1), entry_b=expanded)[0], "different")

    def test_numbered_console_names_are_unstable_even_with_exact_mangling(self):
        for name in ("ConsoleClass718::executeObjectMethod()", "world::ConsoleClass132::checkObjectRange(bool)"):
            s = dict(address=1, size=10, raw="same", name=name)
            self.assertEqual(list(shape.match_symbols({"symbols": [s]}, {"symbols": [s]}))[0][2], "unstable_name")

    def test_literal_sets_ignore_reference_multiplicity(self):
        a = shape.Shape(strings=["literal", "literal"], instructions=1)
        b = shape.Shape(strings=["literal"], instructions=1)
        self.assertEqual(shape.compare(a, b)[0], "equal")

    def test_literal_wrapper_construction_noise_and_changed_literal(self):
        a = shape.Shape(calls=["std::string::string(char const*)"], strings=["literal"], instructions=20,
                        integers=[17], string_wrapper=True)
        b = shape.Shape(calls=["std::string::_M_create(unsigned long&, unsigned long)"],
                        strings=["literal"], floats=["f64:6162636465666768"], instructions=30,
                        branches=1, string_wrapper=True)
        self.assertEqual(shape.compare(a, b)[0], "equal_after_folding")
        b.strings = ["changed"]
        self.assertEqual(shape.compare(a, b)[2]["strings"], "different")
        b.strings = ["literal"]
        b.string_wrapper = False
        self.assertEqual(shape.compare(a, b)[0], "different")

    def test_speculative_inline_folds_concrete_callee_keeps_virtual_fallback(self):
        body = shape.Shape(calls=["effect"], instructions=10, integers=[100])
        a = shape.Shape(calls=["virtual, slot 3"], instructions=10)
        b = shape.Shape(calls=["virtual, slot 3", "effect"], integers=[100], branches=1,
                        guards=[["virtual, slot 3", "setter"]], instructions=30)
        self.assertEqual(shape.compare(a, b, {"setter": body})[0], "equal_after_folding")
        self.assertIn("guarded:setter", shape.compare(a, b, {"setter": body})[3])
        b.integers = [500]
        self.assertEqual(shape.compare(a, b, {"setter": body})[2]["integers"], "different")

    def test_speculative_inline_requires_unique_slot(self):
        a = shape.Shape(calls=["virtual, slot 3", "virtual, slot 3"], instructions=10)
        b = shape.Shape(guards=[["virtual, slot 3", "setter"]], instructions=10)
        self.assertEqual(shape.speculative(a, b, {"setter": shape.Shape(instructions=1)})[1], [])
        a.calls = ["virtual, slot 3"]
        b.calls = ["virtual, slot 3"]
        b.guards.append(["virtual, slot 3", "other_setter"])
        bodies = {n: shape.Shape(instructions=1) for n in ("setter", "other_setter")}
        self.assertEqual(shape.speculative(a, b, bodies)[1], [])

    def test_structural_folding_follows_entry_and_large_outlines(self):
        syms, shapes = [], {}
        for address, name, body in (
            (1, "thunk", shape.Shape(calls=["parent"], entry_target="parent", instructions=2)),
            (2, "parent", shape.Shape(calls=["parent [clone .part.0]"], instructions=10)),
            (3, "parent [clone .part.0]", shape.Shape(calls=["interior:parent [clone .cold]"], instructions=600)),
            (4, "parent [clone .cold]", shape.Shape(calls=["effect"], instructions=400))):
            syms.append(dict(address=address, size=1, raw=name, name=name))
            shapes[f"{address:x}:{name}"] = dataclasses.asdict(body)
        d = shape.definitions({"symbols": syms, "shapes": shapes})
        self.assertEqual(d["thunk"].calls, ["effect"])
        self.assertEqual(d["thunk"].instructions, 1010)
        self.assertEqual(len(d["thunk"].structural_folds), 3)
        # Entry/outline equivalence is symmetric.
        body = shape.Shape(calls=["effect"], instructions=1010)
        self.assertEqual(shape.compare(d["thunk"], body)[0], "equal_after_folding")
        self.assertEqual(shape.compare(body, d["thunk"])[0], "equal_after_folding")

    def test_entry_cycles_terminate(self):
        syms, shapes = [], {}
        for address, name, target in ((1, "a", "b"), (2, "b", "a")):
            syms.append(dict(address=address, size=1, raw=name, name=name))
            shapes[f"{address:x}:{name}"] = dataclasses.asdict(shape.Shape(calls=[target], entry_target=target, instructions=1))
        self.assertEqual(set(shape.definitions({"symbols": syms, "shapes": shapes})), {"a", "b"})

    def test_one_level_fold_and_order(self):
        body = shape.Shape(calls=["leaf"], arithmetic={**dict.fromkeys(shape.OPS, 0), "multiply": 1}, instructions=3)
        a = shape.Shape(calls=["helper", "after"], instructions=8)
        b = shape.Shape(calls=["leaf", "after"], arithmetic=dict(body.arithmetic), instructions=8)
        verdict, score, components, fa, fb = shape.compare(a, b, {"helper": body})
        self.assertEqual(verdict, "equal_after_folding")
        self.assertEqual(score, 0)
        self.assertEqual(fa, ["helper"])
        self.assertEqual(components["arithmetic"], "equal_after_folding")
        b.calls.reverse()
        self.assertEqual(shape.compare(a, b, {"helper": body})[2]["call_order"], "different")

    def test_folding_must_not_mix_incompatible_component_views(self):
        ops = {**dict.fromkeys(shape.OPS, 0), "multiply": 1}
        body = shape.Shape(calls=["leaf"], floats=["f32:3f800000"], arithmetic=ops, instructions=3)
        a = shape.Shape(calls=["helper"], instructions=8)
        b = shape.Shape(calls=["leaf"], arithmetic=dict(ops), instructions=8)
        verdict, _, per_component, _, _ = shape.compare(a, b, {"helper": body})
        self.assertEqual(verdict, "different")
        self.assertEqual(per_component["floats"], "different")

    def test_ambiguous_names_do_not_select_arbitrary_body(self):
        original = {"symbols": [dict(address=1, size=10, raw="old", name="Example::f()")]}
        rebuilt = {"symbols": [dict(address=2, size=10, raw="new1", name="Example::f()"),
                               dict(address=3, size=10, raw="new2", name="Example::f()")]}
        self.assertEqual(list(shape.match_symbols(original, rebuilt))[0][2], "ambiguous")

    def test_exact_mangling_preserves_constructor_variants(self):
        a = dict(address=1, size=10, raw="_ZN7ExampleC1Ev", name="Example::Example()")
        b = dict(address=2, size=10, raw="_ZN7ExampleC2Ev", name="Example::Example()")
        c = dict(address=3, size=10, raw=a["raw"], name=a["name"])
        self.assertEqual(list(shape.match_symbols({"symbols": [a]}, {"symbols": [b, c]}))[0][1], c)

    def test_missing_body_is_unavailable(self):
        self.assertEqual(shape.compare(shape.Shape(), shape.Shape(instructions=1))[0], "unavailable")

    def test_unknown_indirect_is_incomplete_even_when_equal(self):
        s = shape.Shape(calls=["indirect, unresolved"], unknown_indirect=1, instructions=1)
        self.assertEqual(shape.compare(s, s)[0], "incomplete")

    def test_narrow_integer_types_are_not_normalized_together(self):
        self.assertNotEqual(shape.normalize("Example::f(unsigned int)"), shape.normalize("Example::f(unsigned long)"))

    def test_observations_do_not_apply_to_another_binary_snapshot(self):
        symbol = dict(address=0x1000, size=1, raw="example", name="example")
        image = {"sha256": "current", "symbols": [symbol],
                 "shapes": {"1000:example": dataclasses.asdict(shape.Shape(instructions=1))}}
        with tempfile.TemporaryDirectory() as temp:
            observations = Path(temp) / "observations.csv"
            observations.write_text("original_address,hand_verdict,hand_evidence,original_sha256,rebuilt_sha256\n"
                                    "0x00001000,real_difference,old observation,old,old\n")
            _, rows = shape.generate(image, image, reviews=observations)
        self.assertEqual(rows[0]["verdict"], "equal")
        self.assertEqual(rows[0]["hand_verdict"], "stale_observation")


class TableTests(unittest.TestCase):
    def image(self):
        syms = [dict(address=address, size=1, raw=name, name=name) for address, name in
                ((0x1000, "first"), (0x2000, "second"), (0x3000, "third"))]
        return {"sha256": "input-hash", "symbols": syms, "shapes": {
            f'{s["address"]:x}:{s["raw"]}': dataclasses.asdict(shape.Shape(instructions=1)) for s in syms}}

    def test_unsupported_reason_is_retained_without_optional_evidence(self):
        image = self.image()
        image["shapes"]["1000:first"]["unsupported"] = ["0x1000: unsupported instruction"]
        with mock.patch.object(shape, "DETAIL_LIMIT", 0):
            data, rows = shape.generate(image, image)
        self.assertEqual(rows[0]["verdict"], "not_compared")
        with tempfile.TemporaryDirectory() as temp:
            target = Path(temp) / "compact.csv"
            target.write_text(data)
            row = next(shape.table_rows(target))
        self.assertEqual(row["arithmetic"], "not_compared")
        self.assertIn("0x1000: unsupported instruction", row["reason"])
        self.assertFalse(row["evidence"])

    def test_compact_details_provenance_and_stable_order(self):
        image = self.image()
        with tempfile.TemporaryDirectory() as temp:
            observed = Path(temp) / "observations.csv"
            observed.write_text("original_address,hand_verdict,hand_evidence,original_sha256,rebuilt_sha256\n"
                                "0x00003000,build_artifact,observed,input-hash,input-hash\n")
            with mock.patch.object(shape, "DETAIL_LIMIT", 1):
                data, rows = shape.generate(image, image, reviews=observed)
                self.assertEqual(shape.compact_table(list(reversed(rows)), "input-hash", "input-hash",
                                                      {"0x00003000"}), data)
            target = Path(temp) / "compact.csv"
            target.write_text(data)
            compact = list(shape.table_rows(target))
            self.assertEqual([r["original_address"] for r in compact], [r["original_address"] for r in rows])
            self.assertTrue(compact[0]["evidence"])
            self.assertFalse(compact[1]["evidence"])
            self.assertIn('"hand_evidence":"observed"', compact[2]["evidence"])
            self.assertEqual(compact[0]["arithmetic"], "equal")
            self.assertNotIn("rank", compact[0])
            self.assertNotIn("original_sha256", compact[0])
            self.assertEqual(data.count("input-hash"), 2)
            for row in rows:
                row["rank"] += 100
            # Rank changes outside the evidence selection do not rewrite other rows.
            a = shape.compact_table(rows, "a", "b", set())
            rows[1]["score"] = 10
            rows[1]["rank"] += 1
            b = shape.compact_table(rows, "a", "b", set())
            self.assertEqual(sum(x != y for x, y in zip(a.splitlines(), b.splitlines())), 1)
            full, _ = shape.generate(image, image, compact=False)
            target.write_text(full)
            self.assertEqual(list(shape.table_rows(target))[0]["arithmetic"], "equal")

    def test_check_missing_changed_exact_and_tool_errors(self):
        image = self.image()
        with tempfile.TemporaryDirectory() as temp:
            target = Path(temp) / "compact.csv"
            full = Path(temp) / "complete.csv"
            argv = ["--ledger", str(Path(temp) / "ledger.csv"), "--reviews", str(Path(temp) / "none.csv"),
                    "--output", str(target)]
            # Missing ledger is an input error; optional observations can be absent.
            with mock.patch.object(shape, "extract_image", return_value=image), \
                    contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(shape.main(argv + ["--check"]), 2)
                Path(argv[1]).write_text("address,status,file\n")
                self.assertEqual(shape.main(argv + ["--check"]), 1)
                self.assertFalse(target.exists())
                self.assertEqual(shape.main(argv), 0)
                expected = target.read_bytes()
                self.assertFalse(full.exists())
                self.assertEqual(shape.main(argv + ["--check"]), 0)
                self.assertEqual(target.read_bytes(), expected)
                target.write_bytes(expected + b"\n")
                self.assertEqual(shape.main(argv + ["--check"]), 1)
                self.assertEqual(target.read_bytes(), expected + b"\n")
                self.assertEqual(shape.main(argv + ["--full-output", str(full)]), 0)
                full.unlink()
                self.assertEqual(shape.main(argv + ["--check"]), 0)
            with mock.patch.object(shape, "extract_image", side_effect=RuntimeError("objdump failed")), \
                    contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(shape.main(argv + ["--check"]), 2)
            broken = Path(temp) / "broken.elf"
            broken.write_bytes(b"\x7fELF")
            with mock.patch.object(shape.subprocess, "check_output", return_value=""), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(shape.main(argv + ["--original", str(broken), "--check"]), 2)


if __name__ == "__main__":
    unittest.main()
