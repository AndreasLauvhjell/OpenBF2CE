#!/usr/bin/env python3
"""[CHOSEN, not recovered] Prove direct calls on the incoming x86 receiver.

Only the entry basic block is interpreted. Branches, unknown stack effects,
escaped stack addresses and unmodelled writes lose evidence, never invent it.
Instruction operands come from the read-only Ghidra exports under out/.
"""
import collections
import re

import console_bindings as c

THIS = "incoming receiver"


def trace(ins, elf=False, cleanup=None):
    """Return (instruction, callee) receiver calls and primary table stores.

    Linux uses the first stack argument, MSVC ECX. This deliberately does not
    handle hidden structure returns, adjusted subobjects or control-flow joins.
    Stack arguments are tracked independently of the saved-register stack.
    """
    regs = {"ESP": 0}
    mem = {4: THIS} if elf else {}
    if not elf:
        regs["ECX"] = THIS
    calls, stores = [], []
    cleanup = cleanup or {}

    def address(op):
        m = re.fullmatch(r"(?:dword ptr )?\[(E[A-Z]{2})(?: ([+-]) (0x[0-9a-fA-F]+))?\]", op)
        if not m:
            return None
        base = regs.get(m[1])
        delta = int(m[3], 16) * (-1 if m[2] == "-" else 1) if m[3] else 0
        if isinstance(base, int):
            return base + delta
        return THIS if base == THIS and delta == 0 else None

    def value(op):
        if op in c.REGS:
            return regs.get(op)
        a = address(op)
        return mem.get(a) if isinstance(a, int) else c.number(op)

    def assign(dst, val, site):
        if dst in c.REGS:
            regs[dst] = val
        elif dst in ("AL", "AH", "BL", "BH", "CL", "CH", "DL", "DH"):
            regs.pop("E" + dst[0] + "X", None)
        else:
            a = address(dst)
            if isinstance(a, int):
                mem[a] = val
            elif a == THIS and isinstance(val, int):
                stores.append((site, val))

    for i in ins:
        mn, op = i.mnemonic, i.ops
        if mn.startswith("J") or mn.startswith("LOOP") or mn in ("RET", "LEAVE"):
            break
        if mn == "MOV" and len(op) == 2:
            assign(op[0], value(op[1]), i.address)
        elif mn == "LEA" and len(op) == 2:
            a = address(op[1])
            # A pointer to a local may let a later call overwrite alias spills.
            if isinstance(a, int):
                mem.clear()
            assign(op[0], a, i.address)
        elif mn == "PUSH" and len(op) == 1:
            v, sp = value(op[0]), regs.get("ESP")
            if isinstance(sp, int):
                regs["ESP"] = sp - 4
                mem[sp - 4] = v
        elif mn == "POP" and len(op) == 1:
            sp = regs.get("ESP")
            assign(op[0], mem.get(sp), i.address)
            regs["ESP"] = sp + 4 if isinstance(sp, int) else None
        elif mn in ("ADD", "SUB") and len(op) == 2:
            v, delta = value(op[0]), c.number(op[1])
            assign(op[0], v + delta * (-1 if mn == "SUB" else 1)
                   if isinstance(v, int) and delta is not None else None, i.address)
        elif mn == "CALL":
            target = c.number(op[0]) if op else None
            receiver = mem.get(regs.get("ESP")) if elf else regs.get("ECX")
            if receiver == THIS and target is not None:
                calls.append((i.address, target))
            for r in ("EAX", "ECX", "EDX"):
                regs.pop(r, None)
            # Callees may reuse argument words and stack below the return
            # address. Do not preserve a spill without a proved stack extent.
            mem.clear()
            # An unresolved MSVC calling convention cannot preserve stack depth.
            pop = 0 if elf else cleanup.get(target)
            sp = regs.get("ESP")
            regs["ESP"] = sp + pop if isinstance(sp, int) and pop is not None else None
        elif mn not in ("CMP", "TEST", "NOP"):
            # MUL, string instructions, ENTER and other implicit writes are
            # deliberately outside this reader's vocabulary.
            break
    return calls, stores


def returns(funcs):
    result = {}
    for a, ins in funcs.items():
        sites = {i.address for i in ins}
        if any(i.mnemonic == "JMP" and (not i.ops or c.number(i.ops[0]) not in sites) for i in ins):
            continue  # Tail-call cleanup has not been proved.
        pops = {0 if not i.ops else c.number(i.ops[0]) for i in ins if i.mnemonic == "RET"}
        if len(pops) == 1 and None not in pops:
            result[a] = next(iter(pops))
    return result


def read(path, elf=False):
    funcs = c.instructions(path)
    cleanup = returns(funcs)
    calls, installs, order, direct = {}, {}, {}, {}
    for a, ins in funcs.items():
        edges, stores = trace(ins, elf, cleanup)
        calls[a] = {target for _, target in edges}
        tables = {table for _, table in stores}
        if len(tables) == 1:
            installs[a] = next(iter(tables))
        order[a] = (edges, stores)
        sites = {i.address for i in ins}
        direct[a] = {c.number(i.ops[0]) for i in ins if i.ops and
                     (i.mnemonic == "CALL" or (i.mnemonic == "JMP" and c.number(i.ops[0]) not in sites))
                     and c.number(i.ops[0]) is not None}
    return calls, installs, order, cleanup, direct


def reverse(calls):
    result = collections.defaultdict(set)
    for caller, targets in calls.items():
        for target in targets:
            result[target].add(caller)
    return result
