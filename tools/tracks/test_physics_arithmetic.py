"""[CHOSEN, not recovered] Verify selection boundaries without original images."""
import unittest
import tempfile
from pathlib import Path
from unittest.mock import patch
import physics_arithmetic as inventory


class SelectionTests(unittest.TestCase):
    def test_malformed_triage_row_does_not_truncate_table(self):
        with tempfile.TemporaryDirectory() as directory:
            table=Path(directory)/"triage.csv"
            selection=Path(directory)/"selection.csv"
            selection.write_text("elf_address,size\n0x1000,4\n")
            for row in ("body,0x1000,unquoted,comma\n", "body,0x1000\n"):
                with self.subTest(row=row):
                    text="function,elf_address,note\n"+row
                    table.write_text(text)
                    with patch.object(inventory.subprocess,"check_output",return_value=""):
                        with self.assertRaisesRegex(ValueError,"row does not match the CSV header"):
                            inventory.triage_table("unused",table,selection)
                    self.assertEqual(table.read_text(),text)

    def classify(self, *ops):
        return inventory.triage([(0x1000 + i, *op.split(" ", 1))
                                 if " " in op else (0x1000 + i, op, "")
                                 for i, op in enumerate(ops)])[0]

    def test_triage_float_store_then_reload_is_isolated(self):
        self.assertEqual(self.classify("flds (%eax)", "fmuls (%edx)", "fstps (%ecx)",
                                       "flds (%ecx)", "fldz", "fucompi %st(1), %st",
                                       "fstp %st(0)", "retl"), "a")

    def test_triage_nonpop_store_keeps_live_result(self):
        self.assertEqual(self.classify("flds (%eax)", "fmuls (%edx)", "fsts (%ecx)",
                                       "fadds (%ebx)", "fstps (%ecx)", "retl"), "b")

    def test_triage_live_comparison_return_and_library_argument(self):
        for tail in [("fldz", "fucompi %st(1), %st"), ("retl",),
                     ("calll 0x2000 <sqrtf@plt>",), ("fstpl (%esp)",)]:
            with self.subTest(tail=tail):
                self.assertEqual(self.classify("flds (%eax)", "fmuls (%edx)", *tail), "b")

    def test_triage_arithmetic_in_a_lower_stack_register(self):
        self.assertEqual(self.classify("flds (%eax)", "flds (%ebx)",
                                       "fmul %st, %st(1)", "fxch %st(1)",
                                       "fadds (%edx)", "retl"), "b")

    def test_triage_implicit_comparison_and_arithmetic_operands(self):
        self.assertEqual(self.classify("flds (%eax)", "fmuls (%edx)", "fldz",
                                       "fucompp", "retl"), "b")
        self.assertEqual(self.classify("flds (%eax)", "flds (%edx)", "fmuls (%ebx)",
                                       "fadd %st(1)", "fstps (%eax)", "retl"), "b")

    def test_triage_atan_result_survives_its_pop(self):
        self.assertEqual(self.classify("flds (%eax)", "fld1", "fpatan",
                                       "fadds (%edx)", "fstps (%ecx)", "retl"), "b")

    def test_triage_checks_both_sides_of_a_branch(self):
        self.assertEqual(self.classify("flds (%eax)", "je 0x1004", "fmuls (%edx)",
                                       "fstps (%eax)", "fmuls (%edx)", "retl"), "b")

    def test_triage_unknown_effects_are_not_proofs(self):
        for ops in [("fcmovb %st(1), %st",), ("fstps (%eax)",),
                    ("jmp *%eax",), ("flds (%eax)", "je 0x1000")]:
            with self.subTest(ops=ops): self.assertEqual(self.classify(*ops), "b")

    def test_instruction_families_and_single_operation(self):
        result = inventory.counts("fadd fadds faddl faddp fisubl fsubrp fdivrs fmull fsqrt fpatan fsin fcos frndint fistpl fistpll cvttss2si cvtsi2ssl cvtsd2ss fsts fcom movss addss".split())
        self.assertEqual(list(result.values()), [8, 5, 2, 3, 1, 0, 0])
        self.assertEqual(sum(inventory.counts(["fsubs"]).values()), 1)

    def test_compare_select_and_sign_only_functions_are_candidates(self):
        self.assertEqual(inventory.counts(["fucompi", "fcmovbe", "ftst"])["x87_compare_select"], 3)
        self.assertEqual(inventory.counts(["fabs", "fchs"])["x87_sign"], 2)
        self.assertEqual(inventory.counts(["ucomiss", "comisd"])["sse_scalar_compare"], 2)

    def test_per_tick_and_quantisation_groups(self):
        for name in ("SoldierPhysicsNode::updatePositionalDragAdvanced", "PhysicsNode::getDragMod",
                     "PointPhysicsNode::addPositionalSpeed", "Mat4::rotMult", "setRotateAboutLine"):
            self.assertEqual(inventory.priority("dice::hfe::" + name + "()", "Code/BF2/Math/Mat4.cpp"), 1)
        self.assertEqual(inventory.priority("read()", "Code/BF2/Game/Objects/Networkables/SoldierNetworkable.cpp"), 11)
        for file in ("Math/Mat4", "Math/Vec3", "Math/TriangleToAABBIntersection", "Animation/BoneAnimation/RagDoll",
                     "Game/Objects/Game/Ladder", "Game/Objects/WindAffector",
                     "Game/Objects/Base/SimpleObject", "Game/Objects/Base/Bundle",
                     "Game/Objects/Networkables/SimpleObjectNetworkable"):
            self.assertTrue(inventory.in_scope("Code/BF2/" + file + ".cpp"))
        self.assertTrue(inventory.in_scope("Code/BF2/Math/LocalBoundingBox.h"))

    def test_elf_ranges_and_zero_count_are_retained(self):
        symbols = "00001000 g F .text 00000004 body\n00001004 g F .text 00000002 next\n"
        asm = "00001000 <body>:\n 1000: d8 c1 fadd %st(1), %st\n 1002: d9 18 fstps (%eax)\n00001004 <next>:\n 1004: d9 18 fstps (%eax)\n"
        ledger = [dict(image="bf2", address=f"0x{address:x}", symbol=name,
                       file="Code/BF2/Physics/PhysicsNode.cpp")
                  for address, name in [(0x1000,"body"),(0x1004,"next")]]
        with patch.object(inventory.subprocess,"check_output",side_effect=[symbols,asm]):
            result = inventory.inventory("unused",ledger)
        self.assertEqual([row["candidate"] for row in result], [1,0])
        self.assertEqual([row["size"] for row in result], [4,2])
        self.assertEqual(result[0]["x87_arithmetic"],1)

    def test_missing_elf_symbol_does_not_borrow_ledger_size(self):
        ledger = [dict(image="bf2",address="0x1000",symbol="missing",size="99",
                       file="Code/BF2/Physics/PhysicsNode.cpp")]
        with patch.object(inventory.subprocess,"check_output",side_effect=["",""]):
            with self.assertRaisesRegex(ValueError,"ELF function size"):
                inventory.inventory("unused",ledger)

    def test_movement_scope_excludes_weapon_and_visual_namesakes(self):
        self.assertTrue(inventory.in_scope("Code/BF2/Physics/GeomUtil.cpp"))
        self.assertTrue(inventory.in_scope("Code/BF2/Game/Objects/Game/Engine.cpp"))
        self.assertTrue(inventory.in_scope("Code/BF2/Game/Objects/Game/GrapplingHookRope.cpp"))
        self.assertTrue(inventory.in_scope("Code/BF2/Game/Objects/TemplateLeaves.h"))
        self.assertTrue(inventory.in_scope("Code/BF2/Game/Objects/Base/SimpleObjectTemplate.cpp"))
        self.assertFalse(inventory.in_scope("Code/BF2/Game/Objects/Fx/WheelEffectBundle.cpp"))
        self.assertFalse(inventory.in_scope("Code/BF2/Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.cpp"))

    def test_parameter_namespaces_do_not_change_movement_priority(self):
        self.assertEqual(inventory.priority("dice::hfe::world::PhysicsNode::addRotationalSpeed(dice::hfe::Vec3 const&)",
                                            "Code/BF2/Physics/PhysicsNode.cpp"),2)


if __name__ == "__main__":
    unittest.main()
