"""Layout inference must be rejected when independent i386 evidence disagrees."""

import unittest
from pathlib import Path

from constructor_layouts import augment, derive, representation, SPECS
from constructor_defaults import header_members
from constructor_stores import parse_listing


def field(name, typ, offset=None, array=""):
    return dict(name=name, type=typ, offset=offset, array=array)


class AccessorImage:
    def instructions(self, address):
        return parse_listing("100: movl 0x4(%esp), %eax\n104: movl 0x10(%eax), %eax\n108: retl")


class ConstructorLayoutTest(unittest.TestCase):
    def test_portal_records_require_original_extent_and_accessors(self):
        root = Path(__file__).resolve().parents[2] / "Code/BF2/Scene/Object/WorldObjTemplPortal"
        blocks = {
            "PortalEvent": (("m_type", "m_passingObject", "m_portalObject", "m_portalId"),
                            (4, 8, 12, 16), 0x14),
            "PortalPassing": (("m_refCount", "m_coordinate", "m_sector", "m_callbacks"),
                              (4, 8, 0x14, 0x18), 0x24),
        }
        class Image:
            shift = 0
            width = "movl"
            receiver = "4(%esp)"
            def instructions(self, address):
                offset = {0x8325d30: 4, 0x8325d60: 0x10,
                          0x8328ca0: 4, 0x8328b10: 0x14}[address] + self.shift
                return parse_listing(f"100: movl {self.receiver}, %eax\n"
                    f"104: {self.width} 0x{offset:x}(%eax), %edx\n108: retl")
        for name, (names, offsets, extent) in blocks.items():
            cls = "dice::hfe::world::" + name
            fields = header_members((root / (name + ".h")).read_text(), all_records=True)[name]
            mapped, reports = augment({cls: fields}, Image())
            self.assertTrue(reports.get(cls, "").startswith("validated"), name)
            self.assertEqual([(f["name"], f["offset"]) for f in mapped[cls]],
                             list(zip(names, offsets)))
            # Each independent failure must refuse the whole block.
            for attr, value in (("shift", 4), ("width", "movb"), ("receiver", "8(%esp)")):
                image = Image()
                setattr(image, attr, value)
                mapped, reports = augment({cls: fields}, image)
                self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
                self.assertIn("accessor", reports[cls])
            self.assertIsNone(derive(fields[:-1], *SPECS[name], image=Image())[0])
            self.assertIsNone(derive(fields, 4, extent + 4, SPECS[name][2], Image())[0])
            for foreign in ("other::" + name, "dice::hfe::world::Other::" + name):
                mapped, reports = augment({foreign: fields}, Image())
                self.assertEqual(mapped[foreign], fields)
                self.assertNotIn(foreign, reports)
        self.assertEqual(representation("PortalEventType"), (4, 4))
        self.assertIsNone(representation("UnknownPortalEventType"))

    def test_culler_aggregate_anchor_requires_its_original_call_target(self):
        cls = "dice::hfe::world::BinTreeCuller"
        fields = [dict(field("m_queryFrustum", "Frustum"), offset=0x50)]
        class Image:
            target = 0x82b1b40
            receiver = "4(%esp)"
            def name(self, address, mangled=False):
                return None
            def instructions(self, address):
                self.asserted_address = address
                return parse_listing("100: movl " + self.receiver + ", %eax\n"
                    "104: addl $0x50, %eax\n108: movl %eax, (%esp)\n"
                    f"830467e: calll 0x{self.target:x}\n8304683: retl")
        image = Image()
        mapped, _ = augment({cls: fields}, image)
        self.assertEqual(mapped[cls], fields)
        self.assertEqual(image.asserted_address, 0x8304610)
        image.target = 0x1000
        mapped, _ = augment({cls: fields}, image)
        self.assertIsNone(mapped[cls][0]["offset"])
        image.target = 0x82b1b40
        image.receiver = "8(%esp)"
        mapped, _ = augment({cls: fields}, image)
        self.assertIsNone(mapped[cls][0]["offset"])

    def test_compact_culler_comments_require_the_exact_original_access(self):
        bodies = {
            0x831e6c0: "100: movl 4(%esp), %eax\n831e6d5: movl 0xd0(%eax), %edx\n831e718: movl %edx, 0x2c(%eax)\n831e71b: retl",
            0x8305b30: "100: movl 4(%esp), %eax\n8305b56: movl %edx, 0x240(%eax)\n8305b5c: retl",
        }
        class Image:
            def instructions(self, address):
                return parse_listing(bodies[address])
        cases = (("QuadTreeCuller", "m_queryFrustum", 0x2c),
                 ("QuadTreeCuller", "m_root", 0xd0),
                 ("BinTreeCuller", "m_directionOut", 0x240))
        for short, name, offset in cases:
            cls = "dice::hfe::world::" + short
            fields = [dict(field(name, "Thing*"), offset=offset)]
            mapped, _ = augment({cls: fields}, Image())
            self.assertEqual(mapped[cls][0]["offset"], offset)
            mapped, reports = augment({cls: [dict(fields[0], offset=offset+4)]}, Image())
            self.assertIsNone(mapped[cls][0]["offset"])
            self.assertIn("comment offset", reports[cls])
            # A similarly named foreign or nested class receives no new policy.
            for foreign in ("other::"+short, "dice::hfe::world::Other::"+short):
                mapped, reports = augment({foreign: fields}, Image())
                self.assertEqual(mapped[foreign], fields)
                self.assertNotIn(foreign, reports)
        cls = "dice::hfe::world::QuadTreeCuller"
        fields = [dict(field("m_queryFrustum", "Thing*"), offset=0x2c)]
        for wrong in ("831e718: movl %edx, 0x2c(%ecx)",
                      "831e718: movb %dl, 0x2c(%eax)",
                      "831e719: movl %edx, 0x2c(%eax)"):
            original = bodies[0x831e6c0]
            bodies[0x831e6c0] = original.replace("831e718: movl %edx, 0x2c(%eax)", wrong)
            mapped, _ = augment({cls: fields}, Image())
            self.assertIsNone(mapped[cls][0]["offset"])
            bodies[0x831e6c0] = original
        mapped, _ = augment({cls: [dict(field("unproved", "int"), offset=0x10)]}, Image())
        self.assertIsNone(mapped[cls][0]["offset"])

    def test_effect_depot_and_artillery_blocks_require_original_anchors(self):
        root = Path(__file__).resolve().parents[2] / "Code/BF2/Game/Objects"
        blocks = {
            "AirDraftEffectBundle": ("Fx/AirDraftEffectBundle.h", "m_material", 0x14c, "m_expiryFrame", 0x1b4),
            "WheelEffectBundle": ("Fx/WheelEffectBundle.h", "m_material", 0x144, "m_expiryFrame", 0x1a4),
            "SupplyDepot": ("Game/SupplyDepot.h", "m_depotTemplate", 0x138, "m_lastUpdate", 0x188),
            "ArtilleryHandler": ("Game/ArtilleryHandler.h", "m_fireAtTick", 0x1c, "m_fireDelayTicks", 0x28),
        }
        offsets = {0x81f4bb0: (0x14c,), 0x8215c00: (0x144,),
                   0x81baa60: (0x138,), 0x81ba670: (0x188,), 0x816dc00: (0x1c, 0x28)}
        class Image:
            wrong = False
            def instructions(self, address):
                shift = 4 if self.wrong else 0
                return parse_listing("100: movl 4(%esp), %eax\n" + "\n".join(
                    f"{0x104 + n*4:x}: movl 0x{off + shift:x}(%eax), %edx"
                    for n, off in enumerate(offsets[address])) + "\n110: retl")
        for name, (path, first, first_offset, last, last_offset) in blocks.items():
            cls = "dice::hfe::world::" + name
            fields = header_members((root / path).read_text(), all_records=True)[name]
            mapped, reports = augment({cls: fields}, Image())
            self.assertTrue(reports.get(cls, "").startswith("validated"), name)
            by_name = {f["name"]: f for f in mapped[cls]}
            self.assertEqual((by_name[first]["offset"], by_name[last]["offset"]),
                             (first_offset, last_offset))
            image = Image()
            image.wrong = True
            mapped, reports = augment({cls: fields}, image)
            self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
            self.assertIn("accessor", reports[cls])
            foreign = "dice::hfe::world::Other::" + name
            mapped, reports = augment({foreign: fields}, Image())
            self.assertEqual(mapped[foreign], fields)
            self.assertNotIn(foreign, reports)
            self.assertIsNone(derive(fields[:-1], *SPECS[name], image=Image())[0])
        # Only this attested one-pointer owner is mapped; arbitrary deleters
        # or unrelated smart-pointer types never inherit its original width.
        self.assertEqual(representation("std::unique_ptr<ObjectSoundNodeFixed>"), (4, 4))
        self.assertIsNone(representation("std::unique_ptr<ObjectSoundNodeFixed, OtherDeleter>"))
        self.assertIsNone(representation("std::unique_ptr<Other>"))

    def test_help_and_weapon_records_require_their_own_enclosing_offsets(self):
        records = {
            "HelpHudInfo": ("helpStringKey helpSoundKey altHelpStringKey altHelpSoundKey "
                "closeToHelpStringKeyNeutral closeToHelpStringKeyFriendly closeToHelpStringKeyEnemy "
                "closeToHelpSoundKeyNeutral closeToHelpSoundKeyFriendly closeToHelpSoundKeyEnemy "
                "lowArmorHelpStringKey lowArmorHelpSoundKey lowAmmoHelpStringKey lowAmmoHelpSoundKey").split(),
            "WeaponHudIcons": ("weaponIcon altWeaponIcon specialAbilityIcon selectIcon crosshairIcon "
                "altCrosshairIcon ammoBarFrontIcon ammoBarBackIcon clipIcon ammoIcon").split(),
        }
        class Image:
            wrong = False
            def instructions(self, address):
                offsets = {0x8226b10: (0x20, 0x34), 0x822f8f0: (0x60,),
                           0x8230740: (0x24,)}[address]
                shift = 4 if self.wrong else 0
                return parse_listing("100: movl 4(%esp), %eax\n" + "\n".join(
                    f"{0x104 + n*4:x}: movl 0x{off + shift:x}(%eax), %edx"
                    for n, off in enumerate(offsets)) + "\n110: retl")
        for name, names in records.items():
            cls = "dice::hfe::world::" + name
            fields = [field(n, "std::string") for n in names]
            image = Image()
            mapped, reports = augment({cls: fields}, image)
            self.assertTrue(reports.get(cls, "").startswith("validated"))
            self.assertEqual([f["offset"] for f in mapped[cls]], list(range(0, len(names)*4, 4)))
            image.wrong = True
            mapped, reports = augment({cls: fields}, image)
            self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
            self.assertIn("accessor", reports[cls])
            # A similarly named foreign record receives no layout evidence.
            for foreign in ("other::" + name, "dice::hfe::world::Other::" + name):
                mapped, reports = augment({foreign: fields}, Image())
                self.assertEqual(mapped[foreign], fields)
                self.assertNotIn(foreign, reports)
            self.assertIsNone(derive(fields[:-1], 0, len(names)*4)[0])

    def test_camera_presentation_block_includes_the_owned_vector(self):
        cls = "dice::hfe::world::Camera"
        fields = [field("_words2B4", "unsigned int", 0x2b4, "[3]"),
                  field("_byte2C0", "bool", 0x2c0),
                  field("m_speedShakeTime", "float", 0x2c4),
                  field("m_speedShakeRoll", "float", 0x2c8),
                  field("m_unresolved2CC", "int", 0x2cc),
                  field("m_closeVehicles", "std::vector<IObject*>", 0x2d0),
                  field("_vector2DC", "std::vector<unsigned int>", 0x2dc),
                  field("_words2E8", "unsigned int", 0x2e8, "[2]"),
                  field("_word2F0", "unsigned int", 0x2f0),
                  field("m_updateCameraRecoil", "bool", 0x2f4)]
        class Image:
            def instructions(self, address):
                offset = 0x2dc if address == 0x81dfc00 else 0x2f4
                mnemonic = "movl" if address == 0x81dfc00 else "movzbl"
                return parse_listing(f"100: movl 0x4(%esp), %eax\n104: {mnemonic} 0x{offset:x}(%eax), %eax\n108: retl")
        mapped, reports = augment({cls: fields}, Image())
        self.assertEqual([f["offset"] for f in mapped[cls]], [f["offset"] for f in fields])
        self.assertTrue(reports[cls].startswith("validated"))
        broken = [dict(f, type="unsigned char", array="[16]")
                  if f["name"] == "_vector2DC" else f for f in fields]
        mapped, reports = augment({cls: broken}, Image())
        self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
        self.assertIn("disagrees", reports[cls])

    def test_vehicle_input_tail_has_two_bytes_and_a_complete_input_record(self):
        cls = "dice::hfe::world::PlayerControlObject"
        fields = [field("m_isDucking", "bool", 0x290), field("m_unresolved291", "unsigned char", 0x291),
                  field("m_ammoStatus", "int", 0x294), field("m_driveWheelFirst", "WeakPtr<Thing>", 0x298),
                  field("m_driveWheelSecond", "WeakPtr<Thing>", 0x29c), field("m_unmannedInputTick", "unsigned int", 0x2a0),
                  field("m_unmannedInput", "io::PlayerInput", 0x2a4), field("m_giveUnmannedInput", "bool", 0x3b8),
                  field("_byte3B9", "bool", 0x3b9), field("m_firstGhost", "bool", 0x3ba), field("_pad3BB", "char", 0x3bb)]
        class Image:
            def name(self, address, mangled=False):
                return ""
            def instructions(self, address):
                if address == 0x8181210:
                    return parse_listing("100: movl 0x4(%esp), %eax\n104: movzbl 0x290(%eax), %eax\n108: retl")
                return parse_listing("100: movl 0x4(%esp), %eax\n104: movb %dl, 0x3b8(%eax)\n108: retl")
        mapped, reports = augment({cls: fields}, Image())
        self.assertEqual([f["offset"] for f in mapped[cls]], [f["offset"] for f in fields])
        self.assertTrue(reports[cls].startswith("validated"))
        broken = [dict(f, type="float") if f["name"] == "m_isDucking" else f for f in fields]
        mapped, reports = augment({cls: broken}, Image())
        self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
        self.assertIn("disagrees", reports[cls])

    def test_thrown_layout_requires_the_separate_reload_tick(self):
        cls = "dice::hfe::world::ThrownFireComp"
        fields = [field("m_refCount", "int", 0x128), field("m_fireStrength", "float", 0x12c),
                  field("m_pullbackStartedAtTick", "unsigned int", 0x130),
                  field("m_launchDelayStartedAtTick", "unsigned int", 0x134),
                  field("m_reloadStartedAtTick", "unsigned int", 0x138),
                  field("m_requestingFire", "bool", 0x13c), field("m_reloading", "bool", 0x13d),
                  field("m_thrownProjectileOrigin", "Mat4", 0x140),
                  field("m_fireCompleteAtTick", "unsigned int", 0x180),
                  field("m_pendingFireStop", "bool", 0x184), field("m_thrownTemplate", "Thing*", 0x188)]
        class Image:
            def name(self, address, mangled=False):
                return ""
            def instructions(self, address):
                return parse_listing("100: movl 0x4(%esp), %eax\n104: movl $7, 0x138(%eax)\n108: movb $1, 0x13d(%eax)\n10c: retl")
        mapped, reports = augment({cls: fields}, Image())
        self.assertEqual([f["offset"] for f in mapped[cls]], [f["offset"] for f in fields])
        self.assertTrue(reports[cls].startswith("validated"))
        mapped, reports = augment({cls: fields[:4] + fields[5:]}, Image())
        self.assertTrue(all(f["offset"] is None for f in mapped[cls]))
        self.assertIn("disagrees", reports[cls])

    def test_ragdoll_registry_follows_an_untouched_word(self):
        fields = [field("criteria", "float", 0x7c), field("unaccessed", "unsigned int", 0x80),
                  field("instances", "std::map<Thing*, bool>", 0x84),
                  field("indexes", "int", 0x90, "[128]")]
        self.assertIsNotNone(derive(fields, 0x7c, 0x290)[0])
        self.assertIsNone(derive(fields[:1] + fields[2:], 0x7c, 0x290)[0])

    def test_i386_alignment_and_stl_widths(self):
        fields = [field("flag", "bool", 8), field("text", "std::string"),
                  field("value", "float", 16), field("items", "std::vector<float>")]
        derived, _ = derive(fields, 8, 32, [(0x100, "value", 4)], AccessorImage())
        self.assertEqual([f["offset"] for f in derived], [8, 12, 16, 20])
        self.assertEqual(representation("std::map<int, Thing*>"), (12, 4))
        self.assertEqual(representation("Thing*", "[5]"), (20, 4))
        self.assertEqual(representation("const std::vector<Thing>&"), (4, 4))
        self.assertEqual(representation("std::vector<bool>"), (20, 4))

    def test_disagreement_rejects_whole_block(self):
        for fields, start, extent in (([field("x", "int", 12)], 8, 12),
                                     ([field("x", "Unknown")], 8, 12),
                                     ([field("x", "int")], 8, 16)):
            self.assertIsNone(derive(fields, start, extent)[0])

    def test_accessor_disagreement_rejects_augmented_offsets(self):
        derived, why = derive([field("x", "int")], 8, 12, [(0x100, "x", 4)], AccessorImage())
        self.assertIsNone(derived)
        self.assertIn("accessor", why)

    def test_record_accessor_requires_the_explicit_enclosing_offset(self):
        fields = [field("value", "int")]
        mapped, _ = derive(fields, 0, 4, [(0x100, "value", 4, 0x10)], AccessorImage())
        self.assertEqual(mapped[0]["offset"], 0)
        for adjustment in (0, 0xc, 0x14):
            mapped, why = derive(fields, 0, 4, [(0x100, "value", 4, adjustment)], AccessorImage())
            self.assertIsNone(mapped)
            self.assertIn("accessor", why)

    def test_a_byte_bitfield_precedes_an_independent_bool_byte(self):
        fields = [dict(field("sleep", "unsigned char", 0x9c), bit_width=1),
                  field("transparent", "bool", 0x9d), field("pad", "unsigned char", array="[2]")]
        derived, _ = derive(fields, 0x9c, 0xa0)
        self.assertEqual([f["offset"] for f in derived], [0x9c, 0x9d, 0x9e])
        fields[1] = dict(field("other", "unsigned char"), bit_width=2)
        self.assertIsNone(derive(fields, 0x9c, 0xa0)[0])


if __name__ == "__main__":
    unittest.main()
