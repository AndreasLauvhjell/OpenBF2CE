#!/usr/bin/env python3
"""[CHOSEN, not recovered] Derive address-only library-result facts from ia-32 ELF.

The committed table contains operation classes and addresses, never disassembly
text. It establishes call identity, function membership and the first instruction
that reads the returned x87 register; it is not an arithmetic equivalence proof.
"""
from bisect import bisect_right
import re

from server_arithmetic_remaining import scan

FIELDS = ("image", "call_address", "function_address", "function_end", "library_function",
          "first_address", "first_operation")


def first_consumers(body, call):
    """Follow control flow until each path first reads, discards or returns ST0.

    Stack loads can precede the first read. Unknown stack instructions fail
    closed; a note cannot use them to justify an immediate store.
    """
    positions = {address: index for index, (address, _, _) in enumerate(body)}
    index = positions[call]
    if body[index][1].startswith("jmp"):
        return {(call, "tail-return")}
    pending = [(index + 1, (True,) + (False,) * 7)]
    visited, result = set(), set()
    while pending:
        index, stack = pending.pop()
        if (index, stack) in visited:
            continue
        visited.add((index, stack))
        if index >= len(body):
            result.add((call, "unresolved"))
            continue
        address, op, operands = body[index]
        if op.startswith("ret"):
            result.add((address, "return" if stack[0] else "unresolved"))
            continue
        if op.startswith("call"):
            result.add((address, "unresolved-call"))
            continue
        if op.startswith("j"):
            target = re.match(r"(?:0x)?([0-9a-fA-F]+)\b", operands)
            if target and int(target[1], 16) in positions:
                pending.append((positions[int(target[1], 16)], stack))
            else:
                result.add((address, "unresolved-branch"))
            if op.startswith("jmp"):
                continue
        elif op.startswith("f") and op not in ("fnstsw", "fstsw", "fnstcw", "fstcw", "fldcw", "fwait", "fnop"):
            registers = [int(n or 0) for n in re.findall(r"%st(?:\((\d)\))?", operands)]
            if op.startswith("fld") or op.startswith("fild"):
                if registers and stack[registers[0]]:
                    result.add((address, op))
                    continue
                stack = (False,) + stack[:7]
            elif op == "fxch":
                other = registers[0] if registers else 1
                if stack[0] or stack[other]:
                    result.add((address, op))
                    continue
                swapped = list(stack)
                swapped[0], swapped[other] = swapped[other], swapped[0]
                stack = tuple(swapped)
            else:
                reads = {0, *registers}
                if not registers and op in ("faddp", "fsubp", "fsubrp", "fmulp", "fdivp", "fdivrp",
                                             "fcompp", "fucompp", "fyl2x", "fyl2xp1", "fpatan", "fscale"):
                    reads.add(1)
                if any(stack[n] for n in reads):
                    result.add((address, op))
                    continue
                # Only these operations can occur without touching the tracked
                # value. Anything else remains an explicit unresolved fact.
                if op.startswith(("fst", "fist")):
                    if registers:
                        changed = list(stack)
                        changed[registers[-1]] = stack[0]
                        stack = tuple(changed)
                    if "p" in op:
                        stack = stack[1:] + (False,)
                elif op.startswith(("fadd", "fsub", "fmul", "fdiv", "fcom", "fucom")):
                    pops = 2 if op.endswith("pp") else 1 if op.endswith(("p", "pi")) else 0
                    stack = stack[pops:] + (False,) * pops
                elif op not in ("fabs", "fchs", "fsqrt", "ftst"):
                    result.add((address, "unresolved"))
                    continue
        pending.append((index + 1, stack))
    return result or {(call, "unresolved")}


def derive(image, binary, inventory):
    bodies, _ = scan(binary)
    starts = sorted(bodies)
    rows = []
    for entry in inventory:
        if entry["image"] != image:
            continue
        call = int(entry["call_address"], 16)
        start = starts[bisect_right(starts, call) - 1]
        _, extent, _, body = bodies[start]
        instruction = next((item for item in body if item[0] == call), None)
        if not instruction or not instruction[1].startswith(("call", "jmp")):
            raise ValueError(f"{image} {call:08X}: not a call in a function")
        # objdump supplies the PLT target identity. Keep only the known library
        # operation class in the derived data, not the symbol or operand text.
        target = re.search(r"<([^<>]+)@plt>", instruction[2])
        if not target or target[1] != entry["library_function"]:
            raise ValueError(f"{image} {call:08X}: library call identity differs")
        expected = int(entry.get("enclosing_function_address") or entry["caller_address"], 16)
        if start != expected:
            raise ValueError(f"{image} {call:08X}: enclosing function differs")
        expected_name = entry.get("enclosing_function") or entry.get("caller")
        if expected_name and expected_name not in bodies[start][2]:
            raise ValueError(f"{image} {call:08X}: enclosing function symbol differs")
        for first, operation in sorted(first_consumers(body, call)):
            rows.append(dict(image=image, call_address=f"0x{call:08X}", function_address=f"0x{start:08X}",
                             function_end=f"0x{start + extent:08X}", library_function=entry["library_function"],
                             first_address=f"0x{first:08X}", first_operation=operation))
    return rows
