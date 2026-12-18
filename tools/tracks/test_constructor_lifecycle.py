"""Must-write proofs retain branches, callees, aliases and first-iteration reads."""

import unittest
from unittest.mock import patch
import hashlib

from constructor_lifecycle import Analyzer, Effect, assess, entrypoints, family_summary
from constructor_stores import parse_listing


class FixtureImage:
    sections = [dict(flags=2, address=0x1000, size=64)]

    def __init__(self, bodies):
        self.bodies = bodies

    def name(self, address, mangled=False):
        return "fixture@%x" % address

    def constant(self, address, width):
        return None

    def instructions(self, address):
        if address not in self.bodies:
            raise ValueError("unanalysed function")
        return parse_listing(self.bodies[address])


class LifecycleTest(unittest.TestCase):
    def analyze(self, body, children=None, stop=None):
        image = FixtureImage({0x100: body})
        image.bodies.update(children or {})
        exact = Analyzer(image, refuse_early=False).effect(0x100, 0x20, 4, stop=stop)
        fast = Analyzer(image).effect(0x100, 0x20, 4, stop=stop)
        # Early refusal may forget later writes but must never turn an unsafe
        # exact result into a proof, including the four negative controls.
        if exact.needs:
            self.assertNotEqual(fast.needs, 0)
        else:
            self.assertEqual(fast, exact)
        return exact

    def test_both_branches_must_write_every_byte(self):
        prefix = "100: movl 4(%esp), %ebx\n104: testl %eax, %eax\n108: je 0x114\n"
        for alternative, expected in (("movl $2, 0x20(%ebx)", 0),
                                      ("nop", 15), ("movb $2, 0x20(%ebx)", 14)):
            result = self.analyze(prefix + "10c: movl $1, 0x20(%ebx)\n110: jmp 0x118\n114: " +
                                  alternative + "\n118: movl 0x20(%ebx), %eax\n11c: retl")
            self.assertEqual(result.needs, expected)

    def test_callee_reads_before_the_later_store(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: movl %ebx, (%esp)
108: calll 0x200
10c: movl $0, 0x20(%ebx)
110: movl 0x20(%ebx), %eax
114: retl""", {0x200: "200: movl 4(%esp), %eax\n204: movl 0x20(%eax), %ecx\n208: retl"})
        self.assertEqual(result, Effect(15, 15))

    def test_unanalysed_call_may_read_even_without_tracked_receiver(self):
        for call in ("calll 0x300", "calll *%edx"):
            result = self.analyze("100: movl 4(%esp), %ebx\n104: " + call +
                                  "\n108: movl $0, 0x20(%ebx)\n10c: retl")
            self.assertEqual(result.needs, 15)

    def test_unknown_call_after_store_is_safe_for_that_member(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl $0, 0x20(%ebx)\n108: calll *%edx\n10c: retl")
        self.assertEqual(result, Effect(0, 15))

    def test_write_through_different_unknown_base_is_not_credited(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl $0, 0x20(%edi)\n108: movl 0x20(%ebx), %eax\n10c: retl")
        self.assertEqual(result, Effect(15, 0))

    def test_proven_register_alias_is_credited(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl %ebx, %edi\n108: movl $0, 0x20(%edi)\n10c: movl 0x20(%ebx), %eax\n110: retl")
        self.assertEqual(result, Effect(0, 15))

    def test_loop_first_iteration_reads_before_store(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl 0x20(%ebx), %eax\n108: movl $0, 0x20(%ebx)\n10c: jne 0x104\n110: retl")
        self.assertEqual(result, Effect(15, 15))

    def test_callee_store_before_read_and_adjusted_receiver(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: leal 0x10(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x200
110: movl 0x20(%ebx), %eax
114: retl""", {0x200: "200: movl 4(%esp), %eax\n204: movl $0, 0x10(%eax)\n208: retl"})
        self.assertEqual(result, Effect(0, 15))

    def test_conditional_callee_store_does_not_dominate(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl %ebx, (%esp)\n108: calll 0x200\n10c: movl 0x20(%ebx), %eax\n110: retl",
                              {0x200: "200: movl 4(%esp), %eax\n204: testl %ecx, %ecx\n208: je 0x210\n20c: movl $0, 0x20(%eax)\n210: retl"})
        self.assertEqual(result, Effect(15, 0))

    def test_unknown_read_alias_before_store_refuses_proof(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl 0x20(%edi), %eax\n108: movl $0, 0x20(%ebx)\n10c: retl")
        self.assertEqual(result.needs, 15)

    def test_read_modify_write_does_not_initialize_its_read(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: addl $1, 0x20(%ebx)\n108: retl", stop=0x104)
        self.assertEqual(result, Effect(15, 0))

    def test_unresolved_dispatch_refuses_proof(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: jmpl *%eax\n108: movl $0, 0x20(%ebx)\n10c: retl")
        self.assertEqual(result, Effect(15, 0, False))

    def test_recursion_is_a_boundary_not_an_empty_body(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl %ebx, (%esp)\n108: calll 0x100\n10c: movl $0, 0x20(%ebx)\n110: retl")
        self.assertEqual(result.needs, 15)

    def test_missing_target_never_proves_a_read(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl $0, 0x20(%ebx)\n108: retl", stop=0x200)
        self.assertFalse(result.reached)

    def test_static_leaf_return_does_not_alias_allocated_receiver(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: calll 0x200
108: movl 4(%eax), %ecx
10c: movl $0, 0x20(%ebx)
110: retl""", {0x200: "200: movl $0x1000, %eax\n204: retl"})
        self.assertEqual(result, Effect(0, 15))

    def test_global_pointer_load_is_not_a_static_return_proof(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: calll 0x200
108: movl 4(%eax), %ecx
10c: movl $0, 0x20(%ebx)
110: retl""", {0x200: "200: movl 0x1000, %eax\n204: retl"})
        self.assertNotEqual(result.needs, 0)

    def test_leaf_output_pointer_may_overwrite_a_saved_receiver(self):
        result = self.analyze("""100: pushl %ebp
104: movl %esp, %ebp
108: subl $0x20, %esp
10c: movl 8(%ebp), %ebx
110: leal -8(%ebp), %eax
114: movl %eax, (%esp)
118: calll 0x200
11c: movl $0, 0x20(%ebx)
120: leave
124: retl""", {0x200: "200: movl 4(%esp), %eax\n204: movl $0, (%eax)\n208: retl"})
        self.assertNotEqual(result.needs, 0)

    def test_leaf_read_through_global_pointer_is_not_independent(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: calll 0x200
108: movl $0, 0x20(%ebx)
10c: retl""", {0x200: "200: movl 0x1000, %eax\n204: movl 4(%eax), %ecx\n208: retl"})
        self.assertNotEqual(result.needs, 0)

    def test_scalar_simd_destination_is_a_store_not_an_unknown_read(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movss %xmm0, 0x20(%ebx)\n108: movl 0x20(%ebx), %eax\n10c: retl")
        self.assertEqual(result, Effect(0, 15))

    def test_block_copy_first_lane_does_not_bound_the_rest_of_the_read(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: movl %ebx, %esi
108: rep movsl %ds:(%esi), %es:(%edi)
10c: movl $0, 0x20(%ebx)
110: retl""")
        self.assertNotEqual(result.needs, 0)

    def test_implicit_register_clobbers_cannot_leave_a_stale_receiver(self):
        for operation in ("cpuid", "cltd", "divl %ecx", "imull %ecx", "popl %esp", "lodsl"):
            result = self.analyze("100: movl 4(%esp), %ebx\n104: " + operation +
                                  "\n108: movl $0, 0x20(%ebx)\n10c: retl")
            self.assertNotEqual(result.needs, 0, operation)

    def test_unmodelled_memory_widths_cannot_hide_a_later_lane(self):
        for operation in ("addps 0x1c(%ebx), %xmm0", "addsd 0x1c(%ebx), %xmm0",
                          "faddl 0x1c(%ebx)", "movlps 0x1c(%ebx), %xmm0", "fxrstor (%ebx)"):
            result = self.analyze("100: movl 4(%esp), %ebx\n104: " + operation +
                                  "\n108: movl $0, 0x20(%ebx)\n10c: retl")
            self.assertNotEqual(result.needs, 0, operation)

    def test_every_constructor_variant_must_supply_the_member(self):
        cls = "dice::hfe::world::X"
        image = FixtureImage({
            0x100: "100: movl 4(%esp), %eax\n104: movl $0, 0x20(%eax)\n108: retl",
            0x200: "200: retl",
            0x300: "300: movl 4(%esp), %eax\n304: movl 0x20(%eax), %ecx\n308: retl",
        })
        image.data = b"fixture"
        first = dict(address=0x100, function=True, name="_ZN1XC1Ev", demangled=cls + "::X()")
        second = dict(first, address=0x200, name="_ZN1XC2Ev")
        method = dict(address=0x300, function=True, name="_ZN1X4tickEv", demangled=cls + "::tick()")
        row = dict(read="0x304", offset="0x20", width="4", local_dominating_write="false",
                   reader=method["demangled"], member="m_value", **{"class": cls})
        with patch("constructor_lifecycle.ELF_SHA256", hashlib.sha256(image.data).hexdigest()), \
                patch("constructor_lifecycle.load_listing"), \
                patch("constructor_lifecycle.template_receivers", return_value=({}, {})):
            image.symbols = [first, method]
            remaining, proofs, _ = assess(image, [row])
            self.assertEqual(remaining, [])
            self.assertEqual(len(proofs), 1)
            image.symbols = [first, second, method]
            remaining, proofs, _ = assess(image, [row])
            self.assertEqual(remaining, [row])
            self.assertEqual(proofs, [])
            # A consuming instance constructor cannot initialize its template.
            image.symbols = [first, method]
            foreign = dict(row, **{"class": cls + "Template"})
            remaining, proofs, _ = assess(image, [foreign])
            self.assertEqual(remaining, [foreign])
            self.assertEqual(proofs, [])

    def test_lifecycle_data_keeps_calls_through_component_pointers(self):
        image = FixtureImage({0x100: """100: movl 4(%esp), %ebx
104: movl 0xc(%ebx), %eax
108: movl %eax, (%esp)
10c: calll *0x10(%edx)
110: retl"""})
        cls = "dice::hfe::world::X"
        image.symbols = [dict(address=0x100, function=True, name="_ZN1X4initEv", demangled=cls + "::init()")]
        rows = entrypoints(image, [{"class": cls}], Analyzer(image))
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows[1]["call"], "0x0000010c")
        self.assertEqual(rows[1]["target"], "")
        self.assertEqual(rows[1]["receiver_offset"], "")
        self.assertIn("unknown receiver", rows[1]["ordering"])

    def test_entrypoint_metadata_is_independent_of_proof_cache_and_alignment(self):
        image = FixtureImage({0x100: """100: movl 4(%esp), %ebx
104: leal 0x10(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x300
110: retl
200: calll 0x400"""})
        cls = "dice::hfe::world::X"
        image.symbols = [dict(address=0x100, size=0x14, function=True,
                              name="_ZN1X4initEv", demangled=cls + "::init()")]
        cold = entrypoints(image, [{"class": cls}], Analyzer(image))
        analyzer = Analyzer(image)
        analyzer.bodies[0x100] = (image.instructions(0x100), [])
        warm = entrypoints(image, [{"class": cls}], analyzer)
        self.assertEqual(cold, warm)
        self.assertEqual(len(cold), 2)
        self.assertEqual(cold[1]["receiver_offset"], "0x10")
        self.assertNotIn("0x00000400", [r["target"] for r in cold])

    def test_summary_conserves_candidates_and_separates_missing_offsets(self):
        before = [{"class": "X", "read": "0x100", "offset": "0x20"},
                  {"class": "X", "read": "", "offset": ""},
                  {"class": "Y", "read": "0x200", "offset": "0x10"}]
        rows = family_summary(before, before[1:], before[:1])
        x = next(row for row in rows if row["class_name"] == "X")
        self.assertEqual((x["candidates"], x["dominated_by_tool"], x["remaining"], x["missing_offsets"]), (2, 1, 1, 1))


if __name__ == "__main__":
    unittest.main()
