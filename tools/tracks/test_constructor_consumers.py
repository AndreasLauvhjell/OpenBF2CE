"""Synthetic refusal controls for range readers, escaping pointers and copies."""

import unittest
import hashlib
from pathlib import Path
import struct
import tempfile
from unittest.mock import patch

from constructor_consumers import ConsumerAnalyzer, Region, Result, generate, shared_evidence, typed_arguments, windows_coverage
from constructor_stores import Value, extract, parse_listing


class FixtureImage:
    def __init__(self, bodies=None, names=None):
        self.bodies, self.names = bodies or {}, names or {}

    def name(self, address):
        return self.names.get(address, "fixture@%x" % address)

    def instructions(self, address):
        if address not in self.bodies:
            raise ValueError("missing body")
        return parse_listing(self.bodies[address])


class ConsumersTest(unittest.TestCase):
    region = Region("C", 0x20, 4)

    def analyze(self, text, image=None, **kwargs):
        return ConsumerAnalyzer(image).function(parse_listing(text), self.region, **kwargs)

    def kinds(self, result, kind):
        return [f for f in result.findings if f.kind == kind]

    def test_direct_read_control(self):
        result = self.analyze("100: movl 4(%esp), %eax\n104: movl 0x20(%eax), %eax\n108: retl")
        self.assertEqual(result.verdict(), "reader before any write")
        self.assertEqual([f.site for f in self.kinds(result, "reader before write")], [0x104])

    def test_read_through_taken_address_control(self):
        image = FixtureImage({0x200: "200: movl 4(%esp), %eax\n204: movl (%eax), %ecx\n208: retl"})
        result = self.analyze("""100: movl 4(%esp), %ebx
104: leal 0x20(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x200
110: retl""", image)
        self.assertTrue(self.kinds(result, "address"))
        self.assertEqual([f.site for f in self.kinds(result, "reader before write")], [0x204])

    def test_missing_pointer_callee_refuses(self):
        result = self.analyze("100: movl 4(%esp), %eax\n104: leal 0x20(%eax), %eax\n108: movl %eax, (%esp)\n10c: calll 0x200\n110: retl")
        self.assertEqual(result.verdict(), "obligation")
        self.assertTrue(self.kinds(result, "address argument"))

    def test_unnamed_callee_retains_target_operand(self):
        image = FixtureImage()
        image.name = lambda address: ""
        result = self.analyze("100: calll 0x300\n104: retl", image)
        self.assertTrue(any("0x300" in f.detail for f in self.kinds(result, "obligation")))
        self.assertTrue(all(f.detail == f.detail.rstrip() for f in result.findings))

    def test_memcpy_covering_range_control(self):
        image = FixtureImage(names={0x300: "memcpy@plt"})
        result = self.analyze("""100: movl 4(%esp), %eax
104: subl $0x40, %esp
108: movl %eax, 4(%esp)
10c: leal 0x10(%esp), %edx
110: movl %edx, (%esp)
114: movl $0x24, 8(%esp)
118: calll 0x300
11c: movl 0x30(%esp), %eax
120: addl $0x40, %esp
124: retl""", image)
        self.assertEqual(result.verdict(), "obligation")
        self.assertEqual([f.site for f in self.kinds(result, "copy")], [0x118])
        self.assertTrue(any("destination of copy" in f.detail for f in result.findings))

    def test_memcpy_unbounded_size_control(self):
        image = FixtureImage(names={0x300: "memmove"})
        result = self.analyze("""100: movl 4(%esp), %eax
104: subl $0x40, %esp
108: movl %eax, 4(%esp)
10c: leal 0x10(%esp), %edx
110: movl %edx, (%esp)
114: movl %ecx, 8(%esp)
118: calll 0x300
11c: addl $0x40, %esp
120: retl""", image)
        self.assertEqual(result.verdict(), "obligation")
        self.assertTrue(any("size is unbounded" in f.detail for f in result.findings))

    def test_memberwise_copy_lane_and_destination_are_reported(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: subl $0x10, %esp
108: movl 0x20(%ebx), %eax
10c: movl %eax, (%esp)
110: movl (%esp), %eax
114: addl $0x10, %esp
118: retl""")
        self.assertTrue(any(f.kind == "copy" and "memberwise" in f.detail for f in result.findings))
        self.assertEqual(result.verdict(), "obligation")

    def test_copy_destination_pointer_escape_refuses(self):
        image = FixtureImage(names={0x300: "memcpy"})
        result = self.analyze("""100: movl 4(%esp), %eax
104: subl $0x40, %esp
108: movl %eax, 4(%esp)
10c: leal 0x10(%esp), %ebx
110: movl %ebx, (%esp)
114: movl $0x24, 8(%esp)
118: calll 0x300
11c: leal 0x20(%ebx), %edx
120: movl %edx, 0x1000
124: xorl %eax, %eax
128: addl $0x40, %esp
12c: retl""", image)
        self.assertEqual(result.verdict(), "obligation")
        self.assertTrue(any("copied destination escapes" in f.detail for f in result.findings))

    def test_plt_label_and_nonoverlapping_copy(self):
        for size, copies in ((0x20, 0), (0x24, 1)):
            result = self.analyze("""100: movl 4(%esp), %eax
104: subl $0x40, %esp
108: movl %eax, 4(%esp)
10c: leal 0x10(%esp), %ebx
110: movl %ebx, (%esp)
114: movl $0x%x, 8(%%esp)
118: calll 0x300 <memcpy@plt>
11c: addl $0x40, %esp
120: retl""".replace("$0x%x", "$0x" + format(size, "x")).replace("%%esp", "%esp"))
            self.assertEqual(len(self.kinds(result, "copy")), copies)
            self.assertEqual(result.verdict(), "no reader")

    def test_derived_class_control(self):
        # The caller supplies its proven primary base adjustment. The read
        # follows a register alias and an interior pointer of the derived object.
        result = self.analyze("100: movl 4(%esp), %eax\n104: leal 0x10(%eax), %edx\n108: movl 0x10(%edx), %ecx\n10c: retl")
        self.assertEqual([f.site for f in self.kinds(result, "reader before write")], [0x108])

    def test_class_inventory_includes_derived_but_excludes_other_class(self):
        image = FixtureImage({
            0x100: "100: retl",
            0x200: "200: movl 4(%esp), %eax\n204: movl 0x20(%eax), %eax\n208: retl",
            0x300: "300: movl 4(%esp), %eax\n304: movl 0x20(%eax), %eax\n308: retl",
            0x400: "400: movl 4(%esp), %eax\n404: movl 0x20(%eax), %eax\n408: retl"})
        image.data = b"fixture"
        image.symbols = [dict(address=a, function=True, demangled=cls + "::f()")
                         for a, cls in ((0x100, "C"), (0x200, "Derived"), (0x300, "Other"), (0x400, "Base"))]
        query = dict(zip(("class", "constructor", "member", "offset", "width", "reader", "read"),
                         ("C", "0x10", "field", "0x20", "4", "", "")))
        with patch("constructor_consumers.ELF_SHA256", hashlib.sha256(image.data).hexdigest()), \
             patch("constructor_consumers.template_receivers", return_value=({}, {"Derived": "C", "C": "Base"})), \
             patch("constructor_consumers.load_listing"), patch("builtins.print"):
            summaries, findings = generate(image, [query])
        reads = [r for r in findings if r["kind"] == "reader before write"]
        self.assertEqual([r["site"] for r in reads], ["0x00000204", "0x00000404"])
        self.assertEqual(summaries[0]["verdict"], "obligation")

    def test_same_displacement_different_class_control(self):
        result = self.analyze("100: movl 8(%esp), %eax\n104: movl 0x20(%eax), %ecx\n108: retl",
                              receiver_arguments={8: "Other"})
        self.assertFalse(self.kinds(result, "reader before write"))
        self.assertFalse(self.kinds(result, "reader after write"))
        self.assertEqual(result.verdict(), "no reader")

    def test_folded_address_keeps_each_attributed_class_context(self):
        image = FixtureImage({0x100: "100: movl 4(%esp), %eax\n104: movl 0x20(%eax), %eax\n108: retl"})
        image.data = b"fixture"
        image.symbols = [dict(address=0x100, function=True, demangled=cls + "::f()") for cls in ("C", "Other")]
        queries = [dict(zip(("class", "constructor", "member", "offset", "width", "reader", "read"),
                            (cls, "0x10", "field", "0x20", "4", "", ""))) for cls in ("C", "Other")]
        with patch("constructor_consumers.ELF_SHA256", hashlib.sha256(image.data).hexdigest()), \
             patch("constructor_consumers.template_receivers", return_value=({}, {})), \
             patch("constructor_consumers.load_listing"), patch("builtins.print"):
            summaries, _ = generate(image, queries)
        self.assertEqual([r["readers_before_write"] for r in summaries], [1, 1])

    def test_string_copy_bound_and_destination_control(self):
        result = self.analyze("""100: movl 4(%esp), %esi
104: subl $0x40, %esp
108: leal 0x10(%esp), %edi
10c: movl $0x9, %ecx
110: rep movsl (%esi), %es:(%edi)
114: movl 0x30(%esp), %eax
118: addl $0x40, %esp
11c: retl""")
        self.assertEqual(len(self.kinds(result, "copy")), 1)
        self.assertEqual(result.verdict(), "obligation")

    def test_unbounded_string_copy_control(self):
        result = self.analyze("100: movl 4(%esp), %esi\n104: rep movsl (%esi), %es:(%edi)\n108: retl")
        self.assertEqual(result.verdict(), "obligation")

    def test_implicit_accesses_and_bit_string_indices_refuse(self):
        for instruction in ("btl %ecx, (%eax)", "cmpxchg8b (%eax)", "repz cmpsb"):
            result = self.analyze("100: movl 4(%esp), %eax\n104: " + instruction + "\n108: xorl %eax, %eax\n10c: retl")
            self.assertEqual(result.verdict(), "obligation")

    def test_single_string_copy_cursor_is_not_reused_as_a_proof(self):
        result = self.analyze("100: movl 4(%esp), %esi\n104: movsl (%esi), %es:(%edi)\n108: movl 0x1c(%esi), %eax\n10c: retl")
        self.assertEqual(result.verdict(), "obligation")

    def test_lea_followed_by_local_read(self):
        result = self.analyze("100: movl 4(%esp), %eax\n104: leal 0x20(%eax), %edx\n108: movl (%edx), %eax\n10c: retl")
        self.assertEqual(result.verdict(), "reader before any write")
        self.assertEqual(len(self.kinds(result, "address")), 1)

    def test_store_dominates_only_if_every_branch_writes(self):
        for other, expected in (("movl $0, 0x20(%eax)", "readers only after a write"),
                                ("nop", "reader before any write")):
            result = self.analyze("100: movl 4(%esp), %eax\n104: testl %ecx, %ecx\n108: je 0x114\n10c: movl $0, 0x20(%eax)\n110: jmp 0x118\n114: " + other + "\n118: movl 0x20(%eax), %eax\n11c: retl")
            self.assertEqual(result.verdict(), expected)

    def test_loop_first_iteration_is_not_written(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl 0x20(%ebx), %eax\n108: movl $0, 0x20(%ebx)\n10c: jne 0x104\n110: retl")
        self.assertEqual(result.verdict(), "reader before any write")

    def test_unknown_alias_unsupported_instruction_and_tail_refuse(self):
        for op in ("movl 0x20(%edx), %eax", "mull %eax", "jmp *%edx"):
            result = self.analyze("100: movl 4(%esp), %ebx\n104: " + op + "\n108: retl")
            self.assertEqual(result.verdict(), "obligation")

    def test_truncated_extent_refuses(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl $0, %eax")
        self.assertEqual(result.verdict(), "obligation")

    def test_write_after_unknown_call_cannot_close_whole_entry(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: calll *%edx\n108: movl $0, 0x20(%ebx)\n10c: movl 0x20(%ebx), %eax\n110: retl")
        self.assertEqual(result.verdict(), "obligation")

    def test_pointer_escape_to_memory_and_return_refuse(self):
        for end in ("108: movl %eax, 0x1000\n10c: xorl %eax, %eax\n110: retl", "108: retl"):
            result = self.analyze("100: movl 4(%esp), %eax\n104: leal 0x20(%eax), %eax\n" + end)
            self.assertEqual(result.verdict(), "obligation")

    def test_unbounded_indexed_address_refuses(self):
        result = self.analyze("100: movl 4(%esp), %ebx\n104: leal 0x10(%ebx,%ecx,4), %eax\n108: xorl %eax, %eax\n10c: retl")
        self.assertEqual(result.verdict(), "obligation")

    def test_unbounded_pointer_arithmetic_refuses(self):
        result = self.analyze("100: movl 4(%esp), %eax\n104: addl %ecx, %eax\n108: movl %eax, 0x1000\n10c: xorl %eax, %eax\n110: retl")
        self.assertEqual(result.verdict(), "obligation")

    def test_distinct_template_roots_do_not_share_writes(self):
        result = self.analyze("""100: movl 4(%esp), %ebx
104: movl 0x10(%ebx), %eax
108: movl $0, 0x20(%eax)
10c: movl 0x14(%ebx), %eax
110: movl 0x20(%eax), %eax
114: retl""", own=False, receiver_members={0x10: "C", 0x14: "C"})
        self.assertTrue(self.kinds(result, "reader before write"))
        self.assertFalse(self.kinds(result, "reader after write"))

    def test_distinct_template_roots_passed_to_callee_do_not_share_writes(self):
        image = FixtureImage({0x200: """200: movl 4(%esp), %eax
204: movl 8(%esp), %edx
208: movl $0, 0x20(%eax)
20c: movl 0x20(%edx), %eax
210: retl"""})
        result = self.analyze("""100: movl 4(%esp), %ebx
104: subl $8, %esp
108: movl 0x10(%ebx), %eax
10c: movl 0x14(%ebx), %edx
110: movl %eax, (%esp)
114: movl %edx, 4(%esp)
118: calll 0x200
11c: addl $8, %esp
120: retl""", image, own=False, receiver_members={0x10: "C", 0x14: "C"})
        self.assertEqual(result.verdict(), "reader before any write")
        self.assertEqual([f.site for f in self.kinds(result, "reader before write")], [0x20c])
        self.assertFalse(self.kinds(result, "reader after write"))
        self.assertIn("covering-write candidates none", self.kinds(result, "reader before write")[0].detail)

    def test_same_template_root_passed_twice_to_callee_shares_write(self):
        image = FixtureImage({0x200: """200: movl 4(%esp), %eax
204: movl 8(%esp), %edx
208: movl $0, 0x20(%eax)
20c: movl 0x20(%edx), %eax
210: retl"""})
        result = self.analyze("""100: movl 4(%esp), %ebx
104: subl $8, %esp
108: movl 0x10(%ebx), %eax
10c: movl %eax, (%esp)
110: movl %eax, 4(%esp)
114: calll 0x200
118: addl $8, %esp
11c: retl""", image, own=False, receiver_members={0x10: "C"})
        self.assertEqual(result.verdict(), "readers only after a write")
        self.assertEqual([f.site for f in self.kinds(result, "reader after write")], [0x20c])
        self.assertFalse(self.kinds(result, "reader before write"))
        self.assertIn("covering-write candidates 0x208", self.kinds(result, "reader after write")[0].detail)

    def test_second_callee_level_refuses(self):
        image = FixtureImage({0x200: "200: movl 4(%esp), %eax\n204: movl %eax, (%esp)\n208: calll 0x300\n20c: retl"})
        result = self.analyze("100: movl 4(%esp), %ebx\n104: movl %ebx, (%esp)\n108: calll 0x200\n10c: retl", image)
        self.assertEqual(result.verdict(), "obligation")
        self.assertTrue(any("depth exhausted" in f.detail for f in result.findings))

    def test_observer_cannot_modify_extraction_and_runs_after_join(self):
        body = parse_listing("100: movl 4(%esp), %eax\n104: movl $0, 0x20(%eax)\n108: retl")
        expected = extract(body, include_reads=True)
        observed = []
        def observer(instruction, state):
            observed.append(instruction.address)
            state.clear()
        self.assertEqual(extract(body, include_reads=True, state_observer=observer), expected)
        self.assertEqual(observed, [i.address for i in body])

    def test_missing_whole_image_closure_never_clears(self):
        result = Result()
        result.add("obligation", 0, 0, "unattributed incoming receivers")
        self.assertEqual(result.verdict(), "obligation")

    def test_argument_discovery_stops_at_unknown_aggregate(self):
        def args(text):
            return typed_arguments(dict(demangled=text), {"C"}, {"Derived": "C"})
        self.assertEqual(args("D::f(int, C const*, Derived&)"), {12: "C", 16: "Derived"})
        self.assertEqual(args("D::f(Unknown, C*)"), {})

    def test_shared_evidence_retains_every_query(self):
        fact = dict(image="bf2", kind="obligation", function="0x100", site="0x104", detail="alias")
        rows = shared_evidence([dict(fact, query="a"), dict(fact, query="b"), dict(fact, query="a")])
        self.assertEqual(rows, [dict(fact, queries="a;b")])

    def test_windows_names_never_supply_linux_layout_or_dedicated_identity(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            tables = root / "docs/tracks/client"
            tables.mkdir(parents=True)
            (tables / "names.csv").write_text("image,address,symbol,elf_address,evidence,via\nBF2.exe,0x100,C::f(),0x200,vtable,fixture\n")
            (tables / "ledger.csv").write_text("address,server\n0x100,0x300\n")
            data = bytearray(128)
            data[:2] = b"MZ"
            struct.pack_into("<I", data, 0x3c, 64)
            data[64:68] = b"PE\0\0"
            struct.pack_into("<H", data, 68, 0x14c)
            struct.pack_into("<H", data, 88, 0x10b)
            image = root / "fixture.exe"
            image.write_bytes(data)
            query = dict(zip(("class", "constructor", "member", "offset", "width", "reader", "read"),
                             ("C", "0x10", "field", "0x20", "4", "C::f()", "0x204")))
            summaries, evidence, coverage = windows_coverage([query], image, image, root)
            self.assertEqual([r["verdict"] for r in summaries], ["obligation", "obligation"])
            self.assertEqual([r["offset"] for r in summaries], ["", ""])
            self.assertEqual(coverage[0]["mapped_entries"], "0x00000100")
            self.assertEqual(coverage[1]["mapped_entries"], "0x00000300")
            self.assertIn("unverified", coverage[1]["identity"])
            self.assertTrue(all("range is not established" in r["detail"] for r in evidence))


if __name__ == "__main__":
    unittest.main()
