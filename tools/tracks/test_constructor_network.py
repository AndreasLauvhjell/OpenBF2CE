"""Replication discovery keeps record aliases, unknown calls and partial coverage visible."""

import unittest

from constructor_network import coverage, method_rows
from constructor_stores import extract, parse_listing


class Image:
    def name(self, address, mangled=False): return ""


class ConstructorNetworkTest(unittest.TestCase):
    def test_argument_receiver_is_distinct_from_this_and_foreign_registers(self):
        body = parse_listing("""100: movl 4(%esp), %ebx
104: movl 8(%esp), %esi
108: movl 0x10(%esi), %eax
10c: movl 0x10(%edi), %eax
110: movl 0x10(%ebx), %eax
114: movl %esi, (%esp)
118: calll 0x200
11c: retl""")
        events = extract(body, include_reads=True, receiver_arguments={8: "Object"})
        external = [e for e in events if "receiver_class" in e]
        self.assertEqual([(e["kind"], e["address"], e["receiver_class"]) for e in external],
                         [("load", 0x108, "Object"), ("receiver call", 0x118, "Object")])
        for args in ({4: "Object"}, {6: "Object"}):
            with self.assertRaises(ValueError): extract(body, receiver_arguments=args)
        with self.assertRaises(ValueError): extract(body, argument_word=1, receiver_arguments={8: "Object"})

    def test_record_pointer_is_not_mistaken_for_live_object_storage(self):
        body = parse_listing("""100: movl 4(%esp), %ebx
104: movl 0x44(%ebx), %esi
108: movl 0x14(%esi), %eax
10c: movl 0x54(%ebx), %edi
110: movl 0x14(%edi), %eax
114: calll *0x20(%eax)
118: retl""")
        symbol = dict(address=0x100, demangled="dice::hfe::TargetObjectNetworkable::getNetUpdate(dice::hfe::io::BitStream&)")
        rows = method_rows(symbol, body, Image(), "Object", [], {0x14: {"definition"}})
        self.assertTrue(all(r["stage"] == "getNetUpdate" for r in rows))
        loads = [r for r in rows if r["kind"] == "object load"]
        self.assertEqual([(r["read_or_call"], r["member"]) for r in loads], [("0x00000108", "definition")])
        self.assertEqual(loads[0]["constructor_coverage"], "not established")
        self.assertEqual([r["read_or_call"] for r in rows if r["kind"] == "record pointer load"], ["0x0000010c"])
        self.assertEqual([(r["read_or_call"], r["offset"]) for r in rows if r["kind"] == "record payload load"],
                         [("0x00000110", "0x14")])
        self.assertEqual([r["read_or_call"] for r in rows if r["kind"] == "call boundary"], ["0x00000114"])

    def test_coverage_requires_all_variants_and_the_complete_width(self):
        store = dict(kind="store", offset=0x10, width=4, address=0x108, conditional=False)
        full = [(0x100, [store])]
        self.assertTrue(coverage(full, 0x10, 4)[0].startswith("all constructor"))
        for chains, width in ((full + [(0x200, [])], 4), (full, 8),
                              ([(0x100, [dict(store, conditional=True)])], 4)):
            self.assertEqual(coverage(chains, 0x10, width)[0], "covering constructor store not established")
        self.assertEqual(coverage(full, None, 4)[0], "not established")

    def test_self_networked_state_does_not_treat_offset_44_as_an_object_binding(self):
        body = parse_listing("100: movl 4(%esp), %ebx\n104: movl 0x44(%ebx), %esi\n108: movl 0x10(%esi), %eax\n10c: retl")
        cls = "dice::hfe::world::ScoreManager"
        symbol = dict(address=0x100, demangled=cls + "::getNetUpdate(dice::hfe::io::BitStream&)")
        rows = method_rows(symbol, body, Image(), cls, [], {0x44: {"death"}})
        self.assertTrue(all(r["networkable"] == cls for r in rows))
        self.assertEqual([(r["read_or_call"], r["member"]) for r in rows if r["kind"] == "object load"],
                         [("0x00000104", "death")])


if __name__ == "__main__": unittest.main()
