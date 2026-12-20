"""Hand-read x86 fixtures; no game image is executed or required."""

import unittest
import random
from types import SimpleNamespace
from unittest.mock import patch

from constructor_stores import (Image, extract, parse_listing, constructor, graph,
                                normalize_demangled, inert_instruction)


class ReceiverReadsTest(unittest.TestCase):
    def test_candidate_receiver_reload_preserves_formal_and_saved_this_slots(self):
        body = parse_listing("""
100: pushl %ebp
104: movl %esp, %ebp
108: subl $0x20, %esp
10c: leal -0x10(%ebp), %eax
110: movl %eax, (%esp)
114: calll 0x300
118: movl 0x8(%ebp), %eax
11c: movl 0x144(%eax), %edx
120: flds 0x1d0(%edx)
124: leave
128: retl
""")
        for saved in (False, True):
            listing = body
            if saved:
                listing = parse_listing("""
100: pushl %ebp
104: movl %esp, %ebp
108: subl $0x20, %esp
109: movl 0x8(%ebp), %eax
10a: movl %eax, -0x18(%ebp)
10c: leal -0x10(%ebp), %eax
110: movl %eax, (%esp)
114: calll 0x300
118: movl -0x18(%ebp), %eax
11c: movl 0x144(%eax), %edx
120: flds 0x1d0(%edx)
124: leave
128: retl
""")
            strict = extract(listing, include_reads=True, receiver_members={0x144: "RopeTemplate"})
            candidates = extract(listing, include_reads=True, receiver_members={0x144: "RopeTemplate"}, immutable_receiver=True)
            self.assertFalse(any("receiver_class" in e for e in strict))
            self.assertTrue(any(e.get("receiver_class") == "RopeTemplate" and e["offset"] == 0x1d0 for e in candidates))

    def test_template_pointer_reads_are_distinct_from_instance_storage(self):
        body = parse_listing("""
100: movl 0x4(%esp), %ebx
104: movl 0x144(%ebx), %esi
108: flds 0x1d0(%esi)
10c: cmpl $0, 0x1d4(%esi)
110: movl $1, 0x1d4(%esi)
114: movl 0x148(%ebx), %edi
118: cmpl $0, 0x1d4(%edi)
11c: addl $0x100, %esi
120: flds 0xd0(%esi)
124: movl 0xe0(%esi,%eax,4), %eax
128: retl
""")
        events = extract(body, include_reads=True,
                         receiver_members={0x144: "RopeTemplate", 0x148: "RopeTemplate"})
        roots = [(e["kind"], e["offset"], e.get("receiver_class"), e.get("receiver_root"))
                 for e in events if "receiver_class" in e]
        self.assertEqual(roots, [("load", 0x1d0, "RopeTemplate", "144"),
                                 ("load", 0x1d4, "RopeTemplate", "144"),
                                 ("receiver store", 0x1d4, "RopeTemplate", "144"),
                                 ("load", 0x1d4, "RopeTemplate", "148"),
                                 ("load", 0x1d0, "RopeTemplate", "144"),
                                 ("load", 0x1e0, "RopeTemplate", "144")])
        self.assertFalse(any(e["kind"] == "store" for e in events))


class GraphTest(unittest.TestCase):
    def test_bitset_dominators_and_components_match_explicit_path_sets(self):
        rng = random.Random(713)
        for _ in range(200):
            count = rng.randrange(1, 26)
            listing = []
            for n in range(count):
                mnemonic = rng.choice(("nop", "nop", "je", "jmp", "retl"))
                operand = "0x%x" % (0x100 + 4*rng.randrange(count)) if mnemonic in ("je", "jmp") else ""
                listing.append("%x: %s %s" % (0x100 + 4*n, mnemonic, operand))
            body = parse_listing("\n".join(listing))
            entry = rng.randrange(count)
            edges, always, cyclic = graph(body, entry)
            reachable, todo = set(), [entry]
            while todo:
                node = todo.pop()
                if node not in reachable:
                    reachable.add(node)
                    todo.extend(edges[node])
            dom = {n: ({entry} if n == entry else set(reachable)) for n in reachable}
            changed = True
            while changed:
                changed = False
                for n in sorted(reachable - {entry}):
                    parents = [p for p in reachable if n in edges[p]]
                    value = {n} | set.intersection(*(dom[p] for p in parents))
                    if value != dom[n]:
                        dom[n], changed = value, True
            exits = [n for n in reachable if not edges[n]]
            expected = set.intersection(*(dom[n] for n in exits)) if exits else set()
            self.assertEqual(always, expected)
            expected_cycles = set()
            for n in reachable:
                seen, todo = set(), list(edges[n])
                while todo:
                    child = todo.pop()
                    if child == n:
                        expected_cycles.add(n)
                        break
                    if child not in seen:
                        seen.add(child)
                        todo.extend(edges[child])
            self.assertEqual(cyclic, expected_cycles)


class FixtureImage:
    by_address = {0x200: [{"name": "_ZN4LeafC1Ev"}]}

    def constant(self, address, width):
        return {(0x88844b8, 4): 0x42c80000, (0x900, 16): 0x123456789abcdef,
                (0x910, 8): 0x3ff0000000000000}.get((address, width))

    def name(self, address, mangled=False):
        if mangled:
            return {0x200: "_ZN4LeafC1Ev"}.get(address, "")
        return {0x200: "Leaf::Leaf()"}.get(address, "")

    def instructions(self, address):
        return parse_listing({
            0x100: """
100: movl 0x4(%esp), %ebx
104: leal 0x20(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x200 <Leaf>
111: retl
""",
            0x200: """
200: movl 0x4(%esp), %eax
204: movl $0x3f800000, (%eax)
20a: movb $0x0, 0x4(%eax)
20e: retl
"""}[address])


class ConstructorStoresTest(unittest.TestCase):
    def test_hidden_return_buffer_is_not_the_member_receiver(self):
        body = parse_listing("""100: pushl %ebp
101: movl %esp, %ebp
103: movl 8(%ebp), %ecx
106: movl 0xc(%ebp), %edx
109: movl 0x14(%ecx), %eax
10c: movl 0x18(%edx), %eax
10f: movl $0, 0x20(%ecx)
112: movl $0, 0x24(%edx)
115: leave
116: retl $4""")
        events = extract(body, include_reads=True, this_word=8)
        self.assertEqual([(e['address'], e['offset']) for e in events if e['kind'] == 'load'], [(0x10c, 0x18)])
        self.assertEqual([(e['address'], e['offset']) for e in events if e['kind'] == 'store'], [(0x112, 0x24)])
        # An ordinary method keeps the first argument convention.
        events = extract(body, include_reads=True)
        self.assertEqual([(e['address'], e['offset']) for e in events if e['kind'] == 'load'], [(0x109, 0x14)])
        with self.assertRaises(ValueError):
            extract(body, this_word=12)
        with self.assertRaises(ValueError):
            extract(body, this_word=8, receiver_arguments={8: 'Other'})

    def test_inert_alignment_encodings_preserve_provenance(self):
        fixtures = [
            ("90", "nop", "xchg %eax,%eax"),
            ("66 90", "nop", "xchgw %ax,%ax"),
            ("0f 1f 00", "nopl (%eax)", "nopl (%eax)"),
            ("0f 1f 44 00 00", "nopl (%eax,%eax)", "nopl 0x0(%eax,%eax,1)"),
            ("66 0f 1f 84 00 00 00 00 00", "nopw (%eax,%eax)", "nopw 0x0(%eax,%eax,1)"),
            ("8d 36", "leal (%esi), %esi", "lea (%esi),%esi"),
            ("8d 76 00", "leal (%esi), %esi", "lea 0x0(%esi),%esi"),
            ("8d 74 26 00", "leal (%esi,%eiz), %esi", "lea 0x0(%esi,%eiz,1),%esi"),
            ("8d b6 00 00 00 00", "leal (%esi), %esi", "lea 0x0(%esi),%esi"),
            ("8d b4 26 00 00 00 00", "leal (%esi,%eiz), %esi", "lea 0x0(%esi,%eiz,1),%esi"),
            ("8d bc 27 00 00 00 00", "leal (%edi,%eiz), %edi", "lea 0x0(%edi,%eiz,1),%edi"),
            ("89 f6", "movl %esi, %esi", "mov %esi,%esi"),
            ("66 89 f6", "movw %si, %si", "mov %si,%si"),
            ("88 e4", "movb %ah, %ah", "mov %ah,%ah"),
            ("87 f6", "xchgl %esi, %esi", "xchg %esi,%esi"),
            ("66 87 f6", "xchgw %si, %si", "xchg %si,%si"),
            ("86 e4", "xchgb %ah, %ah", "xchg %ah,%ah"),
        ]
        # Exercise every ModRM self-register encoding in each integer width.
        for opcode, stem in ((0x86, "xchg"), (0x87, "xchg"), (0x88, "mov"),
                             (0x89, "mov"), (0x8a, "mov"), (0x8b, "mov")):
            for reg in range(8):
                for prefix in ("", "66 "):
                    raw = prefix + f"{opcode:02x} {0xc0 + reg * 9:02x}"
                    # Deliberately unfamiliar display text proves bytes decide.
                    fixtures.append((raw, "unknown %eax", "unknown %eax"))
        prologue = "100: movl 4(%esp), %esi\n104: movl %esi, %edi\n108: movl $7, %eax\n"
        stores = "120: movl %eax, 0x10(%esi)\n124: movl %eax, 0x14(%edi)\n128: retl"
        expected = extract(parse_listing(prologue + stores))
        for raw, llvm, gnu in fixtures:
            for spelling in (llvm, gnu):
                with self.subTest(raw=raw, spelling=spelling):
                    body = prologue + f"110:\t{raw}\t{spelling}\n" + stores
                    self.assertEqual(extract(parse_listing(body)), expected)
                    self.assertEqual(parse_listing(f"110: {raw} {spelling}")[0].mnemonic, "nopl")

    def test_inert_mnemonic_fallback_without_bytes(self):
        for spelling in ("nop", "nopw", "nopl 0x0(%eax,%eax,1)",
                         "xchg %ax,%ax", "xchgw %ax,%ax", "xchgb %ah,%ah",
                         "mov %ax,%ax", "movw %ax,%ax", "movb %ah,%ah",
                         "lea 0x0(%esi),%esi", "leal (%esi),%esi",
                         "lea 0x0(%esi,%eiz,1),%esi"):
            with self.subTest(spelling=spelling):
                self.assertEqual(parse_listing(f"100: {spelling}")[0].mnemonic, "nopl")
        for raw, prefix in (("66", "data16"), ("2e", "cs"), ("64", "fs")):
            for column in (raw + " ", ""):
                with self.subTest(prefix=prefix, column=column):
                    self.assertEqual(parse_listing(f"100: {column}{prefix}")[0].mnemonic, "nopl")
                    body = f"100: {column}{prefix}\n101: 90 nop"
                    self.assertEqual(parse_listing(body)[0].address, 0x100)
                    self.assertEqual(parse_listing(body)[0].mnemonic, "nopl")

    def test_nonidentity_encodings_are_not_inert(self):
        for raw in ("91", "87 c1", "89 fe", "86 c4", "87 00", "89 00",
                    "8d 76 01", "8d 74 06 00", "8d 35 00 00 00 00",
                    "8d 7e 00", "67 8d 36 00 00", "0f 1f 08", "8d 76",
                    "f0 87 f6"):
            with self.subTest(raw=raw):
                self.assertFalse(inert_instruction(bytes.fromhex(raw), "nop", ()))
        for spelling in ("lea (%esi,%eax),%esi", "lea 4(%esi),%esi",
                         "xchg %eax,%ebx", "mov %ax,%bx", "mov (%eax),(%eax)"):
            self.assertNotEqual(parse_listing(f"100: {spelling}")[0].mnemonic, "nopl")

    def test_alignment_before_fill_loop_keeps_receiver_and_value(self):
        expected = None
        for spelling in ("nop", "xchgw %ax,%ax", "xchg %ax,%ax"):
            body = """
826ee80: movl 4(%esp), %esi
826ee84: leal 0x140(%esi), %eax
826ee8a: movl $0, %edx
826ee8f: movl $8, %ecx
 826eee7: movb   $0x0,0x13d(%esi)
 826eeee: 66 90                 SPELLING
 826eef0: 89 10                 movl   %edx,(%eax)
 826eef2: 49                    decl   %ecx
 826eef3: 89 50 04              movl   %edx,0x4(%eax)
826eef6: addl $8, %eax
826eef9: jne 0x826eef0
826eefb: retl
""".replace("SPELLING", spelling)
            events = extract(parse_listing(body))
            if expected is None:
                expected = events
            self.assertEqual(events, expected)
            self.assertEqual([e["kind"] for e in events], ["store"] * 3)
            self.assertEqual([e["value"] for e in events], [0] * 3)
            self.assertEqual([e["loop"] for e in events], [False, True, True])

    def test_separate_prefix_uses_first_byte_address(self):
        llvm = """
81ee3a4: movl 4(%esp), %eax
81ee3a8: lock
81ee3a9: xaddl %edx, -0x4(%eax)
81ee3ad: retl
"""
        gnu = """
81ee3a4: mov 4(%esp),%eax
 81ee3a8:\tf0 0f c1 50 fc       \tlock xaddl %edx,-0x4(%eax)
81ee3ad: ret
"""
        self.assertEqual(parse_listing(llvm), parse_listing(gnu))
        events = self.assert_spellings_equal(llvm, gnu)
        self.assertEqual(events[0]["address"], 0x81ee3a8)
        self.assertEqual(events[0]["width"], 4)
        self.assertIsNone(events[0]["value"])

    def test_split_repeat_segment_and_size_prefixes(self):
        for prefix in ("rep", "repz", "repnz", "repe", "repne"):
            for extra in ("", "data16", "data32", "addr32", "cs", "ds", "es", "fs", "gs", "ss"):
                with self.subTest(prefix=prefix, extra=extra):
                    separate = f"108: {prefix}\n" + (f"109: {extra}\n" if extra else "")
                    combined = prefix + (" " + extra if extra else "")
                    reg, suffix = ("%ax", "w") if extra == "data16" else ("%eax", "l")
                    events = self.assert_spellings_equal(
                        "100: movl 4(%esp), %edi\n104: xorl %eax, %eax\n" +
                        separate + f"10a: stos{suffix} {reg}, %es:(%edi)\n110: retl",
                        "100: mov 4(%esp),%edi\n104: xor %eax,%eax\n" +
                        f"108: {combined} stos {reg},%es:(%edi)\n110: ret")
                    self.assertEqual(events[0]["address"], 0x108)
                    self.assertTrue(events[0]["loop"])
        self.assertEqual(parse_listing("108: addr16\n109: movl (%bx), %eax"),
                         parse_listing("108: addr16 movl (%bx),%eax"))
        # Branches target the prefix byte, so it must remain a CFG node.
        events = self.stores("100: movl 4(%esp), %eax\n104: jmp 0x108\n"
                             "108: lock\n109: xaddl %edx, (%eax)\n110: retl")
        self.assertEqual(events[0]["address"], 0x108)
        self.assertFalse(events[0]["conditional"])

    def test_demangled_display_is_independent_of_host(self):
        for char, alias in (("char", "string"), ("wchar_t", "wstring")):
            expanded = f"std::basic_string<{char}, std::char_traits<{char}>, std::allocator<{char}> >"
            for text in (expanded, expanded.replace("> >", ">>"), "std::" + alias):
                self.assertEqual(normalize_demangled(text), "std::" + alias)
        llvm = "std::vector<int, std::allocator<int>>::_M_insert_aux(int const&)"
        self.assertEqual(normalize_demangled(llvm.replace(">>", "> >")), llvm)
        nested = "std::vector<std::string, std::allocator<std::string>>"
        gnu = nested.replace("std::string", "std::basic_string<char, std::char_traits<char>, std::allocator<char> >").replace(">>", "> >")
        self.assertEqual(normalize_demangled(gnu), nested)
        custom = "std::basic_string<char, CustomTraits, CustomAllocator>"
        self.assertEqual(normalize_demangled(custom), custom)

    def test_mangled_symbol_identity_and_offsets_are_preserved(self):
        image = Image.__new__(Image)
        raw = "_ZNSs4_Rep20_S_empty_rep_storageE@@GLIBCPP_3.2"
        for display in ("std::string::_S_empty_rep_storage@@GLIBCPP_3.2",
                        "std::basic_string<char, std::char_traits<char>, std::allocator<char> >::_Rep::_S_empty_rep_storage@@GLIBCPP_3.2"):
            symbol = dict(name=raw, demangled=normalize_demangled(display), address=0x8990c40, size=16)
            image.by_address = {0x8990c40: [symbol]}
            image.objects, image.vtables = [symbol], []
            event = extract(parse_listing("100: movl 4(%esp), %eax\n104: movl $0x8990c4c, (%eax)\n110: retl"), image)[0]
            self.assertEqual(event["symbol_mangled"], raw + "+0xc")
            self.assertEqual(image.name(0x8990c40, mangled=True), raw)

    def assert_spellings_equal(self, llvm, gnu, **kwargs):
        left = extract(parse_listing(llvm), FixtureImage(), **kwargs)
        self.assertTrue(left, "fixture must exercise extraction")
        self.assertEqual(left, extract(parse_listing(gnu), FixtureImage(), **kwargs))
        return left

    def test_prologue_spellings_and_immediate_widths(self):
        events = self.assert_spellings_equal("""
100: pushl %ebp
101: movl %esp, %ebp
103: subl $16, %esp
106: pushl %ebx
107: movl 8(%ebp), %ebx
10a: xorl %eax, %eax
10c: movl %eax, 0x10(%ebx)
10f: movb $0xab, 0x14(%ebx)
113: movw $0xabcd, 0x16(%ebx)
119: movl $0x12345678, 0x18(%ebx)
120: popl %ebx
121: addl $16, %esp
124: popl %ebp
125: retl
""", """
 100:\t55                   \tpush %ebp
 101:\t89 e5                \tmov %esp,%ebp
 103:\t83 ec 10             \tsub $16,%esp
 106:\t53                   \tpush %ebx
 107:\t8b 5d 08             \tmov 8(%ebp),%ebx
 10a:\t31 c0                \txor %eax,%eax
 10c:\t89 43 10             \tmov %eax,0x10(%ebx)
 10f:\tc6 43 14 ab          \tmovb $ab,0x14(%ebx)
 113:\t66 c7 43 16 cd ab    \tmovw $abcd,0x16(%ebx)
 119:\tc7 43 18 78 56 34 12 \tmovl $0x12345678,0x18(%ebx)
 120:\t5b                   \tpop %ebx
 121:\t83 c4 10             \tadd $16,%esp
 124:\t5d                   \tpop %ebp
 125:\tc3                   \tret
""")
        self.assertEqual([(e["offset"], e["width"], e["value"]) for e in events],
                         [(16, 4, 0), (20, 1, 0xab), (22, 2, 0xabcd), (24, 4, 0x12345678)])

    def test_member_constructor_spellings(self):
        llvm = """
100: movl 4(%esp), %ebx
104: leal 0x20(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x200 <Leaf+0x0>
111: retl
"""
        gnu = """
100: mov 4(%esp),%ebx
104: lea 0x20(%ebx),%eax
108: mov %eax,(%esp)
10c: call 200 <Leaf+0x0>
111: ret
"""
        self.assert_spellings_equal(llvm, gnu)
        class ListingImage(FixtureImage):
            def instructions(self, address):
                return parse_listing(llvm if address == 0x100 else leaf)
        leaf = "200: movl 4(%esp), %eax\n204: movl $7, (%eax)\n208: retl"
        left = constructor(ListingImage(), 0x100)
        llvm = gnu
        leaf = "200: mov 4(%esp),%eax\n204: movl $7,(%eax)\n208: ret"
        self.assertEqual(left, constructor(ListingImage(), 0x100))
        self.assertEqual(left[1]["offset"], 0x20)
        self.assertEqual(left[1]["kind"], "member store")

    def test_x87_constant_spellings(self):
        events = self.assert_spellings_equal("""
100: movl 4(%esp), %ebx
104: flds 0x88844b8
108: fstps 0x10(%ebx)
10c: fldl 0x910
110: fstpl 0x18(%ebx)
114: fld1
118: fstps 0x20(%ebx)
11c: fldz
120: fstps 0x24(%ebx)
124: fld %st(1)
128: fstps 0x28(%ebx)
12c: retl
""", """
100: mov 4(%esp),%ebx
104: flds 0x88844b8 <constant+0x4>
108: fstps 0x10(%ebx)
10c: fldl 0x910 <double_constant>
110: fstpl 0x18(%ebx)
114: fld1
118: fstps 0x20(%ebx)
11c: fldz
120: fstps 0x24(%ebx)
124: fld %st(1)
128: fstps 0x28(%ebx)
12c: ret
""")
        self.assertEqual([e["value"] for e in events], [0x42c80000, 0x3ff0000000000000, 0x3f800000, 0, None])
        self.assertEqual(events[1]["width"], 8)

    def test_conditional_store_spellings(self):
        events = self.assert_spellings_equal("""
100: movl 4(%esp), %ebx
104: testl %eax, %eax
108: je 0x120 <Ctor+0x20>
10c: movl $7, 0x10(%ebx)
110: jmp 0x124 <Ctor+0x24>
120: movl $8, 0x14(%ebx)
124: retl
""", """
100: mov 4(%esp),%ebx
104: test %eax,%eax
108: je 120 <Ctor+0x20>
10c: movl $7,0x10(%ebx)
110: jmp 124 <Ctor+0x24>
120: movl $8,0x14(%ebx)
124: ret
""")
        self.assertTrue(all(e["conditional"] for e in events))

    def test_rep_stos_spellings(self):
        for suffix, reg, size in (("b", "%al", 1), ("w", "%ax", 2), ("l", "%eax", 4)):
            with self.subTest(suffix=suffix):
                events = self.assert_spellings_equal("""
100: movl 4(%esp), %edi
104: xorl %eax, %eax
108: movl $4, %ecx
10c: rep stosSUFFIX REG, %es:(%edi)
110: retl
""".replace("SUFFIX", suffix).replace("REG", reg), """
100: mov 4(%esp),%edi
104: xor %eax,%eax
108: mov $4,%ecx
10c: rep stos REG,%es:(%edi)
110: ret
""".replace("REG", reg))
                self.assertEqual(events[0]["width"], size)
                self.assertTrue(events[0]["indexed"])

    def test_exchange_and_arithmetic_spellings(self):
        for name in ("xchg", "xadd", "cmpxchg"):
            for prefix in ("", "lock "):
                with self.subTest(name=name, prefix=prefix):
                    self.assert_spellings_equal("""
100: movl 4(%esp), %eax
104: movl %eax, %ebx
108: OP %eax, %ebx
10c: movl $1, 8(%eax)
110: movl $2, 8(%ebx)
114: retl
""".replace("OP", prefix + name + "l"), """
100: mov 4(%esp),%eax
104: mov %eax,%ebx
108: OP %eax,%ebx
10c: movl $1,8(%eax)
110: movl $2,8(%ebx)
114: ret
""".replace("OP", prefix + name))
        for name in ("inc", "dec", "add", "sub", "and", "or", "cmp", "test"):
            args = "%eax" if name in ("inc", "dec") else "$1, %eax"
            self.assertEqual(parse_listing(f"100: {name}l {args}"),
                             parse_listing(f"100: {name} {args}"))

    def test_objdump_flavor_options(self):
        for version, options in (("GNU objdump (GNU Binutils) 2.42", ["-M", "suffix"]),
                                 ("Apple LLVM version 17.0.0", [])):
            with self.subTest(version=version), patch("constructor_stores.Path.read_bytes") as read, \
                    patch("constructor_stores.subprocess.run") as run:
                # Minimal ELF32 header and null section; no symbols are needed.
                data = bytearray(93)
                data[:7] = b"\x7fELF\x01\x01\x01"
                data[18] = 3
                data[32] = 52
                data[46] = 40
                data[48] = 1
                read.return_value = bytes(data)
                run.side_effect = [SimpleNamespace(stdout=""), SimpleNamespace(stdout=version),
                                   SimpleNamespace(stdout="100: ret")]
                image = Image("fixture")
                image.by_address[0x100] = [{"function": True, "size": 1}]
                self.assertEqual(image.instructions(0x100)[0].mnemonic, "retl")
                self.assertEqual(run.call_args_list[1].args[0], ["objdump", "--version"])
                self.assertEqual(run.call_args.args[0], ["objdump", *options, "-d",
                                                       "--start-address=0x100", "--stop-address=0x101", "fixture"])
                self.assertEqual(run.call_count, 3)
                image.instructions(0x100)
                self.assertEqual(run.call_count, 3)

    def test_listing_columns_and_operand_spellings(self):
        self.assertEqual(parse_listing("""
00000100 <Ctor>:
     100: 8b 44 24 04                   movl 0x4(%esp), %eax # receiver
     104: d9 c1                         fld %st(1)
     106: c7 40 10 ff ff ff ff          movl $-1, 0x10(%eax)
"""), parse_listing("""
00000100 <Ctor>:
 100:\t8b 44 24 04          \tmov 0x4(%esp),%eax
 104:\td9 c1                \tfld %st1
 106:\tc7 40 10 ff ff ff ff \tmovl $-1,0x10(%eax)
 10d:\t00 00 ab
"""))
        self.assertEqual(parse_listing("100: flds 88844b8 <constant+0x4>"),
                         parse_listing("100: flds 0x88844b8"))
        for stem in ("mov", "xchg", "xadd", "cmpxchg"):
            for suffix, reg in (("b", "%al"), ("w", "%ax"), ("l", "%eax")):
                self.assertEqual(parse_listing(f"100: {stem}{suffix} {reg}, (%ebx)"),
                                 parse_listing(f"100: {stem} {reg},(%ebx)"))
        self.assertEqual(parse_listing("100: shll %cl, %eax"),
                         parse_listing("100: shl %cl,%eax"))
        # Memory-only operations must carry their explicit size; do not infer
        # float precision from the width of the addressing register.
        for name in ("flds", "fldl", "fldt", "fsts", "fstps", "fstl", "fstpl", "fstpt",
                     "filds", "fildl", "fildll", "fistps", "fistpl", "fistpll", "fnstcw"):
            self.assertEqual(parse_listing(f"100: {name} 0x10(%ebx)")[0].mnemonic, name)

    def test_sib_no_index_alignment_instruction_preserves_receiver(self):
        events = self.stores("100: movl 0x4(%esp), %esi\n104: leal (%esi,%eiz), %esi\n108: movl $7, 0x20(%esi,%eiz)\n10c: retl")
        self.assertEqual(events[0]["kind"], "store")
        self.assertEqual(events[0]["offset"], 0x20)
        self.assertFalse(events[0]["indexed"])
        events = self.stores("100: movl 0x4(%esp), %esi\n104: leal (%esi,%eax), %esi\n108: movl $7, 0x20(%esi)\n10c: retl")
        self.assertEqual(events[0]["kind"], "unattributed store")

    def test_exchange_instructions_kill_both_register_values(self):
        for mnemonic in ("xchgl", "xaddl", "cmpxchgl"):
            events = self.stores("""
100: movl 0x4(%esp), %eax
104: movl 0x8(%esp), %ebx
108: MNEMONIC %eax, %ebx
10c: movl $1, 0x8(%eax)
110: movl $2, 0x8(%ebx)
114: retl
""".replace("MNEMONIC", mnemonic))
            self.assertTrue(all(e["kind"] == "unattributed store" for e in events))

    def test_integer_x87_store_has_its_full_eight_byte_extent(self):
        events = self.stores("100: movl 0x4(%esp), %eax\n104: fildll 0x900\n108: fistpll 0x10(%eax)\n10c: retl")
        self.assertEqual(events[0]["width"], 8)
        self.assertIsNone(events[0]["value"])

    def test_constant_call_argument_and_leaf_forwarding(self):
        calls = self.stores("""
100: subl $0x10, %esp
104: movl 0x14(%esp), %eax
108: movl %eax, (%esp)
10c: movl $0x3f000000, 0x4(%esp)
110: calll 0x200 <setDelay>
114: retl
""")
        self.assertEqual(calls[0]["argument_word"], 0x3f000000)
        insns = parse_listing("""
200: movl 0x4(%esp), %eax
204: flds 0x8(%esp)
208: fsts 0x20(%eax)
20c: fmuls 0x900
210: fstps 0x24(%eax)
214: retl
""")
        events = extract(insns, argument_word=calls[0]["argument_word"])
        self.assertEqual(events[0]["value"], 0x3f000000)
        self.assertIsNone(events[1]["value"])

    def test_accessor_reads_use_the_receiver_provenance(self):
        insns = parse_listing("""
100: movl 0x4(%esp), %eax
104: movl 0x8(%esp), %edx
108: movl 0x14(%edx), %ecx
10c: flds 0x20(%eax)
110: retl
""")
        self.assertEqual(extract(insns), [])
        reads = extract(insns, include_reads=True)
        self.assertEqual([(e["kind"], e["offset"], e["width"]) for e in reads],
                         [("load", 0x20, 4)])

    def test_consumers_include_comparisons_arithmetic_and_block_copy_sources(self):
        events = extract(parse_listing("""
100: movl 0x4(%esp), %ebx
104: cmpl $0, 0x20(%ebx)
108: testb $1, 0x24(%ebx)
10c: fmuls 0x28(%ebx)
110: addl $1, 0x2c(%ebx)
114: leal 0x30(%ebx), %esi
118: rep movsl (%esi), %es:(%edi)
11c: fstps 0x40(%ebx)
120: movl $1, 0x44(%ebx)
124: retl
"""), include_reads=True)
        reads = [e for e in events if e["kind"] == "load"]
        self.assertEqual([(e["offset"], e["width"]) for e in reads],
                         [(0x20, 4), (0x24, 1), (0x28, 4), (0x2c, 4), (0x30, 4)])
        self.assertTrue(reads[-1]["loop"])
        stores = [e for e in events if e["kind"] == "store"]
        self.assertEqual([e["offset"] for e in stores], [0x2c, 0x40, 0x44])

    def test_condition_code_destinations_are_one_byte_writes_without_reads(self):
        for mnemonic in ("sete", "setne", "seta", "setb", "setl", "setg", "setle"):
            events = extract(parse_listing("100: movl 0x4(%esp), %ebx\n104: " + mnemonic + " 0x20(%ebx)\n108: retl"),
                             include_reads=True)
            self.assertEqual([(e["kind"], e["offset"], e["width"]) for e in events], [("store", 0x20, 1)])
            self.assertIsNone(events[0]["value"])

    def test_indexed_accessor_identifies_an_array_base_without_an_element(self):
        reads = extract(parse_listing("""
100: movl 0x4(%esp), %eax
104: movl 0x8(%esp), %edx
108: movl 0x90(%eax,%edx,4), %eax
10c: retl
"""), include_reads=True)
        self.assertEqual([(e["offset"], e["width"], e["indexed"], e["value"]) for e in reads],
                         [(0x90, 4, True, None)])

    def stores(self, text):
        return extract(parse_listing(text), FixtureImage())

    def test_vector_literal_and_unknown_upper_lanes(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: movaps 0x900, %xmm0
108: movups %xmm0, 0x10(%ebx)
10c: movss 0x88844b8, %xmm0
110: movss %xmm0, 0x20(%ebx)
114: movaps %xmm0, 0x30(%ebx)
118: retl
""")
        self.assertEqual(events[0]["value"], 0x123456789abcdef)
        self.assertEqual(events[0]["width"], 16)
        self.assertEqual(events[1]["value"], 0x42c80000)
        self.assertIsNone(events[2]["value"])

    def test_tail_call_after_frame_teardown(self):
        # EngineSoundTemplate ends with a jump to reset(), not a call/return.
        for epilogue in ("popl %ebp", "leave"):
            with self.subTest(epilogue=epilogue):
                events = self.stores("""
100: pushl %ebp
101: movl %esp, %ebp
104: movl 0x8(%ebp), %eax
108: movb $0x0, (%eax)
10b: movl %eax, 0x8(%ebp)
10e: EPILOGUE
110: jmp 0x300 <reset>
""".replace("EPILOGUE", epilogue))
                self.assertEqual(events[-1]["kind"], "tail call")
                self.assertEqual(events[-1]["offset"], 0)
                self.assertEqual(events[-1]["target"], 0x300)
                self.assertFalse(events[-1]["conditional"])

    def test_engine_constants(self):
        # ELF EngineTemplate C2 0x082a3ce0: hand-read excerpts, preserving
        # register assignments and the read-only 100.0f load at 0x082a3dca.
        events = self.stores("""
82a3ce0: pushl %ebp
82a3ce1: movl %esp, %ebp
82a3cee: movl 0x8(%ebp), %ebx
82a3d1b: movl $0x3f800000, %eax
82a3d20: movl %eax, 0x21c(%ebx)
82a3da3: movl $0x3f800000, 0x3e0(%ebx)
82a3dca: flds 0x88844b8
82a3e4a: fsts 0x58c(%ebx)
82a3ef5: movl $0x4144051f, %eax
82a3efa: movl %eax, 0x62c(%ebx)
82a4200: retl
""")
        self.assertEqual([(e["offset"], e["width"], e["value"]) for e in events],
                         [(0x21c, 4, 0x3f800000), (0x3e0, 4, 0x3f800000),
                          (0x58c, 4, 0x42c80000), (0x62c, 4, 0x4144051f)])
        self.assertEqual(events[0]["offset_hex"], "0x21c")
        self.assertEqual(events[-1]["bits"], "0x4144051f")

    def test_other_base_is_not_this(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: movl 0x8(%esp), %edi
108: movl $0x7, 0x10(%edi)
10c: movl $0x8, 0x10(%ebx)
110: retl
""")
        self.assertEqual(events[0]["kind"], "unattributed store")
        self.assertIsNone(events[0]["offset"])
        self.assertEqual(events[1]["offset"], 0x10)

    def test_conditional_and_join(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: testl %eax, %eax
108: je 0x120
10c: movl $0x1, 0x10(%ebx)
110: movl $0x2, %eax
114: jmp 0x124
120: movl $0x3, %eax
124: movl %eax, 0x14(%ebx)
128: retl
""")
        self.assertTrue(events[0]["conditional"])
        self.assertFalse(events[1]["conditional"])
        self.assertIsNone(events[1]["value"])

    def test_indexed_loop_is_not_unrolled(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: xorl %eax, %eax
108: movl $0x0, 0x10(%ebx,%eax,4)
110: incl %eax
114: cmpl $0x3, %eax
118: jle 0x108
11c: retl
""")
        self.assertEqual(len(events), 1)
        self.assertTrue(events[0]["loop"])
        self.assertTrue(events[0]["indexed"])
        self.assertEqual(events[0]["offset"], 0x10)

    def test_call_clobbers_volatile_pointer(self):
        events = self.stores("""
100: movl 0x4(%esp), %eax
104: calll 0x200
108: movl $0x1, 0x10(%eax)
10c: retl
""")
        self.assertEqual(events[0]["kind"], "unattributed store")

    def test_x87_pop_restores_previous_constant(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: fld1
106: fldz
108: fstps 0x10(%ebx)
10c: fstps 0x14(%ebx)
110: retl
""")
        self.assertEqual([e["value"] for e in events], [0, 0x3f800000])

    def test_repeated_string_store_is_a_range(self):
        events = self.stores("""
100: movl 0x4(%esp), %edi
104: xorl %eax, %eax
108: rep stosl %eax, %es:(%edi)
10c: retl
""")
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0]["offset"], 0)
        self.assertEqual(events[0]["width"], 4)
        self.assertTrue(events[0]["loop"])
        self.assertTrue(events[0]["conditional"])

    def test_partial_register_literal_and_call_clobber(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: movb $0x1, %al
108: movb %al, 0x10(%ebx)
10c: calll 0x200
110: movb %al, 0x11(%ebx)
114: retl
""")
        self.assertEqual(events[0]["value"], 1)
        self.assertIsNone(events[-1]["value"])

    def test_partial_argument_read_is_not_an_object_pointer(self):
        events = self.stores("""
100: movzbl 0x4(%esp), %ebx
104: movl $0x7, 0x10(%ebx)
108: retl
""")
        self.assertEqual(events[0]["kind"], "unattributed store")

    def test_partial_stack_write_invalidates_the_word(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: subl $0x10, %esp
108: movl $0x12345678, (%esp)
10c: movb $0x1, (%esp)
110: movl (%esp), %eax
114: movl %eax, 0x10(%ebx)
118: retl
""")
        self.assertIsNone(events[0]["value"])

    def test_loop_pointer_keeps_provenance_without_inventing_offsets(self):
        events = self.stores("""
100: movl 0x4(%esp), %edi
104: movl $0x0, (%edi)
108: addl $0x4, %edi
10c: decl %eax
110: jne 0x104
114: retl
""")
        self.assertEqual(events[0]["kind"], "store")
        self.assertIsNone(events[0]["offset"])
        self.assertTrue(events[0]["loop"])
        self.assertTrue(events[0]["indexed"])

    def test_factory_allocation_preserves_prepared_nonvolatile_literal(self):
        events = extract(parse_listing("""
100: pushl %ebp
101: movl %esp, %ebp
104: cmpl $0x0, 0xc(%ebp)
108: je 0x110
10c: retl
110: movl $0x1e, %esi
114: calll 0x300 <_Znwj@plt>
118: movl %eax, %ebx
11c: movl %esi, 0x164(%ebx)
120: retl
"""), factory=True)
        self.assertEqual(events[0]["offset"], 0x164)
        self.assertEqual(events[0]["value"], 30)
        self.assertFalse(events[0]["conditional"])

    def test_factory_requires_unique_allocation(self):
        with self.assertRaises(ValueError):
            extract(parse_listing("100: retl"), factory=True)

    def test_callee_output_is_not_a_cached_stack_literal(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: subl $0x10, %esp
108: movl $0x7, 0x4(%esp)
10c: leal 0x4(%esp), %eax
110: movl %eax, (%esp)
114: calll 0x300
118: movl 0x4(%esp), %eax
11c: movl %eax, 0x10(%ebx)
120: retl
""")
        self.assertIsNone(events[-1]["value"])

    def test_arithmetic_result_is_reported_as_computed(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: movl $0x5, %eax
108: addl $0x7, %eax
10c: movl %eax, 0x10(%ebx)
110: retl
""")
        self.assertIsNone(events[0]["value"])
        self.assertEqual(events[0]["value_kind"], "computed")

    def test_readonly_constant_through_an_address_register(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: movl $0x88844b8, %eax
108: flds (%eax)
10c: fstps 0x10(%ebx)
110: retl
""")
        self.assertEqual(events[0]["bits"], "0x42c80000")

    def test_string_store_invalidates_stack_constants(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: subl $0x10, %esp
108: movl $0x7, 0x4(%esp)
10c: leal 0x4(%esp), %edi
110: xorl %eax, %eax
114: rep stosl %eax, %es:(%edi)
118: movl 0x4(%esp), %eax
11c: movl %eax, 0x10(%ebx)
120: retl
""")
        self.assertIsNone(events[-1]["value"])

    def test_unknown_write_may_alias_a_cached_stack_word(self):
        events = self.stores("""
100: movl 0x4(%esp), %ebx
104: subl $0x10, %esp
108: movl $0x7, (%esp)
10c: movl $0x9, (%edi)
110: movl (%esp), %eax
114: movl %eax, 0x10(%ebx)
118: retl
""")
        self.assertEqual(events[0]["kind"], "unattributed store")
        self.assertIsNone(events[-1]["value"])

    def test_one_level_leaf(self):
        events = constructor(FixtureImage(), 0x100)
        self.assertEqual(events[0]["kind"], "call")
        self.assertEqual(events[0]["offset"], 0x20)
        self.assertEqual([(e["offset"], e["value"]) for e in events[1:]],
                         [(0x20, 0x3f800000), (0x24, 0)])
        self.assertTrue(all(e["kind"] == "member store" for e in events[1:]))


if __name__ == "__main__":
    unittest.main()
