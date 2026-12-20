"""[CHOSEN, not recovered] Strict compiler-variant-twin evidence.

Only dedicated /GS instrumentation, EBP frames, the corresponding stack cells,
and fixed alignment instructions may disappear. No instruction idiom, register
renaming, field displacement, scalar immediate or block reordering is equivalent.
"""
from bisect import bisect_left
from dataclasses import dataclass
import re
import struct

import pe_flow


@dataclass(frozen=True)
class Protection:
    cookie: int
    check: int


def protection(pe):
    """Read IMAGE_LOAD_CONFIG32.SecurityCookie and attest the VC7.1 check body."""
    header = struct.unpack_from('<I', pe.data, 0x3c)[0]
    rva = struct.unpack_from('<I', pe.data, header + 24 + 96 + 10 * 8)[0]
    offset = pe.off(pe.base + rva) if rva else None
    if offset is None or struct.unpack_from('<I', pe.data, offset)[0] < 64:
        raise ValueError('missing security cookie load configuration')
    cookie = struct.unpack_from('<I', pe.data, offset + 60)[0]
    pattern = b'\x3b\x0d' + struct.pack('<I', cookie) + b'\x75\x01\xc3\xe9'
    matches = [i for i in range(len(pe.data)) if pe.data.startswith(pattern, i)]
    if len(matches) != 1:
        raise ValueError('ambiguous security cookie check')
    # Map raw offset back to VA; no guessed helper address.
    check = next((va + matches[0] - raw for _, va, _, raw, size in pe.sections
                  if raw <= matches[0] < raw + size), None)
    if check is None or pe.section(check) != '.text':
        raise ValueError('security cookie check outside text')
    return Protection(cookie, check)


def strip(body, security=None):
    ins = sorted(body.instructions.items())
    remove = {a for a, (raw, _) in ins if raw in pe_flow.ALIGNMENT and raw != b'\xcc'}
    framed = [t for _, (_, t) in ins[:2]] == ['push ebp', 'mov ebp, esp']
    if framed:
        remove.update(a for a, _ in ins[:2])
        for i, (a, (_, text)) in enumerate(ins):
            if text in ('pop ebp', 'leave'):
                if i + 1 >= len(ins) or not ins[i + 1][1][1].startswith(('ret', 'jmp ')):
                    raise ValueError('non-epilogue EBP restore')
                remove.add(a)
            if text == 'mov esp, ebp':
                if i + 1 >= len(ins) or ins[i + 1][1][1] != 'pop ebp':
                    raise ValueError('non-epilogue frame reset')
                remove.add(a)
    cookie_slot = None
    if security:
        loads = [i for i, (_, (raw, _)) in enumerate(ins)
                 if raw == b'\xa1' + struct.pack('<I', security.cookie)]
        if loads:
            if len(loads) != 1 or loads[0] > 6 or not framed:
                raise ValueError('unsupported cookie prologue')
            i = loads[0]
            store = None
            for j in range(i + 1, min(i + 10, len(ins))):
                text = ins[j][1][1]
                if re.fullmatch(r'mov dword ptr \[ebp - 0x4\], eax', text):
                    store = j
                    break
                if 'eax' in text or text.startswith(('call', 'j')):
                    break
            if store is None:
                raise ValueError('unproved cookie store')
            remove.update((ins[i][0], ins[store][0]))
            cookie_slot = -8  # entry ESP-4 saved EBP, then the cookie cell
            checks = []
            for j, (a, (raw, _)) in enumerate(ins):
                if raw[:1] == b'\xe8' and pe_flow.relative(raw, a) == security.check:
                    k = j - 1
                    while k >= 0 and j - k <= 8 and (
                            ins[k][1][1].split()[0] in ('pop', 'mov', 'lea', 'xor', 'add', 'sub', 'fld', 'fild', 'fstp') and
                            not re.search(r'\b(?:ecx|cx|cl|ch)\b', ins[k][1][1])):
                        k -= 1
                    if k < 0 or ins[k][1][1] != 'mov ecx, dword ptr [ebp - 0x4]':
                        raise ValueError('unproved cookie check load')
                    tail = []
                    for _, (_, t) in ins[j + 1:j + 9]:
                        tail.append(t)
                        if t.startswith('ret'):
                            break
                    if not tail or not tail[-1].startswith('ret') or any(
                            not (t.startswith('pop ') or t == 'mov esp, ebp' or
                                 re.fullmatch(r'add esp, 0x[0-9a-f]+', t) or t == 'leave')
                            for t in tail[:-1]):
                        raise ValueError('cookie check is not in return epilogue')
                    checks.append(a)
                    remove.update((a, ins[k][0]))
            if not checks:
                raise ValueError('missing cookie check')
            references = [a for a, (_, t) in ins if '[ebp - 0x4]' in t and a not in remove]
            if references:
                raise ValueError('cookie slot used by body')
            for a, (_, t) in ins[:6]:
                if t == 'sub esp, 0x4':
                    remove.add(a)  # the entire allocation was the cookie cell
    return remove, framed, cookie_slot


def expression_add(value, n):
    return (value[0] + n, value[1]) if value is not None else None


def normalized(pe, body, security=None, cleanup=None):
    remove, framed, cookie = strip(body, security)
    ordered = sorted(body.instructions)
    kept = [a for a in ordered if a not in remove]
    indices = {a: i for i, a in enumerate(kept)}
    call_ids = {a: i for i, a in enumerate(a for a in kept if body.instructions[a][1].startswith('call '))}
    allocation = next((a for a in ordered[:6]
                       if body.instructions[a][1].startswith('sub esp, ')), None)
    allocation_size = (int(body.instructions[allocation][1].split()[-1], 16)
                       if allocation is not None else None)
    # Symbolic call cleanup is retained, with the same variable for every paired
    # call. It may not justify a stack slot whose absolute cell is unknown.
    states, work = {body.entry: ((0, ()), None)}, [body.entry]
    tokens, slots, cleanup_proofs = {}, [], []

    def cell(value):
        if value is None:
            raise ValueError('unknown stack cell')
        n, variables = value
        if variables:
            # EBP-relative references still have a known entry-relative cell.
            raise ValueError('stack slot after unknown call cleanup')
        if framed and n <= -4:
            if n == -4:
                raise ValueError('body accesses saved frame pointer')
            n += 4
        if cookie is not None and value[0] <= cookie:
            if value[0] == cookie:
                raise ValueError('body accesses cookie')
            n += 4
        return n

    while work:
        a = work.pop()
        esp, ebp = states[a]
        raw, text = body.instructions[a]
        op = text.split()[0]
        text = re.sub(r'\s*<[^>]*>', '', text)
        if a not in remove:
            def stack(m):
                base, rest = m[1], m[2]
                value = esp if base == 'esp' else ebp
                if value is None:
                    raise ValueError('unestablished frame pointer')
                displacement = re.search(r' ([+-]) (0x[0-9a-f]+)$', rest)
                n = int(displacement[2], 16) * (1 if displacement[1] == '+' else -1) if displacement else 0
                index = rest[:displacement.start()] if displacement else rest
                physical = expression_add(value, n)
                canonical = cell(physical)
                slots.append((a, m[0], canonical, index))
                return f'[stack{canonical:+d}{index}]'
            text = re.sub(r'\[(esp|ebp)([^\]]*)\]', stack, text)
            target = pe_flow.relative(raw, a)
            slot = pe_flow.import_slot(raw)
            if target is not None:
                if op == 'call' or (op == 'jmp' and target not in body.instructions):
                    text = (op, 'direct', target)
                else:
                    while target in remove:
                        target += len(body.instructions[target][0])
                    if target not in indices:
                        raise ValueError('unmapped normalized branch')
                    text = (op, 'internal', indices[target])
            elif slot in pe.imports:
                module, name = pe.imports[slot].split('!', 1)
                text = (op, 'import', module.lower() + '!' + name)
            else:
                # Relocations remain explicit address operands. Only a genuine
                # HIGHLOW word can hide an image-specific absolute address.
                i = bisect_left(pe.relocations, a)
                while i < len(pe.relocations) and pe.relocations[i] < a + len(raw):
                    reloc = pe.relocations[i]
                    if reloc + 4 > a + len(raw):
                        raise ValueError('partial instruction relocation')
                    value = int.from_bytes(raw[reloc - a:reloc - a + 4], 'little')
                    text, count = re.subn(rf'\b0x{value:x}\b', 'relocation', text)
                    if not count:
                        raise ValueError('unmapped relocation operand')
                    i += 1
                if re.fullmatch(r'(sub|add) esp, 0x[0-9a-f]+', text):
                    amount = int(text.split()[-1], 16)
                    # /GS adds exactly one local cell. EBP itself is removed by
                    # its own PUSH/POP, not from the local allocation.
                    if cookie is not None and (a == allocation or
                            (op == 'add' and amount == allocation_size and
                             all(body.instructions[x][1].startswith(('pop ', 'ret', 'jmp '))
                                 for x in ordered[ordered.index(a) + 1:]))):
                        amount -= 4
                    text = f'{op} esp, {amount:#x}'
                if re.search(r'\bebp\b', text):
                    raise ValueError('frame pointer escapes stack addressing')
                if re.search(r'\besp\b', text) and not re.fullmatch(r'(sub|add) esp, 0x[0-9a-f]+', text):
                    raise ValueError('stack pointer escapes proved slot addressing')
            tokens[a] = text
        if raw in pe_flow.ALIGNMENT and raw != b'\xcc':
            pass
        elif op == 'push':
            esp = expression_add(esp, -4)
        elif op == 'pop':
            esp = expression_add(esp, 4)
        elif text == 'mov ebp, esp' or body.instructions[a][1] == 'mov ebp, esp':
            ebp = esp
        elif body.instructions[a][1] == 'mov esp, ebp':
            if ebp is None:
                raise ValueError('unknown frame reset')
            esp = ebp
        elif op == 'leave':
            if ebp is None:
                raise ValueError('unknown frame leave')
            esp = expression_add(ebp, 4)
        elif (m := re.fullmatch(r'(sub|add) esp, (0x[0-9a-f]+)', body.instructions[a][1])):
            esp = expression_add(esp, int(m[2], 16) * (-1 if m[1] == 'sub' else 1))
        elif op == 'call' and a not in remove and esp is not None:
            target = pe_flow.relative(raw, a)
            proof = cleanup(target) if cleanup and target is not None else None
            if proof is not None:
                pop, returns = proof
                esp = expression_add(esp, pop)
                cleanup_proofs.append((a, target, pop, returns))
            else:
                esp = esp[0], esp[1] + (call_ids[a],)
        elif (re.match(r'\w+ esp(?:,|$)', body.instructions[a][1]) and op not in ('cmp', 'test')) or (
                op == 'xchg' and re.search(r'\besp\b', body.instructions[a][1])) or op in (
                'pushal', 'popal', 'pushfd', 'popfd', 'pushf', 'popf', 'enter'):
            raise ValueError('unsupported stack mutation')
        target = pe_flow.relative(raw, a)
        successors = []
        nxt = a + len(raw)
        if op.startswith('ret'):
            pass
        elif op == 'jmp':
            if target in body.instructions:
                successors.append(target)
        elif op.startswith('j'):
            successors.extend((target, nxt))
        elif nxt in body.instructions:
            successors.append(nxt)
        for dest in successors:
            state = esp, ebp
            if dest in states:
                if states[dest] != state:
                    old_esp, old_ebp = states[dest]
                    if old_ebp != ebp:
                        raise ValueError('inconsistent frame pointer at join')
                    # Lose ESP knowledge instead of inventing callee cleanup.
                    # EBP-relative slots still have exact entry-relative cells;
                    # any subsequent ESP-relative access must abstain.
                    merged = (None, ebp)
                    if states[dest] != merged:
                        states[dest] = merged
                        work.append(dest)
            else:
                states[dest] = state
                work.append(dest)
    if set(tokens) != set(kept):
        raise ValueError('normalizer did not visit complete flow')
    return [tokens[a] for a in kept], (slots, cleanup_proofs)


def compare(client_pe, dedicated_pe, client_body, dedicated_body, twins, security, cleanups=(None, None),
            target_check=None):
    """Return a reason plus per-instruction slot witnesses; an empty reason accepts."""
    try:
        left, ls = normalized(client_pe, client_body, cleanup=cleanups[0])
        right, rs = normalized(dedicated_pe, dedicated_body, security, cleanup=cleanups[1])
        if len(left) != len(right):
            return 'different normalized instruction count', ()
        for a, b in zip(left, right):
            if isinstance(a, tuple) and len(a) == 3 and a[1] == 'direct':
                if not isinstance(b, tuple) or b[:2] != a[:2]:
                    return 'unproved paired direct callee', ()
                if target_check:
                    target_check(a[2], b[2])
                elif twins.get(a[2]) != b[2]:
                    return 'unproved paired direct callee', ()
            elif a != b:
                return 'different normalized instruction or operand', ()
        return '', (ls, rs)
    except ValueError as error:
        return str(error), ()
