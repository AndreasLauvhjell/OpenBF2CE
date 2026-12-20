"""Unwritten-member candidates must retain lifecycle and partial-store uncertainty."""

import unittest
import csv
import hashlib
import io
import tempfile
from pathlib import Path
from unittest.mock import patch, Mock

from constructor_reads import candidate_rows, local_write_dominates, constructor_effects, template_receivers, is_constructor, primary_ancestors, reader_contexts, generate, load_listing, reader_this_word, SRET_RECEIVERS
from constructor_stores import extract, parse_listing


class ConstructorReadsTest(unittest.TestCase):
    def test_hidden_result_receiver_requires_image_symbol_and_instructions(self):
        class Image:
            data = b'fixture'
            def name(self, address, mangled=False):
                return SRET_RECEIVERS[address][0]
        image = Image()
        for address, (_, load, register, end) in SRET_RECEIVERS.items():
            body = parse_listing(f'{load:x}: movl 0xc(%ebp), {register}\n{end:x}: retl $4')
            with self.assertRaises(ValueError):
                reader_this_word(image, address, body)
            with patch('constructor_reads.ELF_SHA256', hashlib.sha256(image.data).hexdigest()):
                self.assertEqual(reader_this_word(image, address, body), 8)
                for altered in (parse_listing(f'{load:x}: movl 8(%ebp), {register}\n{end:x}: retl $4'),
                                parse_listing(f'{load:x}: movl 0xc(%ebp), %ebx\n{end:x}: retl $4'),
                                parse_listing(f'{load:x}: movl 0xc(%ebp), {register}\n{end:x}: retl'),
                                parse_listing(f'{load+1:x}: movl 0xc(%ebp), {register}\n{end:x}: retl $4')):
                    with self.assertRaises(ValueError):
                        reader_this_word(image, address, altered)
                with patch.object(image, 'name', return_value='Other::getName()'):
                    with self.assertRaises(ValueError):
                        reader_this_word(image, address, body)
        self.assertEqual(reader_this_word(image, 0x100, []), 4)

    def test_supply_hidden_result_exposes_all_three_quantity_reads(self):
        body = parse_listing('''81bee70: pushl %ebp
81bee71: movl %esp, %ebp
81bee73: subl $0x28, %esp
81bee79: movl 0xc(%ebp), %edx
81bee7c: movl 8(%ebp), %ebx
81bee8e: flds 0x14c(%edx)
81bee98: flds 0x148(%edx)
81beea2: flds 0x144(%edx)
81beec3: retl $4''')
        self.assertFalse([e for e in extract(body, include_reads=True) if e['kind'] == 'load'])
        events = extract(body, include_reads=True, this_word=8)
        self.assertEqual([(e['address'], e['offset'], e['width']) for e in events if e['kind'] == 'load'],
                         [(0x81bee8e, 0x14c, 4), (0x81bee98, 0x148, 4), (0x81beea2, 0x144, 4)])

    def test_generated_inventory_keeps_hidden_result_quantity_reads(self):
        cls = 'dice::hfe::world::SupplyObject'
        class Image:
            data = b'fixture'
            symbols = [dict(function=True, address=0x100, name='_ZN4dice3hfe5world12SupplyObjectC1Ev',
                            demangled=cls+'::SupplyObject()'),
                       dict(function=True, address=0x81bee70, name=SRET_RECEIVERS[0x81bee70][0],
                            demangled=cls+'::getArmorInfo()')]
            def name(self, address, mangled=False):
                return SRET_RECEIVERS[address][0] if address in SRET_RECEIVERS else ''
            def instructions(self, address):
                return parse_listing('100: retl' if address == 0x100 else '''81bee70: pushl %ebp
81bee71: movl %esp, %ebp
81bee79: movl 0xc(%ebp), %edx
81bee7c: movl 8(%ebp), %ebx
81bee8e: flds 0x14c(%edx)
81bee98: flds 0x148(%edx)
81beea2: flds 0x144(%edx)
81beec3: retl $4''')
        with tempfile.TemporaryDirectory() as directory:
            table = Path(directory) / 'fields.csv'
            table.write_text('class,constructor,member,offset,source\n' + ''.join(
                f'{cls},0x100,{member},{offset},fixture.h:1\n' for member, offset in
                [('heal','0x144'),('ammo','0x148'),('shared','0x14c')]))
            opaque = Path(directory) / 'docs/tracks/bf2/constructor-opaque-ranges.csv'
            opaque.parent.mkdir(parents=True)
            opaque.write_text('class_name,constructor,range_start,range_end,member,source\n')
            with patch('constructor_reads.ELF_SHA256', hashlib.sha256(Image.data).hexdigest()), \
                 patch('constructor_reads.template_receivers', return_value=({}, {})), \
                 patch('constructor_reads.classes', return_value={}), \
                 patch('constructor_reads.load_listing'), \
                 patch('constructor_reads.ROOT', Path(directory)):
                rows = list(csv.DictReader(io.StringIO(generate(Image(), [table]))))
                self.assertEqual({(r['member'],r['read']) for r in rows},
                                 {('heal','0x081beea2'),('ammo','0x081bee98'),('shared','0x081bee8e')})
                # Restoring the wrong convention reproduces the omission.
                with patch('constructor_reads.reader_this_word', return_value=4):
                    self.assertEqual(list(csv.DictReader(io.StringIO(generate(Image(), [table])))), [])

    def test_collision_factory_receiver_excludes_only_the_inspected_unused_overload(self):
        cls = "dice::hfe::world::CollisionMesh"
        class Image:
            data = b"fixture"
            symbols = [dict(function=True, address=a, name="_ZN1XC1E" + ("v" if a < 0x839de80 else "Pi"),
                            demangled=cls + "::CollisionMesh(" + ("" if a < 0x839de80 else "int*") + ")")
                       for a in (0x839dc60, 0x839dd70, 0x839de80, 0x839ded0)]
            def name(self, address, mangled=False): return ""
            def instructions(self, address):
                if address < 0x839de80:
                    return parse_listing(f"{address:x}: retl")
                return parse_listing(f"{address:x}: movl 4(%esp), %eax\n{address+4:x}: movl $0, 0x14(%eax)\n{address+8:x}: retl")
        image = Image()
        body = parse_listing("100: movl 4(%esp), %eax\n104: movl 0x14(%eax), %eax\n108: retl")
        method = (dict(address=0x100, demangled=cls + "::read()"), body, extract(body, include_reads=True))
        def candidates():
            contexts = reader_contexts(image, cls, [], {}, {})
            return candidate_rows(cls, dict(address=0x839dc60),
                                  [dict(member="geometry", offset=0x14, source="fixture.h:1")], [],
                                  [method], contexts)
        # An unverified image never inherits this allocation proof.
        self.assertEqual(len(candidates()), 1)
        with patch("constructor_reads.ELF_SHA256", hashlib.sha256(image.data).hexdigest()):
            self.assertEqual(candidates(), [])
            original = image.instructions
            image.instructions = lambda a: parse_listing(f"{a:x}: retl") if a == 0x839de80 else original(a)
            self.assertEqual(len(candidates()), 1)
            image.instructions = original
            # A changed constructor inventory invalidates the closed set.
            image.symbols = image.symbols + [dict(function=True, address=0x200, name="_ZN1XC1Ei",
                                                 demangled=cls + "::CollisionMesh(int)")]
            self.assertEqual(len(candidates()), 1)
            image.symbols = image.symbols[1:-1]
            self.assertEqual(len(candidates()), 1)

    def test_named_sgi_string_constructor_initializes_only_its_proven_receiver(self):
        class Image:
            def name(self, address, mangled=False): return ""
            def instructions(self, address):
                if address != 0x100:
                    raise ValueError("external body")
                return parse_listing(self.listing)
        image = Image()
        image.listing = """100: movl 4(%esp), %ebx
104: leal 0x10(%ebx), %eax
108: movl %eax, (%esp)
10c: calll 0x900 <_ZNSsC1EPKcRKSaIcE@plt>
110: retl"""
        fields = [dict(member="text", offset=0x10, source="fixture.h:1"),
                  dict(member="next", offset=0x14, source="fixture.h:2")]
        body = parse_listing("200: movl 4(%esp), %eax\n204: movl 0x10(%eax), %edx\n208: movl 0x14(%eax), %eax\n20c: retl")
        method = (dict(address=0x200, demangled="X::read()"), body, extract(body, include_reads=True))
        def candidates():
            return candidate_rows("X", dict(address=0x100), fields,
                                  constructor_effects(image, 0x100), [method])
        self.assertEqual([r["member"] for r in candidates()], ["next"])
        baseline = image.listing
        for before, after in (("leal 0x10(%ebx), %eax", "movl 8(%esp), %eax"),
                              ("_ZNSsC1EPKcRKSaIcE@plt", "_ZNSs6assignEPKc@plt"),
                              ("_ZNSsC1EPKcRKSaIcE@plt", "unknown")):
            image.listing = baseline.replace(before, after)
            self.assertEqual([r["member"] for r in candidates()], ["text", "next"])
        image.listing = baseline.replace("104:", "102: testl %ebx, %ebx\n103: je 0x110\n104:")
        self.assertEqual([r["member"] for r in candidates()], ["text", "next"])

    def test_overloads_do_not_duplicate_the_same_complete_receiver_query(self):
        class Image:
            data = b"fixture"
            symbols = [dict(function=True, address=0x100, name="_ZN1XC1Ev", demangled="X::X()"),
                       dict(function=True, address=0x200, name="_ZN1XC1Ei", demangled="X::X(int)"),
                       dict(function=True, address=0x300, name="_ZN1X4readEv", demangled="X::read()")]
            def name(self, address, mangled=False): return ""
            def instructions(self, address):
                return parse_listing("300: movl 4(%esp), %eax\n304: movl 0x10(%eax), %eax\n308: retl"
                                     if address == 0x300 else f"{address:x}: retl")
        with tempfile.TemporaryDirectory() as directory:
            table = Path(directory) / "fields.csv"
            table.write_text("class,constructor,member,offset,source\nX,0x100,value,0x10,fixture.h:1\nX,0x200,value,0x10,fixture.h:1\n")
            with patch("constructor_reads.ELF_SHA256", hashlib.sha256(Image.data).hexdigest()), \
                 patch("constructor_reads.template_receivers", return_value=({}, {})), \
                 patch("constructor_reads.classes", return_value={}), \
                 patch("constructor_reads.load_listing"), \
                 patch("constructor_reads.ROOT", Path(directory)):
                opaque = Path(directory) / "docs/tracks/bf2/constructor-opaque-ranges.csv"
                opaque.parent.mkdir(parents=True)
                opaque.write_text("class_name,constructor,range_start,range_end,member,source\n")
                rows = list(csv.DictReader(io.StringIO(generate(Image(), [table]))))
                self.assertEqual(len(rows), 1)
                self.assertEqual(rows[0]["constructor"], "0x00000100; 0x00000200")
                # Distinct offset evidence must remain distinct, even at the same read.
                with table.open("a") as stream:
                    stream.write("X,0x200,other,0x10,fixture.h:2\n")
                rows = list(csv.DictReader(io.StringIO(generate(Image(), [table]))))
                self.assertEqual({r["member"] for r in rows}, {"value", "other"})
                self.assertEqual(len(rows), 2)

    def test_bulk_listing_preserves_disassembler_options_bytes_and_prefix_addresses(self):
        listing = """00000100 <Ctor>:
 100: 8b 44 24 04 mov 4(%esp),%esi
 104: 66 90 xchg %ax,%ax
 106: f0 lock
 107: 0f c1 46 10 xaddl %eax,0x10(%esi)
 10b: c3 ret
00000200 <Other>:
 200: c3 ret
"""
        for options in ([], ["-M", "suffix"]):
            image = Mock(path="fixture", objdump_options=options, cache={})
            process = Mock(stdout=io.StringIO(listing))
            process.wait.return_value = 0
            with patch("constructor_reads.subprocess.Popen", return_value=process) as popen:
                load_listing(image, {0x100})
            self.assertEqual(popen.call_args.args[0], ["objdump", *options, "-d", "fixture"])
            self.assertEqual(set(image.cache), {0x100})
            effects = extract(image.cache[0x100])
            self.assertEqual([(e["address"], e["offset"], e["width"]) for e in effects],
                             [(0x106, 0x10, 4)])

    def test_constructor_reads_the_templates_chain_not_its_own_later_stores(self):
        class Image:
            data = b"fixture"
            symbols = [dict(function=True, address=0x100, name="_ZN13OtherTemplateC1Ev",
                            demangled="OtherTemplate::OtherTemplate()"),
                       dict(function=True, address=0x200, name="_ZN8ConsumerC1EPK13OtherTemplate",
                            demangled="Consumer::Consumer(OtherTemplate const*)")]
            def name(self, address, mangled=False): return ""
            def instructions(self, address):
                return parse_listing({
                    0x100: "100: retl",
                    0x200: """200: movl 4(%esp), %ebx
204: movl 8(%esp), %esi
208: movl 0x10(%esi), %eax
20c: movl $3, 0x10(%ebx)
210: retl""",
                }[address])
        with tempfile.TemporaryDirectory() as directory:
            table = Path(directory) / "fields.csv"
            table.write_text("class,constructor,member,offset,source\nOtherTemplate,0x100,value,0x10,fixture.h:1\nConsumer,0x200,own,0x10,fixture.h:2\n")
            with patch("constructor_reads.ELF_SHA256", hashlib.sha256(Image.data).hexdigest()), \
                 patch("constructor_reads.template_receivers", return_value=({}, {})), \
                 patch("constructor_reads.classes", return_value={}), \
                 patch("constructor_reads.load_listing"), \
                 patch("constructor_reads.ROOT", Path(directory)):
                opaque = Path(directory) / "docs/tracks/bf2/constructor-opaque-ranges.csv"
                opaque.parent.mkdir(parents=True)
                opaque.write_text("class_name,constructor,range_start,range_end,member,source\n")
                rows = list(csv.DictReader(io.StringIO(generate(Image(), [table]))))
                self.assertEqual([(r["class"], r["member"], r["read"]) for r in rows],
                                 [("OtherTemplate", "value", "0x00000208")])

    def test_interface_reads_require_every_concrete_vtable_receivers_constructor(self):
        interface = "dice::hfe::world::IObject"
        class Image:
            symbols = [dict(function=True, address=address, name="_ZN1" + cls + "C1Ev",
                            demangled=cls + "::" + cls + "()")
                       for address, cls in ((0x100, "First"), (0x200, "Second"))]
            vtables = [dict(address=address, size=0x100, demangled="vtable for " + cls)
                       for address, cls in ((0x1000, interface), (0x2000, "First"), (0x3000, "Second"))]
            def constant(self, address, width):
                return 0x8116560 if address % 0x1000 == 0xe0 else 0
            def name(self, address, mangled=False): return ""
            def instructions(self, address):
                return parse_listing(f"{address:x}: movl 4(%esp), %eax\n{address+4:x}: movl $0, 0x4c(%eax)\n{address+8:x}: retl")
        image = Image()
        body = parse_listing("8116560: movl 4(%esp), %eax\n8116567: movl 0x4c(%eax), %eax\n811656a: retl")
        method = (dict(address=0x8116560, demangled=interface + "::getNetworkable() const"), body,
                  extract(body, include_reads=True))
        fields = [dict(member="networkable", offset=0x4c, source="fixture.h:1")]
        fallback = [(dict(address=0x400), [])]
        contexts = reader_contexts(image, interface, fallback, {}, {})
        self.assertEqual(candidate_rows(interface, dict(address=0x400), fields, [], [method], contexts), [])
        image.symbols.pop()  # A vtable with no established constructor must retain the read.
        contexts = reader_contexts(image, interface, fallback, {}, {})
        self.assertEqual(len(candidate_rows(interface, dict(address=0x400), fields, [], [method], contexts)), 1)
        # A known constructor that leaves the field unwritten must also retain it.
        image.symbols.append(dict(function=True, address=0x300, name="_ZN6SecondC1Ev", demangled="Second::Second()"))
        instructions = image.instructions
        image.instructions = lambda address: parse_listing("300: retl") if address == 0x300 else instructions(address)
        contexts = reader_contexts(image, interface, fallback, {}, {})
        self.assertEqual(len(candidate_rows(interface, dict(address=0x400), fields, [], [method], contexts)), 1)

    def test_inlined_factory_supplies_the_derived_readers_base_chain(self):
        class Image:
            symbols = [dict(function=True, address=0x200, name="_ZN4BaseC2Ev",
                            demangled="Base::Base()")]
            def name(self, address, mangled=False):
                return "Base::Base()" if address == 0x200 else ""
            def instructions(self, address):
                return parse_listing({
                    0x100: """100: movl $0x30, (%esp)
104: calll 0x900 <_Znwj@plt>
108: movl %eax, %ebx
10c: movl %ebx, (%esp)
110: calll 0x200
114: movl $7, 0x24(%ebx)
118: retl""",
                    0x200: "200: movl 4(%esp), %eax\n204: movl $3, 8(%eax)\n208: retl",
                }[address])
        image = Image()
        fields = [dict(member=name, offset=off, source="fixture.h:1") for name, off in
                  (("base", 8), ("derived", 0x24), ("unwritten", 0x28))]
        body = parse_listing("300: movl 4(%esp), %ebx\n304: movl 8(%ebx), %eax\n308: movl 0x24(%ebx), %eax\n30c: movl 0x28(%ebx), %eax\n310: retl")
        method = (dict(address=0x300, demangled="Derived::tick()"), body, extract(body, include_reads=True))
        cache = {}
        effects = constructor_effects(image, 0x100, cache=cache, factory=True)
        factories = {"Derived": [(dict(address=0x100), effects)]}
        contexts = reader_contexts(image, "Base", [], {"Derived": "Base"}, cache, factories)
        rows = candidate_rows("Base", dict(address=0x200), fields, [], [method], contexts)
        self.assertEqual([r["member"] for r in rows], ["unwritten"])
        self.assertEqual(rows[0]["constructor"], "0x00000100")
        # Factory arguments are never the allocation receiver in ordinary extraction.
        ordinary = constructor_effects(image, 0x100, cache=cache)
        self.assertFalse([e for e in ordinary if e["kind"] in ("store", "member store")])
        contexts = reader_contexts(image, "Base", [], {"Derived": "Base"}, cache)
        rows = candidate_rows("Base", dict(address=0x200), fields, [], [method], contexts)
        self.assertEqual(len(rows), 3)

    def test_reader_uses_complete_concrete_chain_including_secondary_base(self):
        class Image:
            symbols = [dict(function=True, address=address, name="_ZN1" + cls + "C1Ev",
                            demangled=cls + "::" + cls + "()")
                       for address, cls in ((0x100, "Derived"), (0x200, "First"), (0x300, "Second"))]
            def name(self, address, mangled=False):
                return next((s["demangled"] for s in self.symbols if s["address"] == address), "")
            def instructions(self, address):
                return parse_listing({
                    0x100: """100: movl 4(%esp), %ebx
104: movl %ebx, (%esp)
108: calll 0x200
10c: leal 0x40(%ebx), %eax
110: movl %eax, (%esp)
114: calll 0x300
118: movl $7, 0x24(%ebx)
11c: retl""",
                    0x200: "200: retl",
                    0x300: "300: movl 4(%esp), %eax\n304: movl $3, 8(%eax)\n308: retl",
                }[address])
        image = Image()
        fields = [dict(member=name, offset=off, source="fixture.h:1") for name, off in
                  (("secondary", 0x48), ("derived", 0x24), ("unwritten", 0x28))]
        body = parse_listing("400: movl 4(%esp), %ebx\n404: movl 0x48(%ebx), %eax\n408: movl 0x24(%ebx), %eax\n40c: movl 0x28(%ebx), %eax\n410: retl")
        method = (dict(address=0x400, demangled="Derived::tick()"), body, extract(body, include_reads=True))
        fallback = [(dict(address=0x200), [])]
        contexts = reader_contexts(image, "Derived", fallback, {"Derived": "First"}, {})
        rows = candidate_rows("Derived", dict(address=0x100), fields, [], [method], contexts)
        self.assertEqual([r["member"] for r in rows], ["unwritten"])
        self.assertEqual(rows[0]["constructor"], "0x00000100")
        effects = contexts(method[0])[0][1]
        self.assertLess(next(n for n, e in enumerate(effects) if e["address"] == 0x304),
                        next(n for n, e in enumerate(effects) if e["address"] == 0x118))
        self.assertEqual([(e["offset"], e["address"]) for e in effects if e["kind"] == "member store"],
                         [(0x48, 0x304)])
        # First's own fields are still audited against Derived, not First's
        # empty constructor. Second starts beyond First's complete extent.
        inherited = reader_contexts(image, "First", fallback, {"Derived": "First"}, {})
        rows = candidate_rows("First", dict(address=0x200), fields[1:], [], [method], inherited)
        self.assertEqual([r["member"] for r in rows], ["unwritten"])
        # A missing overload must retain both previously covered members.
        image.symbols.append(dict(function=True, address=0x200, name="_ZN1DerivedC2Ei",
                                  demangled="Derived::Derived(int)"))
        contexts = reader_contexts(image, "Derived", fallback, {"Derived": "First"}, {})
        rows = candidate_rows("Derived", dict(address=0x100), fields, [], [method], contexts)
        self.assertEqual([r["member"] for r in rows], ["secondary", "derived", "unwritten"])
        # A pointed-to template is never initialized by its consumer's chain.
        contexts = reader_contexts(image, "Template", fallback, {}, {})
        self.assertEqual(contexts(method[0]), fallback)

    def test_destructors_are_consumers_not_constructors(self):
        for suffix in ("C1Ev", "C2Ev", "C3Ev"):
            self.assertTrue(is_constructor(dict(name="_ZN1X" + suffix)))
        for suffix in ("D0Ev", "D1Ev", "D2Ev", "4tickEv"):
            self.assertFalse(is_constructor(dict(name="_ZN1X" + suffix)))

    def test_deep_symbol_attested_base_chain_does_not_consume_helper_budget(self):
        class Image:
            symbols = [dict(address=address, function=True, name="_ZN1XC1Ev")
                       for address in range(0x100, 0x800, 0x100)]
            def name(self, address, mangled=False):
                return "Base::Base()"
            def instructions(self, address):
                if address == 0x700:
                    return parse_listing("700: movl 4(%esp), %eax\n704: movl $0, 8(%eax)\n708: retl")
                return parse_listing(f"{address:x}: movl 4(%esp), %eax\n{address+4:x}: movl %eax, (%esp)\n{address+8:x}: calll 0x{address+0x100:x}\n{address+12:x}: retl")
        image = Image()
        self.assertEqual([e["offset"] for e in constructor_effects(image, 0x100)
                          if e["kind"] == "member store"], [8])
        image.constructor_targets = set()
        self.assertFalse([e for e in constructor_effects(image, 0x100) if e["kind"] == "member store"])

    def test_opaque_interior_consumers_remain_visible_when_constructor_writes(self):
        fields = [dict(member="m_opaque", offset=0x20, opaque_end=0x30, source="fixture.h:1")]
        body = parse_listing("200: movl 0x4(%esp), %ebx\n204: movl 0x24(%ebx), %eax\n208: movl 0x30(%ebx), %eax\n20c: retl")
        method = (dict(address=0x200, demangled="X::tick()"), body, extract(body, include_reads=True))
        store = dict(kind="store", offset=0x24, width=4, indexed=False, conditional=False, loop=False)
        rows = candidate_rows("X", dict(address=0x100), fields, [store], [method])
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["offset"], "0x24")
        self.assertEqual(rows[0]["read"], "0x00000204")
        self.assertIn("constructor write covers read", rows[0]["status"])
        rows = candidate_rows("X", dict(address=0x100), fields, [], [])
        self.assertIn("no mapped opaque consumer", rows[0]["status"])

    def test_declared_template_roots_include_primary_base_and_specific_constructor_type(self):
        class Image:
            symbols = [dict(function=True, name="_ZN1C2E", demangled="world::Rope::Rope(world::RopeTemplate const*)")]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "Code/BF2/Game/Objects/Objects.h"
            path.parent.mkdir(parents=True)
            path.write_text("""namespace world {
class IObjectTemplate {};
class BaseTemplate : public IObjectTemplate {};
class RopeTemplate : public BaseTemplate {};
class OtherTemplate : public IObjectTemplate {};
class IObject {
    const IObjectTemplate* m_template; // +0x14
};
class Object : public IObject {};
class Rope : public Object {
    const RopeTemplate* m_specific; // ELF +0x144
    const OtherTemplate* m_other; // ELF +0x148
    const RopeTemplate* m_noEvidence;
};
class VirtualRope : public virtual Object {};
class UnknownPrimary : public Missing, public Object {};
}""")
            with patch("constructor_reads.ROOT", root):
                receivers, bases = template_receivers(Image(), [], with_bases=True)
            self.assertEqual(receivers["world::Rope"], {0x14: "world::RopeTemplate",
                                                       0x144: "world::RopeTemplate", 0x148: "world::OtherTemplate"})
            self.assertEqual(primary_ancestors("world::Rope", bases), ["world::Object", "world::IObject"])
            self.assertNotIn("world::VirtualRope", bases)
            self.assertNotIn("world::UnknownPrimary", bases)

    def test_constructor_helper_and_base_writes_keep_offsets_and_conditions(self):
        class Image:
            def name(self, address, mangled=False):
                return {0x200: "Base::Base()", 0x300: "X::reset()"}.get(address, "")
            def instructions(self, address):
                return parse_listing({
                    0x100: "100: movl 0x4(%esp), %ebx\n104: leal 0x10(%ebx), %eax\n108: movl %eax, (%esp)\n10c: calll 0x200\n110: testl %eax, %eax\n114: je 0x124\n118: movl %ebx, (%esp)\n11c: calll 0x300\n124: retl",
                    0x200: "200: movl 0x4(%esp), %eax\n204: movl $0, 0x8(%eax)\n208: retl",
                    0x300: "300: movl 0x4(%esp), %eax\n304: movl $0, 0x20(%eax)\n308: retl",
                }[address])
        stores = [e for e in constructor_effects(Image(), 0x100) if e["kind"] == "member store"]
        self.assertEqual([(e["offset"], e["conditional"]) for e in stores], [(0x18, False), (0x20, True)])

    def test_constructor_output_buffer_does_not_hide_unconditional_helpers(self):
        class Image:
            def name(self, address, mangled=False):
                return {0x200: "X::initAnimation()", 0x300: "X::resetInstance()"}.get(address, "")
            def instructions(self, address):
                return parse_listing({
                    0x100: """100: pushl %ebp
104: movl %esp, %ebp
108: subl $0x20, %esp
10c: movl 0x8(%ebp), %ebx
110: movl %ebx, -0x4(%ebp)
114: leal -0x10(%ebp), %eax
118: movl %eax, (%esp)
11c: calll 0x400
120: movl %eax, (%ecx)
124: movl -0x4(%ebp), %eax
128: movl %eax, (%esp)
12c: calll 0x200
130: movl 0x8(%ebp), %eax
134: movl %eax, (%esp)
138: calll 0x300
13c: leave
140: retl""",
                    0x200: "200: movl 0x4(%esp), %eax\n204: movl $0, 0x250(%eax)\n208: retl",
                    0x300: "300: movl 0x4(%esp), %eax\n304: movl $0, 0x278(%eax)\n308: retl",
                }[address])
        effects = constructor_effects(Image(), 0x100)
        stores = [e for e in effects if e["kind"] == "member store"]
        self.assertEqual([(e["offset"], e["conditional"]) for e in stores],
                         [(0x250, False), (0x278, False)])
        self.assertTrue({"X::initAnimation()", "X::resetInstance()"}.issubset(
            {e["callee"] for e in effects if e["kind"] == "call"}))

    def test_explicit_overwrite_of_saved_receiver_still_hides_helper(self):
        class Image:
            def name(self, address, mangled=False):
                return "X::reset()"
            def instructions(self, address):
                return parse_listing({
                    0x100: "100: movl $0, 0x4(%esp)\n104: movl 0x4(%esp), %eax\n108: movl %eax, (%esp)\n10c: calll 0x200\n110: retl",
                    0x200: "200: movl 0x4(%esp), %eax\n204: movl $0, 0x20(%eax)\n208: retl",
                }[address])
        self.assertFalse([e for e in constructor_effects(Image(), 0x100) if e["kind"] == "member store"])

    def test_fresh_call_receiver_after_unknown_stack_join(self):
        class Image:
            def name(self, address, mangled=False):
                return "X::reset()"
            def instructions(self, address):
                return parse_listing({
                    0x100: """100: movl 0x4(%esp), %esi
104: testl %eax, %eax
108: je 0x110
10c: subl $4, %esp
110: movl %esi, (%esp)
114: calll 0x200
118: calll 0x200
11c: retl""",
                    0x200: "200: movl 0x4(%esp), %eax\n204: movl $0, 0x20(%eax)\n208: retl",
                }[address])
        effects = constructor_effects(Image(), 0x100)
        self.assertEqual([e["address"] for e in effects if e["kind"] == "call"], [0x114])
        self.assertEqual([e["offset"] for e in effects if e["kind"] == "member store"], [0x20])
        # Strict equality extraction must not acquire the discovery-only root.
        self.assertFalse([e for e in extract(Image().instructions(0x100)) if e["kind"] == "call"])

    def test_outgoing_receiver_expires_on_stack_mutation_or_unknown_write(self):
        class Image:
            mutation = "popl %eax"
            def name(self, address, mangled=False):
                return "X::reset()"
            def instructions(self, address):
                if address == 0x200:
                    return parse_listing("200: movl 4(%esp), %eax\n204: movl $0, 0x20(%eax)\n208: retl")
                return parse_listing("100: movl 4(%esp), %esi\n104: testl %eax, %eax\n108: je 0x110\n"
                                     "10c: subl $4, %esp\n110: movl %esi, (%esp)\n114: " + self.mutation +
                                     "\n118: calll 0x200\n11c: retl")
        for mutation in ("popl %eax", "pushl $0", "leal 4(%esp), %esp",
                         "movl %eax, %esp", "addl $4, %esp", "movl %edx, (%ecx)", "rep stosl %eax, %es:(%edi)"):
            image = Image()
            image.mutation = mutation
            self.assertFalse([e for e in constructor_effects(image, 0x100) if e["kind"] == "member store"], mutation)

    def test_branch_writes_must_cover_every_path_and_every_read_byte(self):
        prefix = "100: movl 0x4(%esp), %ebx\n104: testl %eax, %eax\n108: je 0x114\n"
        for branch, expected in (("10c: movl $1, 0x20(%ebx)\n110: jmp 0x118\n114: movl $2, 0x20(%ebx)\n", True),
                                 ("10c: movl $1, 0x20(%ebx)\n110: jmp 0x118\n114: nop\n", False),
                                 ("10c: movb $1, 0x20(%ebx)\n110: jmp 0x118\n114: movl $2, 0x20(%ebx)\n", False)):
            body = parse_listing(prefix + branch + "118: movl 0x20(%ebx), %eax\n11c: retl")
            events = extract(body, include_reads=True)
            read = next(e for e in events if e["kind"] == "load")
            self.assertEqual(local_write_dominates(body, events, read), expected)

    def test_rmw_reads_before_its_own_store_and_loop_does_not_initialize_entry(self):
        body = parse_listing("100: movl 0x4(%esp), %ebx\n104: addl $1, 0x20(%ebx)\n108: jne 0x104\n10c: retl")
        events = extract(body, include_reads=True)
        read = next(e for e in events if e["kind"] == "load")
        self.assertFalse(local_write_dominates(body, events, read))

    def test_constructor_helpers_partial_writes_and_missing_offsets_stay_visible(self):
        fields = [dict(member="m_a", offset=0x20, source="fixture.h:1"),
                  dict(member="m_missing", offset=None, source="fixture.h:2")]
        body = parse_listing("200: movl 0x4(%esp), %ebx\n204: movl 0x20(%ebx), %eax\n208: retl")
        method = (dict(address=0x200, demangled="X::tick()"), body, extract(body, include_reads=True))
        store = dict(kind="store", offset=0x20, width=4, indexed=False, conditional=False, loop=False)
        call = dict(kind="call", callee="Base::Base()")
        for ctor_events, count in (([], 2), ([call], 2), ([dict(store, width=1)], 2),
                                   ([dict(store, conditional=True)], 2), ([store], 1)):
            rows = candidate_rows("X", dict(address=0x100), fields, ctor_events, [method])
            self.assertEqual(len(rows), count)
            self.assertIn("offset not established", rows[-1]["status"])
            if call in ctor_events:
                self.assertEqual(rows[0]["constructor_calls"], "Base::Base()")


if __name__ == "__main__":
    unittest.main()
