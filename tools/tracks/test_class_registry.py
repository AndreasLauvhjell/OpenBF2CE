"""Synthetic registry chains; registry spelling never supplies a C++ name."""
import unittest

import class_registry as r
import name_map as n
import class_tables as ct


class Registry(unittest.TestCase):
    def test_unknown_string_constructor_cannot_reuse_an_old_registration_name(self):
        class Image:
            def cstr(self, address, limit): return "fixture.item" if address == 100 else None
        def i(mn, *ops): return r.c.Insn(1, mn, ops)
        body = [i("LEA", "EAX", "[EBP + -0x24]"), i("MOV", "dword ptr [ESP]", "EAX"),
                i("MOV", "dword ptr [ESP + 0x4]", "0x64"), i("CALL", "0x1e"),
                i("LEA", "EAX", "[EBP + -0x24]"), i("MOV", "dword ptr [ESP]", "EAX"),
                i("MOV", "dword ptr [ESP + 0x4]", "0xc8"), i("CALL", "0x1e"),
                i("MOV", "dword ptr [EBP + -0x28]", "0x2a"),
                i("MOV", "dword ptr [EBP + -0x20]", "0x14")]
        self.assertFalse(r.registrations(Image(), {10: body, 20: []}, {30}, elf=True))

    def test_allocator_must_return_the_import_result_without_extra_effects(self):
        class Image:
            imports = {100: "Memory.dll!?bf_malloc@memory@fixture"}
        def i(mn, *ops): return r.c.Insn(1, mn, ops)
        body = [i("PUSH", "EBP"), i("MOV", "EBP", "ESP"), i("MOV", "EAX", "[0x200]"),
                i("MOV", "ECX", "dword ptr [EBP + 0x8]"), i("PUSH", "EAX"), i("PUSH", "ECX"),
                i("CALL", "dword ptr [0x64]"), i("ADD", "ESP", "0x8"), i("POP", "EBP"), i("RET")]
        self.assertEqual(r.pe_allocators(Image(), {10: body}), {10})
        body[7] = i("INC", "EAX")
        self.assertFalse(r.pe_allocators(Image(), {10: body}))

    def test_constructor_receiver_must_come_from_fresh_allocation(self):
        def i(mn, *ops): return r.c.Insn(1, mn, ops)
        body = [i("CALL", "0xa"), i("TEST", "EAX", "EAX"), i("POP", "ECX"),
                i("JZ", "0x100"), i("MOV", "ECX", "EAX"), i("CALL", "0x14")]
        self.assertEqual(r.constructor_calls(body, {10}), {20})
        self.assertFalse(r.constructor_calls(body, {99}))
        body[-2] = i("MOV", "ECX", "ESI")
        self.assertFalse(r.constructor_calls(body, {10}))
        body = [i("CALL", "0xa"), i("MOV", "dword ptr [ESP]", "EAX"),
                i("MOV", "EBX", "EAX"), i("CALL", "0x14")]
        self.assertEqual(r.constructor_calls(body, {10}, elf=True), {20})

    def test_factory_class_comes_from_symbol_only(self):
        self.assertEqual(r.factory_class("F::ClassFactory<A::B>::create(unsigned int, IBase*)"), "A::B")
        self.assertEqual(r.factory_class("F::A::create(unsigned int, IBase*)"), "F::A")
        self.assertFalse(r.factory_class("F::A::notCreate()"))

    def test_chain_requires_constructor_symbol_and_its_actual_table(self):
        fs = {10: [r.c.Insn(10, "CALL", ("0x14",))], 20: []}
        names = {10: "F::ClassFactory<A::B>::create(unsigned int, IBase*)", 20: "A::B::B()"}
        regs = [(42, "digest", 1, 10)]
        self.assertEqual(r.chains(regs, fs, {20: 100}, names, {100: "A::B"})[42, "digest"],
                         {(1, 10, 20, 100, "A::B")})
        self.assertFalse(r.chains(regs, fs, {20: 100}, names, {100: "Another"}))
        names[20] = "A::Other::Other()"
        self.assertFalse(r.chains(regs, fs, {20: 100}, names, {100: "A::B"}))

    def test_registry_anchor_survives_withheld_function_seeds_but_checks_layout(self):
        registry = [dict(image=n.CLIENT, table="0x100", elf_table="0x200", **{"class": "A"})]
        windows = {n.CLIENT: [(256, [10, 11], {30})]}
        linux = {"A": [(512, [(100, "A::a()", "function"), (101, "A::b()", "function")])]}
        matcher = ct.Matcher(windows, linux, {}, registry=registry)
        self.assertEqual({(p.address, p.elf) for p in matcher.pairs({})}, {(10, 100), (11, 101)})
        known = n.resolve([n.Pair(n.CLIENT, 10, 999, "ledger", "fixture")])[0]
        self.assertFalse(matcher.pairs(known))
        matcher = ct.Matcher({n.CLIENT: [(256, [10], {30})]}, linux, {}, registry=registry)
        self.assertFalse(matcher.pairs({}))

    def test_registry_tiny_leaf_filter_is_name_independent(self):
        registry = [dict(image=n.CLIENT, table="0x100", elf_table="0x200", **{"class": "A"})]
        windows = {n.CLIENT: [(256, [10, 11], {30})]}
        linux = {"A": [(512, [(100, "A::a()", "function"), (101, "A::b()", "function")])]}
        matcher = ct.Matcher(windows, linux, {}, registry=registry, registry_only=True,
                             sizes={(n.CLIENT, 10): 4, (n.CLIENT, 11): 32}, minimum=16)
        known = n.resolve([n.Pair(n.CLIENT, 10, 999, "ledger", "folded fixture")])[0]
        self.assertEqual({(p.address, p.elf) for p in matcher.pairs(known)}, {(11, 101)})
        matcher.minimum = 0
        self.assertFalse(matcher.pairs(known))


if __name__ == "__main__":
    unittest.main()
