"""Source mappings must abstain without explicit layout and literal evidence."""

import unittest
from pathlib import Path
import tempfile

from constructor_defaults import header_members, initializers, literal, rows_for, dedicated_source, constructor_body, array_stores, untouched_default, empty_vector_default, setter_stores, instance_classes, source_inventory, offset_on_line, call_write_ranges, opaque_range_rows, subfields
from constructor_stores import parse_listing


class SourceDefaultsTest(unittest.TestCase):
    def test_nested_forward_declarations_do_not_allocate_member_storage(self):
        fields = header_members("""class XTemplate {
            struct Node;
            class Helper;
            enum Kind : unsigned int;
            struct Node* node;
            int value;
        };""")["XTemplate"]
        self.assertEqual([(f["name"], f["type"]) for f in fields],
                         [("node", "struct Node*"), ("value", "int")])

    def test_pointer_to_output_vector_is_one_member_not_embedded_stl_words(self):
        field = dict(name="out", type="std::vector<Thing*>", offset=0x238,
                     array="", init=None, file="fixture.h", line=1)
        self.assertEqual([f["name"] for f in subfields([field])], ["out.begin", "out.end", "out.capacity"])
        for typ in ("std::vector<Thing*>*", "std::vector<Thing*>* const", "std::vector<Thing*>&"):
            pointer = dict(field, type=typ)
            self.assertEqual(subfields([pointer]), [pointer])
        record = header_members("class X { const std::vector<Thing>& vertices; };", all_records=True)
        self.assertEqual([(f["name"], f["type"]) for f in record["X"]],
                         [("vertices", "const std::vector<Thing>&")])

    def test_frustum_output_pointer_keeps_its_original_offset(self):
        root = Path(__file__).resolve().parents[2]
        fields = header_members((root / "Code/BF2/Scene/Object/BinTreeCuller.h").read_text(),
                                all_records=True)["BinTreeCuller"]
        field = next(f for f in fields if f["name"] == "m_queryAllVisible")
        self.assertEqual((field["offset"], field["type"]), (0x23c, "std::vector<IObject*>*"))
        self.assertEqual(subfields([field]), [field])

    def test_compact_cullers_map_original_offsets_without_native_declaration_order(self):
        root = Path(__file__).resolve().parents[2] / "Code/BF2/Scene/Object"
        expected = {
            "QuadTreeCuller": {"m_refCount": 4, "m_numberOfObjects": 8,
                "m_insertingObject": 0x14, "m_queryOrigin": 0x18, "m_queryRadius": 0x1c,
                "m_queryOut": 0x20, "m_queryPredicator": 0x28, "m_queryGeneration": 0xd4,
                "m_root": 0xd0, "m_queryAllVisible": 0x24, "m_queryFrustum": 0x2c,
                "m_queryPlanes": 0x30, "m_queryPlaneCount": 0x90,
                "m_directionNormalized": 0xac, "m_horizontalHalfLength": 0xc8,
                "m_directionOut": 0xcc},
            "BinTreeCuller": {"m_refCount": 4, "m_root": 8, "m_locked": 0xa44,
                "m_queryPredicator": 0xc, "m_queryFrustum": 0x50, "m_direction": 0x34,
                "m_directionOverLengthSquared": 0x40, "m_directionOut": 0x240},
        }
        for cls, offsets in expected.items():
            fields = {f["name"]: f for f in header_members((root / (cls + ".h")).read_text(),
                                                        all_records=True)[cls]}
            self.assertEqual({name: fields[name]["offset"] for name in offsets}, offsets)
        fields = header_members((root / "QuadTreeCuller.h").read_text(), all_records=True)["QuadTreeCuller"]
        # Native Vec3 helpers represent original Vec2s; assigning their native
        # declaration order would map the unused Y component onto a real X/Z lane.
        for name in ("m_horizontalCentre", "m_horizontalDirectionNormalized", "m_initialized"):
            self.assertIsNone(next(f["offset"] for f in fields if f["name"] == name))

    def test_culler_aggregate_arguments_keep_their_interior_consumer_obligations(self):
        for cls, member, typ, offset, array, end in (
                ("QuadTreeCuller", "m_queryPlanes", "Plane3", 0x30, "[6]", 0x90),
                ("BinTreeCuller", "m_queryFrustum", "Frustum", 0x50, "", 0x238)):
            field = dict(name=member, type=typ, offset=offset, array=array,
                         init=None, file="fixture.h", line=1)
            rows = opaque_range_rows("dice::hfe::world::" + cls, dict(address=0x100), [field], [])
            self.assertEqual([(r["range_start"], r["range_end"]) for r in rows],
                             [(hex(offset), hex(end))])
            # A similarly named member in an unrelated class is not an aggregate proof.
            self.assertEqual(opaque_range_rows("Other", dict(address=0x100), [field], []), [])

    def test_unknown_hud_byte_keeps_an_opaque_consumer_boundary(self):
        field = dict(name="unknownBool", type="bool", offset=0x23, array="",
                     init=None, file="fixture.h", line=1)
        rows = opaque_range_rows("dice::hfe::world::VehicleHudInfo", dict(address=0x100), [field], [])
        self.assertEqual([(r["range_start"], r["range_end"]) for r in rows], [("0x23", "0x24")])
        self.assertIn("other receivers not established", rows[0]["reason"])
        self.assertEqual(opaque_range_rows("OtherHudInfo", dict(address=0x100), [field], []), [])
        for name in ("unknownBool0", "unknownBool1"):
            self.assertEqual(len(opaque_range_rows("dice::hfe::world::WeaponHudInfo", dict(address=0x100),
                                                  [dict(field, name=name)], [])), 1)

    def test_hexadecimal_array_extent_maps_interior_stores(self):
        fields = [dict(name="m_opaque", type="unsigned char", offset=0x20,
                       array="[0x10]", init=None, file="fixture.h", line=1)]
        events = [dict(kind="store", offset=0x24, width=4, indexed=False, loop=False),
                  dict(kind="store", offset=0x30, width=4, indexed=False, loop=False)]
        mapped = array_stores(fields, events)
        self.assertTrue(mapped[0]["range_only"])
        self.assertEqual([(f["name"], f["offset"]) for f in mapped if not f.get("range_only")], [("m_opaque[4]", 0x24)])

    def test_wide_zero_store_can_cover_distinct_declared_byte_members(self):
        fields = [dict(name="m_first", type="bool", offset=0x20, array="", init=None, file="fixture.h", line=1),
                  dict(name="m_second", type="bool", offset=0x21, array="", init=None, file="fixture.h", line=2)]
        event = dict(kind="store", offset=0x20, width=2, address=0x100, value=0, conditional=False, loop=False)
        definition = dict(prefix="X::X()", body="{ m_first = false; m_second = false; }")
        row = rows_for("X", dict(address=0x100), [event], fields, [definition])[0]
        self.assertEqual(row["outcome"], "equal")
        self.assertIn("store covers adjacent declared members: m_first; m_second", row["reason"])
        for changed in ([fields[0]], [fields[0], dict(fields[1], offset=0x22)],
                        [fields[0], dict(fields[1], type="Unknown")]):
            self.assertEqual(rows_for("X", dict(address=0x100), [event], changed, [definition])[0]["outcome"], "not established")
        changed = dict(definition, body="{ m_first = false; m_second = true; }")
        self.assertEqual(rows_for("X", dict(address=0x100), [event], fields, [changed])[0]["outcome"], "differs")

    def test_assigning_a_distinct_owned_string_does_not_hide_a_scalar(self):
        definition = dict(prefix="X::X()", body='{ m_text.assign("name"); m_flag = false; }',
                          owned_strings={"m_text"})
        self.assertEqual(initializers(definition, "m_flag"), "false")
        self.assertIsNone(initializers(definition, "m_text"))
        field = dict(name="m_missing", type="int", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        event = dict(kind="store", offset=0x20, width=4, address=0x100,
                     value=0, conditional=False, loop=False)
        self.assertEqual(rows_for("X", dict(address=0x100), [event], [field], [definition])[0]["outcome"], "differs")
        # An unresolved receiver, or any arbitrary method, can still write it.
        for changed in (dict(definition, owned_strings=set()),
                        dict(definition, body="{ mutate(); m_flag = false; }")):
            self.assertIsNone(initializers(changed, "m_flag"))

    def test_complete_input_record_keeps_mask_words_and_flag_widths(self):
        field = dict(name="m_input", type="io::PlayerInput", offset=0x2a4,
                     array="", init=None, file="fixture.h", line=1)
        fields = subfields([field])
        self.assertEqual([(f["name"], f["offset"]) for f in fields[1:4]],
                         [("m_input.mappingFlags.word0", 0x3a4), ("m_input.mappingFlags.word1", 0x3a8),
                          ("m_input.dword0", 0x3ac)])
        definition = dict(prefix="X::X()", body="{ m_input.mappingFlags = 0x123456789abcdef0ULL; }")
        for index, expected in ((0, 0x9abcdef0), (1, 0x12345678)):
            word = fields[1+index]
            event = dict(kind="store", offset=word["offset"], width=4, address=0x100,
                         value=expected, conditional=False, loop=False)
            self.assertEqual(rows_for("X", dict(address=0x100), [event], [word], [definition])[0]["outcome"], "equal")
        self.assertEqual([(f["offset"], f["type"]) for f in fields[-4:]],
                         [(0x3b4, "unsigned char"), (0x3b5, "unsigned char"), (0x3b6, "unsigned char"), (0x3b7, "unsigned char")])

    def test_three_word_integer_type_is_one_declaration(self):
        fields = header_members("class XTemplate {\n unsigned long long mask;\n};")["XTemplate"]
        self.assertEqual([(f["name"], f["type"]) for f in fields], [("mask", "unsigned long long")])

    def test_source_zero_does_not_become_a_default_when_image_leaves_word_unwritten(self):
        fields = [dict(name="_dword210", type="int", offset=0x210, array="", init=None,
                       file="fixture.h", line=1)]
        definition = dict(prefix="PlayerControlObject::PlayerControlObject()", body="{ _dword210 = 0; }")
        row = rows_for("dice::hfe::world::PlayerControlObject", dict(address=0x81962e0), [], fields, [definition])[0]
        self.assertEqual((row["outcome"], row["source_value"], row["image_value"]), ("not established", "0", ""))
        self.assertIn("image leaves storage unwritten; source explicitly initializes", row["reason"])
        row = rows_for("dice::hfe::world::PlayerControlObject", dict(address=0x100), [], fields, [definition])[0]
        self.assertNotIn("image leaves storage unwritten", row["reason"])

    def test_visible_prefix_survives_as_evidence_only_when_helper_effects_are_unknown(self):
        fields = [dict(name="m_value", type="int", offset=0x20, array="", init=None,
                       file="fixture.h", line=1)]
        definition = dict(prefix="X::X() : m_value(0)", body="{ reset(); }")
        row = rows_for("X", dict(address=0x100), [], fields, [definition])[0]
        self.assertEqual((row["outcome"], row["source_value"], row["image_value"]), ("not established", "0", ""))
        self.assertIn("later helper effects not established", row["reason"])
        event = dict(kind="store", offset=0x20, width=4, address=0x104, value=0,
                     conditional=False, loop=False)
        row = rows_for("X", dict(address=0x100), [event], fields, [definition])[0]
        self.assertEqual(row["outcome"], "not established")

    def test_missing_named_scalar_is_visible_before_callee_resolution(self):
        fields = [dict(name="m_activeCamera", type="ICameraObject*", offset=0x170,
                       array="", init=None, file="fixture.h", line=1)]
        store = dict(kind="store", offset=0x170, width=4, address=0x100, value=0,
                     conditional=False, loop=False)
        empty = dict(prefix="X::X()", body="{}")
        row = rows_for("X", dict(address=0x100), [store], fields, [empty])[0]
        self.assertEqual(row["outcome"], "differs")
        self.assertIn("source constructor never writes", row["reason"])
        helper = dict(prefix="X::X()", body="{ initialize(); }")
        call = dict(kind="call", offset=0, address=0x104, callee="initialize()",
                    conditional=False, loop=False)
        row = rows_for("X", dict(address=0x100), [store, call], fields, [helper])[0]
        self.assertEqual(row["outcome"], "not established")
        self.assertIn("source scalar has no explicit constructor write", row["reason"])
        for initialized in (dict(prefix="X::X() : m_activeCamera(0)", body="{}"),
                            dict(prefix="X::X()", body="{ m_activeCamera = 0; initialize(); }")):
            row = rows_for("X", dict(address=0x100), [store, call], fields, [initialized])[0]
            self.assertNotIn("no explicit constructor write", row["reason"])

    def test_missing_source_write_is_a_difference_despite_image_uncertainty(self):
        field = dict(name="m_counter", type="int", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        store = dict(kind="store", offset=0x20, width=4, address=0x100,
                     value=7, conditional=False, loop=False)
        definition = dict(prefix="X::X()", body="{}")
        later = [dict(kind="call", offset=0, address=0x104, callee="mutate()",
                      conditional=False, loop=False),
                 dict(store, address=0x104, conditional=True),
                 dict(store, address=0x104, indexed=True, loop=True),
                 dict(store, address=0x104, value=9)]
        for effect in later:
            row = rows_for("X", dict(address=0x100), [store, effect], [field], [definition])[0]
            self.assertEqual(row["outcome"], "differs")
            self.assertEqual(row["source_value"], "uninitialized")
            self.assertIn("image stores 0x00000007", row["reason"])
            self.assertIn("final image value requires inspection", row["reason"])
        for event in (dict(store, value=None), dict(store, conditional=True),
                      dict(store, loop=True, indexed=True), dict(store, width=1)):
            row = rows_for("X", dict(address=0x100), [event], [field], [definition])[0]
            self.assertEqual(row["outcome"], "differs")
        # A raw declared pointer that represents a vptr still needs a source
        # write. An actual C++ base vptr has no declared scalar field to map.
        vptr = dict(store, symbol="vtable for X+0x8")
        row = rows_for("X", dict(address=0x100), [vptr], [dict(field, type="void*")], [definition])[0]
        self.assertEqual(row["outcome"], "differs")
        row = rows_for("X", dict(address=0x100), [vptr], [], [definition])[0]
        self.assertNotEqual(row["outcome"], "differs")

    def test_store_width_disagreement_is_visible_even_with_equal_low_bits(self):
        field = dict(name="m_flag", type="int", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        store = dict(kind="store", offset=0x20, width=1, address=0x100,
                     value=0, conditional=False, loop=False)
        definition = dict(prefix="X::X() : m_flag(0)", body="{}")
        row = rows_for("X", dict(address=0x100), [store], [field], [definition])[0]
        self.assertEqual(row["outcome"], "not established")
        self.assertIn("width mismatch: image store 1 byte(s), source element 4 byte(s)", row["reason"])

    def test_interior_byte_store_is_a_fragment_not_a_new_member_offset(self):
        field = dict(name="m_word", type="int", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        event = dict(kind="store", offset=0x21, width=1, address=0x100,
                     value=0, conditional=False, loop=False)
        definition = dict(prefix="X::X() : m_word(0)", body="{}")
        rows = rows_for("X", dict(address=0x100), [event], [field], [definition])
        self.assertEqual(rows[0]["member"], "m_word+0x1")
        self.assertEqual(rows[0]["offset"], "0x21")
        self.assertEqual(rows[0]["outcome"], "not established")
        self.assertIn("width mismatch", rows[0]["reason"])
        self.assertEqual((rows[1]["member"], rows[1]["offset"]), ("m_word", "0x20"))
        missing = dict(prefix="X::X()", body="{}")
        self.assertEqual(rows_for("X", dict(address=0x100), [event], [field], [missing])[0]["outcome"], "differs")

    def test_aggregate_initialization_is_not_an_unwritten_scalar(self):
        field = dict(name="m_offset.x", type="float", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        store = dict(kind="store", offset=0x20, width=4, address=0x100, value=0,
                     conditional=False, loop=False)
        for definition in (dict(prefix="X::X()", body="{}"),
                           dict(prefix="X::X() : m_offset{0, 0, 0}", body="{}"),
                           dict(prefix="X::X()", body="{ m_offset = makeOffset(); }")):
            row = rows_for("X", dict(address=0x100), [store], [field], [definition])[0]
            self.assertNotEqual(row["source_value"], "uninitialized")
            self.assertNotIn("no explicit constructor write", row["reason"])

    def test_opaque_inventory_covers_intersections_and_missing_layouts(self):
        fields = [dict(name="_pad20", type="char", array="[16]", offset=0x20, file="fixture.h", line=1),
                  dict(name="m_unresolved", type="float", array="[3]", offset=None, file="fixture.h", line=2)]
        first = dict(kind="store", offset=0x24, width=4, address=0x100, value=0x3f800000,
                     conditional=False, loop=False)
        other = dict(first, offset=0x40, address=0x104)
        wide = dict(first, offset=0x1e, address=0x108)
        loop = dict(first, offset=None, address=0x110, indexed=True, loop=True)
        unknown_width = dict(first, width=None, address=0x114)
        rows = opaque_range_rows("X", dict(address=0x100), fields, [first, other, wide, loop, unknown_width])
        self.assertEqual([r["store"] for r in rows], ["0x00000100", "0x00000108", "0x00000110", "0x00000114", ""])
        self.assertEqual(rows[0]["range_end"], "0x30")
        self.assertIn("intersection not established", rows[2]["reason"])
        self.assertIn("intersection not established", rows[3]["reason"])
        self.assertIn("not established", rows[4]["reason"])

    def test_callee_ranges_require_call_free_fully_attributed_stores(self):
        class Image:
            def instructions(self, address):
                return parse_listing(self.body)
            def name(self, address, mangled=False):
                return ""
        image = Image()
        event = dict(kind="call", target=0x200, offset=0x10)
        image.body = "200: movl 0x4(%esp), %eax\n204: movl $1, 0x8(%eax)\n208: retl"
        self.assertEqual(call_write_ranges(image, [event])[0]["write_ranges"], [(0x18, 0x1c)])
        for body in ("200: calll 0x300\n204: retl", "200: jmpl *%eax",
                     "200: movl 0x4(%esp), %eax\n204: movl $1, (%eax,%ecx,4)\n208: retl"):
            image.body = body
            self.assertNotIn("write_ranges", call_write_ranges(image, [event])[0])

    def test_store_in_untouched_padding_is_a_difference(self):
        field = dict(name="_pad20[0]", array_parent="_pad20", type="char", offset=0x20,
                     array="", init=None, file="fixture.h", line=1)
        event = dict(kind="store", offset=0x20, width=4, address=0x100, value=0x3f800000,
                     conditional=False, loop=False)
        definition = dict(prefix="XTemplate::XTemplate()", body="{}")
        row = rows_for("XTemplate", dict(address=0x100), [event], [field], [definition])[0]
        self.assertEqual(row["outcome"], "differs")
        self.assertEqual(row["source_value"], "uninitialized")
        self.assertIn("unmodelled", row["reason"])
        self.assertIsNone(initializers(dict(prefix="", body="{ other.m_value = 2; }"), "m_value"))

    def test_opaque_array_names_do_not_hide_uninitialized_storage(self):
        event = dict(kind="store", offset=0x20, width=4, address=0x100, value=7,
                     conditional=False, loop=False)
        definition = dict(prefix="XTemplate::XTemplate()", body="{}")
        for name in ("_pad20", "_field20", "m_unresolved20"):
            field = dict(name=name + "[0]", array_parent=name, type="unsigned int",
                         offset=0x20, array="", init=None, file="fixture.h", line=1)
            row = rows_for("XTemplate", dict(address=0x100), [event], [field], [definition])[0]
            self.assertEqual(row["outcome"], "differs")
            self.assertEqual(row["source_value"], "uninitialized")

    def test_actual_repeated_fill_invalidates_a_preceding_literal(self):
        from constructor_stores import extract
        events = extract(parse_listing("""
100: movl 0x4(%esp), %edi
104: movl $1, 0x11(%edi)
108: xorl %eax, %eax
10c: movl $8, %ecx
110: rep stosl %eax, %es:(%edi)
114: retl
"""))
        field = dict(name="m_value", type="int", offset=0x11, array="", init="1",
                     file="fixture.h", line=1)
        row = rows_for("XTemplate", dict(address=0x100), events, [field], [])[0]
        self.assertEqual(row["outcome"], "not established")
        self.assertIn("range store", row["reason"])

    def test_alignment_before_loop_retains_later_range_overwrite(self):
        from constructor_stores import extract
        field = dict(name="m_value", type="unsigned char", offset=0x13d, array="", init="0",
                     file="fixture.h", line=1)
        for spelling in ("nop", "xchgw %ax,%ax", "xchg %ax,%ax"):
            with self.subTest(spelling=spelling):
                events = extract(parse_listing("""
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
""".replace("SPELLING", spelling)))
                row = rows_for("XTemplate", dict(address=0x826ee80), events, [field], [])[0]
                self.assertEqual(row["outcome"], "not established")
                self.assertIn("range store", row["reason"])

    def test_later_overlapping_and_unbounded_effects_block_equality(self):
        field = dict(name="m_value", type="unsigned char", offset=0x11, array="", init=None, file="fixture.h", line=1)
        definition = dict(prefix=": m_value(1)", body="{}")
        first = dict(kind="store", offset=0x11, width=1, address=0x100, value=1, conditional=False, loop=False)
        cases = [dict(kind="store", offset=0x10, width=4, address=0x104, value=0, conditional=False, loop=False),
                 dict(kind="store", offset=0x11, width=1, address=0x104, value=2, conditional=True, loop=False),
                 dict(kind="store", offset=None, width=4, address=0x104, value=0, indexed=True, conditional=False, loop=True),
                 dict(kind="store", offset=0x10, width=4, address=0x104, value=0, indexed=True, conditional=False, loop=True),
                 dict(kind="call", offset=0, address=0x104, callee="mutate()", conditional=False, loop=False)]
        for later in cases:
            self.assertEqual(rows_for("XTemplate", dict(address=0x100), [first, later], [field], [definition])[0]["outcome"], "not established")
        safe = dict(cases[-1], write_ranges=[(0x20, 0x24)])
        self.assertEqual(rows_for("XTemplate", dict(address=0x100), [first, safe], [field], [definition])[0]["outcome"], "equal")

    def test_source_helper_prevents_assuming_an_initializer_survives(self):
        for body in ("{ setA(2); }", "{ reset(); }", "{ mutate(); }"):
            definition = dict(prefix=": m_a(1)", body=body)
            self.assertIsNone(initializers(definition, "m_a"))
            field = dict(name="m_a", type="int", offset=8, array="", init="1", file="fixture.h", line=1)
            event = dict(kind="store", offset=8, width=4, address=0x100, value=1, conditional=False, loop=False)
            self.assertEqual(rows_for("XTemplate", dict(address=0x100), [event], [field], [definition])[0]["outcome"], "not established")

    def test_only_explicit_or_leading_offset_annotations_are_accepted(self):
        self.assertIsNone(offset_on_line("float m_a; // copied to Player +0x24c"))
        self.assertEqual(offset_on_line("/* 520 */ float m_a; // PE +0x2d0"), 520)
        self.assertEqual(offset_on_line("float m_a; // +0x24c"), 0x24c)

    def test_unwritten_original_member_keeps_source_initializer_visible(self):
        field = dict(name="m_value", type="int", offset=0x20, array="", init=None,
                     file="fixture.h", line=1)
        definition = dict(prefix="XTemplate::XTemplate() : m_value(7)", body="{}")
        row = rows_for("XTemplate", dict(address=0x100), [], [field], [definition])[0]
        self.assertEqual(row["outcome"], "not established")
        self.assertEqual(row["source_value"], "7")
        self.assertIn("no own-body store", row["reason"])

    def test_registration_macro_does_not_hide_constructor(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "Code/BF2/Game/Objects/Example.cpp"
            path.parent.mkdir(parents=True)
            path.write_text("""namespace dice { namespace hfe { namespace world {
REGISTER_LEAF(XTemplate)
XTemplate::XTemplate() : m_value(2) { m_other = 3; }
} } }""")
            _, definitions = source_inventory(root)
            ds = definitions["dice::hfe::world::XTemplate"]
            self.assertEqual(len(ds), 1)
            self.assertEqual(initializers(ds[0], "m_value"), "2")
            self.assertEqual(initializers(ds[0], "m_other"), "3")

    def test_file_wide_client_offsets_do_not_map_server_fields(self):
        fields = header_members("""// Retail offsets below describe BF2.exe x86.
class Object {
    float m_client; // +0x174
    float m_server; // ELF +0x140 / PE +0x178
};""", all_records=True)["Object"]
        self.assertEqual([f["offset"] for f in fields], [None, 0x140])

    def test_same_line_constructor_overloads_keep_their_own_initializers(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "Code/BF2/Game/Objects/Example.h"
            path.parent.mkdir(parents=True)
            path.write_text("""namespace dice { namespace hfe { namespace world {
class Object {
public:
    Object() : m_value(1) {} Object(int input) : m_value(2) {}
    int m_value;
}; } } }""")
            _, definitions = source_inventory(root, include_instances=True)
            ds = definitions["dice::hfe::world::Object"]
            # The generic source scanner currently emits only the second
            # inline overload; it must not borrow the first one's initializer.
            self.assertEqual([(d["nparams"], initializers(d, "m_value")) for d in ds], [(1, "2")])

    def test_instance_inventory_merges_variants_but_keeps_overloads(self):
        class Image:
            symbols = [dict(function=True, name="_ZN4dice3hfe5world7SoldierC1Ev", address=0x110, demangled="dice::hfe::world::Soldier::Soldier()"),
                       dict(function=True, name="_ZN4dice3hfe5world7SoldierC2Ev", address=0x100, demangled="dice::hfe::world::Soldier::Soldier()"),
                       dict(function=True, name="_ZN4dice3hfe5world7SoldierC2Ei", address=0x200, demangled="dice::hfe::world::Soldier::Soldier(int)"),
                       dict(function=True, name="_ZN4dice3hfe5world7SoldierC2EPNS1_15SoldierTemplateE", address=0x250, demangled="dice::hfe::world::Soldier::Soldier(dice::hfe::world::SoldierTemplate*)"),
                       dict(function=True, name="_ZN4dice3hfe5world48_GLOBAL__N__ZN4dice3hfe5world13PortalManagerC2Ev17PortalObjectsPred9predicateEPNS1_7IObjectE", address=0x280, demangled="dice::hfe::world::(anonymous namespace)::PortalObjectsPred::predicate(dice::hfe::world::IObject*)"),
                       dict(function=True, name="_ZN4dice3hfe5world15SoldierTemplateC2Ev", address=0x300, demangled="dice::hfe::world::SoldierTemplate::SoldierTemplate()")]
        self.assertEqual([s["address"] for _, s in instance_classes(Image())], [0x100, 0x200, 0x250])
        self.assertEqual(header_members("class Object {\n int m_value;\n};", all_records=True)["Object"][0]["name"], "m_value")

    def test_setter_forwarding_compares_the_actual_source_setter(self):
        class Image:
            def instructions(self, address):
                return parse_listing("200: movl 0x4(%esp), %eax\n204: flds 0x8(%esp)\n208: fstps 0x20(%eax)\n20c: retl")
            def name(self, address, mangled=False):
                return ""
        cls = "dice::hfe::world::XTemplate"
        caller = dict(file="fixture.cpp", prefix="XTemplate::XTemplate()", body="{ setDelay(0.5f); }")
        callee = dict(namespaces=["dice", "hfe", "world"], comps=["XTemplate", "setDelay"], types=("float",),
                      params="float seconds", body="{ m_delay = seconds; }")
        call = dict(kind="call", address=0x110, target=0x200, offset=0, argument_word=0x3f000000,
                    callee_mangled="_ZN4dice3hfe5world9XTemplate8setDelayEf",
                    callee=cls + "::setDelay(float)", conditional=False, loop=False)
        field = dict(name="m_delay", type="float", offset=0x20, array="", init=None, file="fixture.h", line=1)
        for body, outcome in (("{ m_delay = seconds; }", "equal"), ("{ m_delay = 1.0f; }", "differs")):
            cache = {Path("fixture.cpp"): [dict(callee, body=body)]}
            events = setter_stores(Image(), [call], [caller], root=Path("."), cache=cache)
            rows = rows_for(cls, dict(address=0x100), events, [field], [caller])
            self.assertEqual(rows[1]["outcome"], outcome)
        events = setter_stores(Image(), [dict(call, argument_word=None)], [caller], root=Path("."))
        self.assertEqual(len(events), 1)
        events = setter_stores(Image(), [dict(call, callee_mangled="_ZN4dice3hfe5world9XTemplate8setDelayEi")],
                               [caller], root=Path("."))
        self.assertEqual(len(events), 1)

    def test_braced_member_initializer_precedes_the_body(self):
        text = """XTemplate::XTemplate()
            : m_position{0.0f, 0.0f, 0.0f}, m_other(2), m_nested{{1}, {2}}
            { m_delay.value = 0.0f; }
        """
        begin, end = constructor_body(text)
        self.assertEqual(text[begin:end + 1], "{ m_delay.value = 0.0f; }")
        definition = dict(prefix=text[:begin], body=text[begin:end + 1])
        self.assertEqual(initializers(definition, "m_delay.value"), "0.0f")
        self.assertEqual(initializers(definition, "m_other"), "2")
        self.assertIsNone(constructor_body("XTemplate::XTemplate();"))

    def test_float_bits_and_hex_suffixes(self):
        self.assertEqual(literal("100.0f", "float", 4), 0x42c80000)
        self.assertEqual(literal("0xFFFFFFFFu", "unsigned int", 4), 0xffffffff)
        self.assertEqual(literal("0x4144051f", "int", 4), 0x4144051f)
        self.assertEqual(literal("99", "bool", 1), 1)
        self.assertEqual(literal("1.0f / 30.0f", "float", 4), 0x3d088889)
        self.assertEqual(literal("(16777216.0f + 1.0f) - 16777216.0f", "float", 4), 0)
        self.assertEqual(literal("-7 / 3", "int", 4), 0xfffffffe)
        self.assertIsNone(literal("1.0 / 30.0f", "float", 4))
        self.assertIsNone(literal("2147483647 + 1", "int", 4))
        self.assertEqual(literal("io::PINone", "int", 4, {"io::PINone": 64}), 64)
        self.assertIsNone(literal("some_other_member", "int", 4))

    def test_offsets_and_multiple_declarations(self):
        fields = header_members("""
class ExampleTemplate {
    /* ELF +0x10 / PE +0x30 */ float m_value;
    int m_unknown;
    float m_a, m_b;
    mutable Thing* m_cache; // +0x20
    float get() const { return m_value; }
};
""")["ExampleTemplate"]
        self.assertEqual([(f["name"], f["offset"]) for f in fields],
                         [("m_value", 16), ("m_unknown", None), ("m_a", None), ("m_b", None), ("m_cache", 32)])

    def test_pe_only_offset_is_not_elf(self):
        fields = header_members("class XTemplate {\n float m_value; // PE +0x30\n};")["XTemplate"]
        self.assertIsNone(fields[0]["offset"])

    def test_elf_offsets_without_hex_prefix_and_byte_bitfield(self):
        fields = header_members("""class XTemplate {
          unsigned char m_sleep : 1; // ELF +9C
          bool m_transparent; // ELF +9D / PE +210
        };""")["XTemplate"]
        self.assertEqual(fields[0]["offset"], 0x9c)
        self.assertEqual(fields[0]["bit_width"], 1)
        self.assertEqual(fields[1]["offset"], 0x9d)

    def test_multiline_method_parameters_are_not_members(self):
        fields = header_members("""class XTemplate {
          void setCapsule(int bone,
                          float radius, float length);
          int m_value;
        };""")["XTemplate"]
        self.assertEqual([f["name"] for f in fields], ["m_value"])

    def test_leaf_macro_refcount_keeps_declaration_order(self):
        fields = header_members("""class XTemplate {
          BF2_TEMPLATE_LEAF(XTemplate); BF2_TEMPLATE_LEAF_IBASE;
          int m_value;
        };""")["XTemplate"]
        self.assertEqual([f["name"] for f in fields], ["m_refCount", "m_value"])

    def test_untouched_proof_rejects_a_new_source_write_or_helper(self):
        field = dict(name="m_maxHealth", init=None)
        cls, sym = "dice::hfe::world::SupplyDepotTemplate", dict(address=0x81bb520)
        self.assertTrue(untouched_default(cls, sym, field, dict(prefix="", body="{}")))
        for definition in (dict(prefix=": m_maxHealth(0)", body="{}"),
                           dict(prefix="", body="{ initialize(); }"),
                           dict(prefix="", body="{ m_maxHealth = 0; }")):
            self.assertFalse(untouched_default(cls, sym, field, definition))

    def test_absent_constructor_stores_do_not_establish_a_default(self):
        cls, sym = "dice::hfe::world::SupplyDepotTemplate", dict(address=0x81bb520)
        fields = header_members("""class SupplyDepotTemplate {
    /* 452 */ float m_maxHealth;
};""")["SupplyDepotTemplate"]
        self.assertEqual(fields[0]["offset"], 0x1c4)
        for field in fields:
            field.update(file="fixture.h", line=1)
        definitions = [{"class": cls, "name": "SupplyDepotTemplate", "prefix": "", "body": "{}"}]
        rows = rows_for(cls, sym, [], fields, definitions)
        self.assertEqual(rows[0]["outcome"], "not established")
        self.assertIn("allocation and first-read", rows[0]["reason"])

    def test_decimal_offsets_and_static_storage(self):
        fields = header_members("""class XTemplate {
          /* 12 */ float reload;
          /* 42 */ bool _byte2A;
          static bool m_global;
        };""")["XTemplate"]
        self.assertEqual([(f["name"], f["offset"]) for f in fields], [("reload", 12), ("_byte2A", 42)])

    def test_attached_elf_offset_and_code_address(self):
        fields = header_members("""class XTemplate {
          // ELF +0x168 / PE +0x214. Factory initializes this word.
          Thing* m_value = 0;
          int m_other; // ELF 0x082a1234 is an accessor, not an offset.
        };""")["XTemplate"]
        self.assertEqual(fields[0]["offset"], 0x168)
        self.assertIsNone(fields[1]["offset"])

    def test_outer_literal_and_conditional_assignment(self):
        d = dict(prefix="XTemplate::XTemplate() : m_initial(2.0f)", body="""{
          m_value = 1.0f;
          if (input) { m_conditional = 3; }
          for (int i=0; i<4; ++i) { m_array[i] = 0; }
          m_tail = 4;
        }""")
        self.assertEqual(initializers(d, "m_value"), "1.0f")
        self.assertEqual(initializers(d, "m_initial"), "2.0f")
        self.assertIsNone(initializers(d, "m_conditional"))
        self.assertEqual(initializers(d, "m_tail"), "4")

    def test_vector_aggregate_and_literal_array_loop(self):
        definition = dict(prefix="XTemplate::XTemplate() : m_pos{1.0f, 2.0f, 3.0f}", body="""{
          static const float defaults[3] = { 0.5f, 1.0f, 0.12f };
          for (int i = 0; i < 3; ++i) m_values[i] = defaults[i];
        }""")
        self.assertEqual(initializers(definition, "m_pos.z"), "3.0f")
        self.assertEqual(initializers(definition, "m_values[2]"), "0.12f")
        self.assertIsNone(initializers(dict(definition, body=definition["body"].replace("for (", "if (flag) for (")), "m_values[2]"))
        self.assertIsNone(initializers(dict(definition, body=definition["body"] + "\n m_values[1] = 0;"), "m_values[2]"))

    def test_array_mapping_does_not_unroll_image_loops(self):
        field = dict(name="m_values", type="float", array="[21]", offset=0x88, init=None)
        events = [dict(kind="store", offset=0x90, width=4, indexed=False, loop=False),
                  dict(kind="store", offset=0x88, width=4, indexed=True, loop=True)]
        fields = array_stores([field], events)
        self.assertEqual([f["name"] for f in fields], ["m_values", "m_values[2]"])
        self.assertTrue(fields[0]["range_only"])

    def test_later_writes_do_not_reuse_an_earlier_default(self):
        for body in ("{ m_value = 1; if (input) m_value = 2; }",
                     "{ m_value = 1; m_value += 1; }",
                     "{ if (input) m_value = 2; }",
                     "{ m_value = 1; change(&m_value); }"):
            with self.subTest(body=body):
                definition = dict(prefix="XTemplate::XTemplate() : m_value(1)", body=body)
                self.assertIsNone(initializers(definition, "m_value"))
                field = dict(name="m_value", offset=16, type="int", array="", init="1", file="fixture.h", line=1)
                event = dict(kind="store", address=0x104, offset=16, width=4, value=1,
                             conditional=False, loop=False, indexed=False)
                rows = rows_for("XTemplate", {"address": 0x100}, [event], [field], [definition])
                self.assertEqual(rows[0]["outcome"], "not established")

    def test_object_initializer_is_not_an_integer(self):
        field = dict(name="m_value", offset=16, type="Distribution", array="", init="1", file="fixture.h", line=1)
        event = dict(kind="store", address=0x104, offset=16, width=4, value=1,
                     conditional=False, loop=False, indexed=False)
        rows = rows_for("XTemplate", {"address": 0x100}, [event], [field], [])
        self.assertEqual(rows[0]["outcome"], "not established")

    def test_empty_string_symbol_is_compared_semantically(self):
        field = dict(name="m_text", type="std::string", array="", offset=16, init=None, file="fixture.h", line=1)
        event = dict(kind="store", address=0x104, offset=16, width=4, value=0x900,
                     symbol_mangled="_ZNSs4_Rep20_S_empty_rep_storageE@@GLIBCPP_3.2+0xc",
                     symbol="std::string::_S_empty_rep_storage@@GLIBCPP_3.2+0xc", conditional=False, loop=False)
        for definition in (dict(prefix="XTemplate::XTemplate()", body="{}"),
                           dict(prefix='XTemplate::XTemplate() : m_text("")', body="{}"),
                           dict(prefix="XTemplate::XTemplate()", body='{ m_text = ""; }'),
                           dict(prefix="XTemplate::XTemplate()", body='{ m_text.assign(""); }')):
            for display in ("std::string::_S_empty_rep_storage@@GLIBCPP_3.2+0xc",
                            "std::basic_string<char, std::char_traits<char>, std::allocator<char> >::_Rep::_S_empty_rep_storage@@GLIBCPP_3.2+0xc"):
                for raw in ("_ZNSs20_S_empty_rep_storageE@@GLIBCPP_3.2+0xc",
                            "_ZNSs4_Rep20_S_empty_rep_storageE@@GLIBCPP_3.2+0xc"):
                    rows = rows_for("XTemplate", {"address": 0x100}, [dict(event, symbol=display, symbol_mangled=raw)], [field], [definition])
                    self.assertEqual(rows[0]["outcome"], "equal")
        # Display text alone cannot establish identity or the payload offset.
        for raw in ("", "_ZN5Other20_S_empty_rep_storageE+0xc",
                    "_ZNSs4_Rep20_S_empty_rep_storageE@@GLIBCPP_3.2+0x8"):
            rows = rows_for("XTemplate", {"address": 0x100}, [dict(event, symbol_mangled=raw)],
                            [field], [dict(prefix="XTemplate::XTemplate()", body="{}")])
            self.assertEqual(rows[0]["outcome"], "not established")
        for definition in (dict(prefix='XTemplate::XTemplate() : m_text("value")', body="{}"),
                           dict(prefix="XTemplate::XTemplate()", body='{ m_text = "value"; }'),
                           dict(prefix="XTemplate::XTemplate()", body='{ if (flag) m_text.assign(""); }'),
                           dict(prefix="XTemplate::XTemplate()", body="{ mutate(&m_text); }")):
            rows = rows_for("XTemplate", {"address": 0x100}, [event], [field], [definition])
            self.assertEqual(rows[0]["outcome"], "not established")

    def test_vptr_identity_does_not_use_display_text(self):
        event = dict(kind="store", address=0x104, offset=0, width=4, value=0x900,
                     symbol_mangled="_ZTV1X+0x8", symbol="unrelated display",
                     conditional=False, loop=False)
        row = rows_for("X", {"address": 0x100}, [event], [], [])[0]
        self.assertEqual(row["reason"], "ABI vptr; native compiler supplies its own table")
        row = rows_for("X", {"address": 0x100},
                       [dict(event, symbol_mangled="_ZTI1X", symbol="vtable for X")], [], [])[0]
        self.assertNotIn("ABI vptr", row["reason"])

    def test_empty_vector_requires_all_original_words_and_no_mutation(self):
        field = dict(vector_parent="m_values", vector_offset=16, init=None)
        definition = dict(prefix="XTemplate::XTemplate() : m_values()", body="{}")
        events = [dict(kind="store", offset=16 + 4*i, width=4, value=0) for i in range(3)]
        self.assertTrue(empty_vector_default(field, definition, events))
        self.assertFalse(empty_vector_default(field, definition, events[:2]))
        self.assertFalse(empty_vector_default(field, definition, events + [dict(kind="call", offset=16)]))
        self.assertFalse(empty_vector_default(field, dict(definition, body="{ m_values.push_back(1); }"), events))
        self.assertFalse(empty_vector_default(field, dict(definition, prefix=": m_values(1, 0)"), events))

    def test_in_class_string_literal_is_preserved(self):
        fields = header_members('class XTemplate {\n std::string m_text = "value";\n};')["XTemplate"]
        self.assertEqual(fields[0]["init"], '"value"')

    def test_namespaces_do_not_merge_same_named_classes(self):
        text = """namespace first { class KitTemplate {
          /* 8 */ int m_a;
        }; }
        namespace second { class KitTemplate {
          /* 12 */ int m_b;
        }; }"""
        fields = header_members(text, qualified=True)
        self.assertEqual(fields["first::KitTemplate"][0]["name"], "m_a")
        self.assertEqual(fields["second::KitTemplate"][0]["name"], "m_b")

    def test_dedicated_image_selection(self):
        raw = """{
#if !DEDICATED || defined(_WIN32)
        m_value = 2;
#else
        m_value = 1;
#endif
        }"""
        self.assertEqual(initializers(dict(body=raw, prefix=""), "m_value"), "1")
        self.assertIsNone(dedicated_source("#if UNKNOWN\nvalue\n#endif\n"))

    def test_earlier_store_does_not_compare_to_final_initializer(self):
        field = dict(name="m_value", offset=16, type="int", array="", init="3", file="fixture.h", line=1)
        event = dict(kind="store", address=0x104, offset=16, width=4, value=1,
                     conditional=False, loop=False, indexed=False)
        final = dict(event, address=0x108, value=3)
        rows = rows_for("XTemplate", {"address": 0x100}, [event, final], [field], [])
        self.assertEqual(rows[0]["outcome"], "not established")
        self.assertEqual(rows[1]["outcome"], "equal")


if __name__ == "__main__":
    unittest.main()
