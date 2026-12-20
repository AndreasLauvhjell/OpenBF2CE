"""[CHOSEN, not recovered] Conservative, read-only x86 PE function extents.

The Ghidra export incorrectly terminates callers of Memory's returning delete
wrapper. Walk instructions from the entry instead; imported sizes are acceptance
checks, never a source of reachable instructions. Unknown transfers abstain.
"""
from bisect import bisect_left
from dataclasses import dataclass
import re
import subprocess

LINE = re.compile(r'^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s+)+)\s*(\S.*)$')
# Only the fixed MSVC encodings requested by the extent contract. These may be
# holes, never executed instructions removed from the body.
ALIGNMENT = {bytes.fromhex(s) for s in (
    '90', 'cc', '8bff', '8d1b', '8d5b00', '8d9b00000000',
    '8d2424', '8d642400', '8da42400000000',
    '8d09', '8d4900', '8d8900000000')}
NORETURN_IMPORTS = {
    'ExitProcess', '_CxxThrowException', '?terminate@@YAXXZ', 'abort',
    '_exit', 'exit', '_amsg_exit',
    '?_Xran@_String_base@std@@QBEXXZ', '?_Xlen@_String_base@std@@QBEXXZ',
}


def decode(path, start, size):
    """Restart objdump at an actual flow target, avoiding preceding embedded data."""
    result = subprocess.run(['objdump', '-d', '-M', 'intel',
                             f'--start-address={start}', f'--stop-address={start + size}',
                             str(path)], capture_output=True, text=True, check=True)
    return {int(m[1], 16): (bytes.fromhex(m[2]), ' '.join(m[3].split()))
            for line in result.stdout.splitlines() if (m := LINE.match(line))}


def relative(raw, address):
    if len(raw) == 5 and raw[0] in (0xe8, 0xe9):
        offset = 1
    elif len(raw) == 2 and (raw[0] == 0xeb or 0x70 <= raw[0] <= 0x7f):
        offset = 1
    elif len(raw) == 6 and raw[0] == 0x0f and 0x80 <= raw[1] <= 0x8f:
        offset = 2
    else:
        return None
    return (address + len(raw) + int.from_bytes(raw[offset:], 'little', signed=True)) & 0xffffffff


def import_slot(raw):
    return int.from_bytes(raw[2:], 'little') if len(raw) == 6 and raw[:2] in (b'\xff\x15', b'\xff\x25') else None


def import_thunk(body):
    """Return the IAT slot only for a complete, terminal import jump body.

    The optional MSVC frame is PUSH EBP; MOV EBP,ESP; POP EBP. A CALL
    prefix, any other reachable instruction, table or hole is not a thunk.
    """
    items = sorted(body.instructions.items())
    raw = b''.join(ins[0] for _, ins in items)
    if body.tables or body.holes or body.ranges != [(body.entry, len(raw))]:
        return None
    if raw[:4] == bytes.fromhex('558bec5d'):
        raw = raw[4:]
    return import_slot(raw) if len(raw) == 6 and raw[:2] == b'\xff\x25' else None


@dataclass
class Body:
    entry: int
    instructions: dict
    ranges: list
    holes: list
    tables: list

    @property
    def size(self):
        return sum(n for _, n in self.ranges)


class Flow:
    def __init__(self, path, pe, entries, instructions=None, *, cleanup_facts=None):
        self.path, self.pe, self.entries = path, pe, set(entries)
        self.nonreturn_slots = {a for a, name in pe.imports.items()
                               if name.split('!')[-1] in NORETURN_IMPORTS}
        self.nonreturn_cache = {}
        self.cache = {}
        self.exported_ranges = entries if isinstance(entries, dict) else {}
        self.cleanup_cache = {}
        self.return_cleanup_cache = {}
        # Only freshly attested complete external callees may supply these facts.
        self.cleanup_facts = dict(cleanup_facts or {})
        self.decoded = ({a: (raw, instructions.texts[a]) for a, raw in instructions.items()}
                        if instructions is not None else None)
        self.decoded_addresses = sorted(self.decoded) if self.decoded is not None else []
        self.nonreturn_entries = set()
        for a in self.entries:
            offset = pe.off(a)
            if offset is None:
                continue
            code = pe.data[offset:offset + 10]
            if code.startswith(b'\x55\x8b\xec\x5d'):
                code = code[4:]
            if code[:2] == b'\xff\x25' and int.from_bytes(code[2:6], 'little') in self.nonreturn_slots:
                self.nonreturn_entries.add(a)

    def return_cleanup(self, target, depth=0):
        """Read uniform RET cleanup, following attested direct tail entries.

        This is a calling-convention fact about a complete callee, not a body
        equivalence. Unknown indirect tails, cycles and more than eight tail
        edges abstain. Indirect call-site targets are never guessed here.
        """
        key = target, depth
        if depth > 8:
            return None
        if target in self.cleanup_facts:
            return self.cleanup_facts[target]
        if key in self.return_cleanup_cache:
            return self.return_cleanup_cache[key]
        self.return_cleanup_cache[key] = None
        ranges = self.exported_ranges.get(target)
        if not ranges:
            return None
        budget = sum(n for _, n in ranges)
        if not 0 < budget <= 65536:
            return None
        try:
            body = self.body(target, budget)
        except ValueError:
            return None
        pops, returns = set(), []
        for pc, (raw, text) in body.instructions.items():
            # EH/stack-growth helpers use RET as an internal transfer after
            # moving the return cell. They do not have ordinary RET cleanup.
            if text in ('pop eax', 'pop edx', 'pop esp') or (
                    re.match(r'(?:mov|xchg|and|sub|add) esp, ', text) and
                    text != 'mov esp, ebp' and
                    not re.fullmatch(r'(?:sub|add) esp, 0x[0-9a-f]+', text)):
                return None
            if raw == b'\xc3':
                pops.add(0)
                returns.append(pc)
            elif len(raw) == 3 and raw[0] == 0xc2:
                pops.add(int.from_bytes(raw[1:], 'little'))
                returns.append(pc)
            elif text.startswith('ret'):
                return None
            elif text.startswith('jmp ') and relative(raw, pc) not in body.instructions:
                tail = relative(raw, pc)
                proof = self.return_cleanup(tail, depth + 1) if tail is not None else None
                if proof is None:
                    return None
                pops.add(proof[0])
                returns.extend(proof[1])
        if len(pops) != 1 or not returns:
            return None
        if not any(text.startswith('call ') for _, text in body.instructions.values()) and not any(
                text.startswith('jmp ') and relative(raw, pc) not in body.instructions
                for pc, (raw, text) in body.instructions.items()) and self.cleanup(target) is None:
            return None
        result = pops.pop(), sorted(set(returns))
        self.return_cleanup_cache[key] = result
        return result

    def cleanup(self, target):
        """Prove the caller-visible ESP adjustment from every ordinary return.

        Every RET must address the entry return cell, then pop the same argument
        bytes. An import/virtual tail or incomplete flow abstains. Exception
        propagation supplies no normal continuation or stack-slot evidence.
        """
        if target in self.cleanup_cache:
            return self.cleanup_cache[target]
        self.cleanup_cache[target] = None
        ranges = self.exported_ranges.get(target)
        if not ranges:
            return None
        budget = sum(n for _, n in ranges)
        if not 0 < budget <= 65536:
            return None
        try:
            body = self.body(target, budget)
        except ValueError:
            return None
        returns, pops = [], set()
        for a, (raw, text) in body.instructions.items():
            if text.startswith('ret'):
                if raw == b'\xc3':
                    pop = 0
                elif len(raw) == 3 and raw[0] == 0xc2:
                    pop = int.from_bytes(raw[1:], 'little')
                else:
                    return None
                returns.append(a)
                pops.add(pop)
            elif text.startswith('jmp '):
                branch = relative(raw, a)
                if branch not in body.instructions:
                    return None
        if len(pops) != 1 or not returns:
            return None
        # RET's immediate alone is insufficient for an unusual callee that
        # moves its return address. Prove the physical ESP at every return.
        states, work = {target: (0, None)}, [target]
        while work:
            a = work.pop()
            esp, ebp = states[a]
            raw, text = body.instructions[a]
            op = text.split()[0]
            if op.startswith('ret'):
                if esp != 0:
                    return None
                continue
            if raw in ALIGNMENT and raw != b'\xcc':
                pass
            elif op == 'push':
                esp = esp - 4 if esp is not None else None
            elif op == 'pop':
                esp = esp + 4 if esp is not None else None
                if text == 'pop esp':
                    esp = None
                elif text == 'pop ebp':
                    ebp = None
            elif text == 'mov ebp, esp':
                ebp = esp
            elif text == 'mov esp, ebp':
                esp = ebp
            elif op == 'leave':
                esp = ebp + 4 if ebp is not None else None
                ebp = None
            elif (m := re.fullmatch(r'(sub|add) esp, (0x[0-9a-f]+)', text)):
                if esp is not None:
                    esp += int(m[2], 16) * (-1 if m[1] == 'sub' else 1)
            elif op == 'call':
                callee = relative(raw, a)
                proof = self.cleanup(callee) if callee is not None else None
                esp = esp + proof[0] if proof is not None and esp is not None else None
            elif re.match(r'\w+ esp(?:,|$)', text) and op not in ('cmp', 'test'):
                esp = None
            elif re.match(r'\w+ ebp(?:,|$)', text) and op not in ('cmp', 'test'):
                ebp = None
            elif (op == 'xchg' and re.search(r'\besp\b', text)) or op in (
                    'pushal', 'popal', 'pushfd', 'popfd', 'pushf', 'popf', 'enter'):
                esp = None
            branch, nxt = relative(raw, a), a + len(raw)
            successors = ([branch] if op == 'jmp' else [branch, nxt] if op.startswith('j') else [nxt])
            for dest in successors:
                if dest not in body.instructions:
                    continue
                state = esp, ebp
                if dest in states:
                    old = states[dest]
                    state = tuple(x if x == y else None for x, y in zip(old, state))
                    if state == old:
                        continue
                states[dest] = state
                work.append(dest)
        result = (pops.pop(), sorted(returns))
        self.cleanup_cache[target] = result
        return result

    def nonreturn(self, entry):
        """Only straight-line wrappers ending in a proved non-returning import."""
        if entry in self.nonreturn_cache:
            return self.nonreturn_cache[entry]
        self.nonreturn_cache[entry] = False
        # Ordinary engine callees are not termination evidence. Only exact import
        # jump wrappers (optionally MSVC's empty EBP frame) are followed here.
        # _Xlen's local throw wrapper is established separately by its import.
        offset = self.pe.off(entry)
        if offset is None:
            return False
        code = self.pe.data[offset:offset + 16]
        if code.startswith(b'\x55\x8b\xec\x5d'):
            code = code[4:]
        if code[:2] == b'\xff\x25':
            result = int.from_bytes(code[2:6], 'little') in self.nonreturn_slots
            self.nonreturn_cache[entry] = result
            return result
        prefix = self.pe.data[offset:offset + 128]
        direct = any(prefix[i] == 0xe8 and
                     relative(prefix[i:i + 5], entry + i) in self.nonreturn_entries
                     for i in range(len(prefix) - 4))
        if not direct and not any(b'\xff\x15' + slot.to_bytes(4, 'little') in prefix
                                 for slot in self.nonreturn_slots):
            return False
        # Local STL throw helpers use constructor calls then CxxThrowException.
        # A conditional transfer or return before that call refuses this proof.
        ins = decode(self.path, entry, 128)
        address = entry
        for _ in range(24):
            if address not in ins:
                return False
            raw, text = ins[address]
            op = text.split()[0]
            slot = import_slot(raw)
            if slot in self.nonreturn_slots:
                self.nonreturn_cache[entry] = True
                return True
            if op == 'call' and relative(raw, address) in self.nonreturn_entries:
                self.nonreturn_cache[entry] = True
                return True
            if op.startswith(('j', 'ret', 'int')):
                return False
            address += len(raw)
        return False

    def body(self, entry, budget):
        """A bounded search fails closed; reaching the budget is never an extent."""
        key = entry, budget
        if key in self.cache:
            return self.cache[key]
        limit = entry + max(2 * budget, budget + 2048)
        decoded = ({a: self.decoded[a] for a in self.decoded_addresses[
                       bisect_left(self.decoded_addresses, entry):bisect_left(self.decoded_addresses, limit)]}
                   if self.decoded is not None else decode(self.path, entry, limit - entry))
        seen, work, tables, covered = {}, [entry], [], set()
        while work:
            address = work.pop()
            while address not in seen:
                if not entry <= address < limit:
                    raise ValueError('flow escaped search budget')
                if address not in decoded:
                    decoded.update(decode(self.path, address, min(512, limit - address)))
                if address not in decoded:
                    raise ValueError('incomplete flow disassembly')
                raw, text = decoded[address]
                offset = self.pe.off(address)
                if (offset is None or self.pe.section(address) != '.text' or
                        self.pe.data[offset:offset + len(raw)] != raw or
                        text.startswith(('<unknown>', '(bad)', '.'))):
                    raise ValueError('invalid flow instruction')
                # Refuse overlapping decodes, including a jump into an operand.
                if any(x in covered for x in range(address, address + len(raw))):
                    raise ValueError('overlapping flow instructions')
                seen[address] = raw, text
                covered.update(range(address, address + len(raw)))
                op = text.split()[0]
                nxt, target = address + len(raw), relative(raw, address)
                if op.startswith('ret'):
                    break
                if op in ('int3', 'ud2', 'hlt'):
                    break  # retain the terminal instruction; it is not a hole
                if op == 'call':
                    if import_slot(raw) in self.nonreturn_slots or (target is not None and self.nonreturn(target)):
                        break
                elif op == 'jmp':
                    if target is not None:
                        if target != entry and target in self.entries:
                            break  # established entry: tail call
                        if not entry <= target < limit:
                            # A search budget is not a function boundary. An
                            # unknown cold chunk could still belong to this
                            # body; only an established entry proves a tail.
                            raise ValueError('unproved external tail target')
                        address = target
                        continue
                    if import_slot(raw) in self.pe.imports:
                        break  # tail import
                    table = re.fullmatch(r'jmp dword ptr \[(?:4\*(e\w\w)|(e\w\w)\*4) \+ (0x[0-9a-f]+)\]', text)
                    if not table:
                        # A register/field indirect jump is a tail dispatch only
                        # when it is not the scaled form of an unknown switch.
                        if re.fullmatch(r'jmp (?:e[a-z]{2}|dword ptr \[e[a-z]{2}(?: [+-] 0x[0-9a-f]+)?\])', text):
                            break
                        raise ValueError('unbounded indirect jump')
                    register = table[1] or table[2]
                    previous = [t for a, (_, t) in sorted(seen.items()) if address - 64 <= a < address]
                    bounds = [int(m[1], 16) for t in previous
                              if (m := re.fullmatch(rf'cmp {register}, (0x[0-9a-f]+)', t))]
                    if not bounds or bounds[-1] > 255 or not any(t.startswith('ja ') for t in previous):
                        raise ValueError('unproved switch bound')
                    base, count = int(table[3], 16), bounds[-1] + 1
                    targets = [self.pe.dword(base + 4 * i) for i in range(count)]
                    if any(t is None or not entry <= t < limit or (t != entry and t in self.entries) for t in targets):
                        raise ValueError('invalid switch targets')
                    tables.append((base, targets))
                    work.extend(targets)
                    break
                elif op.startswith('j'):
                    if target is None or not entry <= target < limit or (target != entry and target in self.entries):
                        raise ValueError('unproved conditional target')
                    work.append(target)
                if nxt != entry and nxt in self.entries:
                    raise ValueError('fallthrough into another function')
                address = nxt
        ranges = []
        for address, (raw, _) in sorted(seen.items()):
            if ranges and ranges[-1][0] + ranges[-1][1] == address:
                start, length = ranges[-1]
                ranges[-1] = start, length + len(raw)
            else:
                ranges.append((address, len(raw)))
        holes = []
        for (a, n), (b, _) in zip(ranges, ranges[1:]):
            cursor = a + n
            start = cursor
            while cursor < b:
                candidates = decode(self.path, cursor, b - cursor)
                raw = candidates.get(cursor, (b'', ''))[0]
                if raw not in ALIGNMENT or cursor + len(raw) > b:
                    raise ValueError('non-alignment flow hole')
                cursor += len(raw)
            holes.append((start, b - start))
        body = Body(entry, seen, ranges, holes, tables)
        self.cache[key] = body
        return body
