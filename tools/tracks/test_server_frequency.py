"""[CHOSEN, not recovered] Direct caller scheduling tests."""
import unittest
import server_frequency as frequency


class ServerFrequencyTests(unittest.TestCase):
    def test_direct_callers_exclude_indirect_calls_and_offsets(self):
        names, incoming = frequency.callers("""00001000 <update()>:
 1000: calll 0x2000 <sample()>
 1005: calll *0x20(%eax)
00002000 <sample()>:
 2000: retl
""")
        self.assertEqual(incoming, {0x2000: {0x1000}})
        self.assertEqual(names[0x2000], "sample()")

    def test_tail_calls_include_only_other_function_entries(self):
        _, incoming = frequency.callers("""00001000 <update()>:
 1000: jmp 0x1008 <update()+8>
 1002: jmpl *0x20(%eax)
 1004: jmp 0x2000 <sample()>
00002000 <sample()>:
 2000: retl
""")
        self.assertEqual(incoming, {0x2000: {0x1000}})

    def test_schedule_preserves_existing_verdict_and_exposes_unknown_dispatch(self):
        rows = [dict(priority="10", verdict="not yet compared", elf_address="0x2000", function="sample()"),
                dict(priority="10", verdict="corrected", elf_address="0x3000", function="done()", server_order="7"),
                dict(priority="10", verdict="not yet compared", elf_address="0x4000", function="virtual()")]
        ordered = frequency.schedule(rows, {0x1000: "PhysicsNode::updatePhysics(float)"}, {0x2000: {0x1000}})
        self.assertEqual([item[2] for item in ordered], [0x2000, 0x4000])
        self.assertEqual(rows[1]["server_order"], "7")
        self.assertEqual([rows[0]["server_order"], rows[2]["server_order"]], ["8", "9"])
        self.assertIn("indirect", rows[2]["server_frequency"])
        self.assertIn("1000", rows[0]["elf_callers"])


if __name__ == "__main__":
    unittest.main()
