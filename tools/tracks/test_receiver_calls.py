"""Synthetic x86 receiver traces; no retail literals."""
import unittest

import console_bindings as c
import receiver_calls as r


def ins(*rows):
    return [c.Insn(n + 1, mn, tuple(ops.split(";")) if ops else ())
            for n, (mn, ops) in enumerate(rows)]


class ReceiverCalls(unittest.TestCase):
    def test_msvc_saved_receiver_and_call_clobbers(self):
        body = ins(("MOV", "ESI;ECX"), ("CALL", "0x10"), ("CALL", "0x20"),
                   ("MOV", "ECX;ESI"), ("CALL", "0x30"))
        self.assertEqual(r.trace(body)[0], [(2, 16), (5, 48)])

    def test_field_object_and_adjusted_receiver_are_not_this(self):
        for source in ("dword ptr [ECX + 0x4]", "dword ptr [0x1234]"):
            self.assertFalse(r.trace(ins(("MOV", "ECX;" + source), ("CALL", "0x10")))[0])
        self.assertFalse(r.trace(ins(("ADD", "ECX;0x4"), ("CALL", "0x10")))[0])

    def test_elf_frame_stack_arguments_and_cleanup(self):
        body = ins(("PUSH", "EBP"), ("MOV", "EBP;ESP"), ("SUB", "ESP;0x8"),
                   ("MOV", "EBX;dword ptr [EBP + 0x8]"), ("MOV", "dword ptr [ESP];EBX"),
                   ("CALL", "0x10"), ("CALL", "0x20"))
        self.assertEqual(r.trace(body, elf=True)[0], [(6, 16)])
        body[4] = c.Insn(5, "MOV", ("dword ptr [ESP]", "0x0"))
        self.assertFalse(r.trace(body, elf=True)[0])

    def test_branches_unmodelled_writes_and_partial_registers_lose_evidence(self):
        for mn, ops in (("JZ", "0x20"), ("MUL", "ESI"), ("MOV", "CL;0x0")):
            self.assertFalse(r.trace(ins((mn, ops), ("CALL", "0x10")))[0])

    def test_spill_escape_and_unknown_cleanup(self):
        body = ins(("PUSH", "ECX"), ("CALL", "0x10"), ("POP", "ECX"), ("CALL", "0x20"))
        self.assertEqual(r.trace(body)[0], [(2, 16)])
        self.assertEqual(r.trace(body, cleanup={16: 0})[0], [(2, 16)])
        body = ins(("PUSH", "ECX"), ("LEA", "EAX;[ESP]"), ("POP", "ECX"), ("CALL", "0x10"))
        self.assertFalse(r.trace(body)[0])

    def test_store_order_and_tail_cleanup(self):
        body = ins(("MOV", "ESI;ECX"), ("CALL", "0x10"),
                   ("MOV", "dword ptr [ESI];0x1000"), ("RET", "0x4"))
        self.assertEqual(r.trace(body), ([(2, 16)], [(3, 4096)]))
        self.assertEqual(r.returns({1: body}), {1: 4})
        self.assertFalse(r.returns({1: ins(("RET", ""), ("JMP", "0x1000"))}))


if __name__ == "__main__":
    unittest.main()
