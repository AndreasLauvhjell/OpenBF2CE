"""Exact MSVC x86 compiler-emission rules over private Ghidra instructions.

No Ghidra Catch/Unwind name, address neighbourhood or short-body heuristic is
evidence. Returns address -> evidence; source/library precedence belongs to the
ledger. Runtime callbacks and user atexit registrations outside the initializer
tables are deliberately excluded.
"""
import collections
import re


def bodies(instructions):
    out = collections.defaultdict(list)
    for row in instructions:
        out[int(row['entry'], 16)].append(row)
    for rows in out.values():
        rows.sort(key=lambda r: int(r['address'], 16))
    return out


def imported(pe, by_entry, text, functions):
    """Resolve an actual IAT instruction or a pure import jump, never a wrapper."""
    m = re.fullmatch(r'(?:CALL|JMP) dword ptr \[(0x[0-9a-f]+)\]', text)
    if m:
        return pe.imports.get(int(m[1], 16), '')
    m = re.fullmatch(r'(?:CALL|JMP) (0x[0-9a-f]+)', text)
    if not m:
        return ''
    a = int(m[1], 16)
    rows = by_entry.get(a, [])
    core = [r['instruction'] for r in rows if r['instruction'] not in
            ('PUSH EBP', 'MOV EBP,ESP', 'POP EBP', 'NOP')]
    if len(core) == 1 and core[0].startswith('JMP dword ptr '):
        return imported(pe, {}, core[0], {})
    f = functions.get(a, {})
    if f.get('name') in ('initterm', '_initterm', '_atexit', 'atexit', '__onexit'):
        return 'crt!' + f['name']
    return ''


def pushed_constants(rows, index, limit=6):
    """Nearest straight-line pushes only; unknown pushes retain their stack slot."""
    stack = []
    for row in rows[max(0, index - limit):index]:
        text = row['instruction']
        if re.match(r'(?:CALL|J\w*|RET)\b', text):
            stack = []
            continue
        if text.startswith('PUSH '):
            m = re.fullmatch(r'PUSH (0x[0-9a-f]+)', text)
            stack.insert(0, int(m[1], 16) if m else None)
        elif re.fullmatch(r'MOV dword ptr \[ESP(?: \+ 0x[0-9a-f]+)?\],0x[0-9a-f]+', text):
            m = re.fullmatch(r'MOV dword ptr \[ESP(?: \+ (0x[0-9a-f]+))?\],(0x[0-9a-f]+)', text)
            slot = int(m[1] or '0', 16) // 4
            if slot > 8:
                stack = []
                continue
            stack += [None] * max(0, slot + 1 - len(stack))
            stack[slot] = int(m[2], 16)
        elif re.search(r'\bESP\b', text):
            # Do not read through stack adjustments, pops or slot stores.
            stack = []
    return stack


def classify(pe, functions, instructions, incoming):
    by = bodies(instructions)
    out, initializers = {}, {}
    for a, rows in by.items():
        for i, row in enumerate(rows):
            name = imported(pe, by, row['instruction'], functions).split('!')[-1]
            if name not in ('initterm', '_initterm'):
                continue
            stack = pushed_constants(rows, i)
            if len(stack) < 2 or None in stack[:2]:
                continue
            lo, hi = stack[:2]
            if (not 0 <= hi - lo <= 65536 or (hi - lo) % 4 or
                    pe.section(lo) not in ('.rdata', '.data') or
                    (hi > lo and pe.section(hi - 1) != pe.section(lo))):
                continue
            values = [(slot, pe.dword(slot)) for slot in range(lo, hi, 4)]
            if any(value and value not in by for _, value in values):
                continue
            for slot, value in values:
                if value:
                    initializers[value] = 'crt-initializer:slot 0x%08X; bounds 0x%08X..0x%08X; call %s' % (
                        slot, lo, hi, row['address'])
    for a, evidence in sorted(initializers.items()):
        if a in functions:
            out[a] = evidence
        for i, row in enumerate(by[a]):
            name = imported(pe, by, row['instruction'], functions).split('!')[-1]
            if name not in ('atexit', '_atexit', '__onexit'):
                continue
            stack = pushed_constants(by[a], i)
            if not stack or stack[0] not in functions:
                continue
            callback = stack[0]
            out.setdefault(callback, 'crt-exit-callback:initializer 0x%08X; slot %s; constant argument 0x%08X; registration %s' % (
                a, evidence.split('slot ')[1].split(';')[0], callback, row['address']))

    # FuncInfo must be loaded by an actual jump to __CxxFrameHandler. Validate
    # every unwind-map state and record its action pointer's exact data slot.
    actions = collections.defaultdict(set)
    for a, rows in by.items():
        if len(rows) != 2:
            continue
        m = re.fullmatch(r'MOV EAX,(0x[0-9a-f]+)', rows[0]['instruction'])
        if not m or not imported(pe, by, rows[1]['instruction'], functions).endswith('!__CxxFrameHandler'):
            continue
        info = int(m[1], 16)
        if pe.section(info) not in ('.rdata', '.data') or pe.dword(info) not in (0x19930520, 0x19930521, 0x19930522):
            continue
        count, table = pe.dword(info + 4), pe.dword(info + 8)
        if count is None or count > 4096 or not count or pe.section(table) not in ('.rdata', '.data'):
            continue
        entries = [(pe.dword(table + 8 * i), pe.dword(table + 8 * i + 4)) for i in range(count)]
        if any(state != 0xffffffff and (state is None or state >= i) for i, (state, _) in enumerate(entries)):
            continue
        for i, (_, action) in enumerate(entries):
            if action in functions:
                actions[action].add(table + 8 * i + 4)
    refs = collections.defaultdict(set)
    for r in incoming:
        refs[int(r['entry'], 16)].add(int(r['address'], 16))
    # Include every aligned data word and every relocated operand, even where
    # Ghidra has not created a reference. A second use vetoes EH-only status.
    slots = set(pe.relocations)
    for name, (va, size, _, _) in pe.extents.items():
        if name in ('.data', '.rdata'):
            slots.update(range(va, va + size - 3, 4))
    for slot in slots:
        target = pe.dword(slot)
        if target in actions:
            refs[target].add(slot)
    for a, allowed in sorted(actions.items()):
        if refs[a] and refs[a] <= allowed:
            out.setdefault(a, 'eh-unwind-only:action slots ' + '|'.join('0x%08X' % x for x in sorted(allowed)) +
                           '; no other code/data references')

    for a, rows in by.items():
        text = [r['instruction'] for r in rows]
        # Exactly the MSVC scalar wrapper, optionally with a frame pointer.
        # The dtor call precedes the flag test, only flag bit 0 controls delete,
        # the skip branch lands on returning this, and ret pops that flag word.
        core = [t for t in text if t not in ('PUSH EBP', 'MOV EBP,ESP', 'POP EBP')]
        # Some classes restore their own table before a shared base dtor call.
        table_store = re.fullmatch(r'MOV dword ptr \[ESI\],(0x[0-9a-f]+)', core[2]) if len(core) > 2 else None
        if table_store and pe.section(int(table_store[1], 16)) in ('.rdata', '.data'):
            core = core[:2] + core[3:]
        if len(core) not in (10, 11):
            continue
        if core[:2] != ['PUSH ESI', 'MOV ESI,ECX'] or core[-3:] != ['MOV EAX,ESI', 'POP ESI', 'RET 0x4']:
            continue
        if not re.fullmatch(r'CALL 0x[0-9a-f]+', core[2]):
            continue
        if core[3] not in ('TEST byte ptr [EBP + 0x8],0x1', 'TEST byte ptr [ESP + 0x8],0x1'):
            continue
        branch = re.fullmatch(r'JZ (0x[0-9a-f]+)', core[4])
        if not branch or core[5] != 'PUSH ESI' or (len(core) == 11 and core[7] != 'ADD ESP,0x4'):
            continue
        if int(branch[1], 16) != int(next(r['address'] for r in rows if r['instruction'] == 'MOV EAX,ESI'), 16):
            continue
        free = imported(pe, by, core[6], functions)
        if not (free.split('!')[-1].startswith('??3@') or
                re.match(r'\?bf_free@memory@hfe@dice@@', free.split('!')[-1])):
            continue
        if a in functions:
            out.setdefault(a, 'scalar-deleting-destructor:dtor %s; flag &1; conditional deallocation at %s; returns this; ret 4' % (
                core[2].split()[1], next(r['address'] for r in rows if r['instruction'] == core[6])))
    # Fixed vector wrapper for trivial four-byte polymorphic elements: array
    # cookie at this-4, reverse table-reset loop, bit 2 selects the array arm,
    # bit 1 selects deallocation in each arm, returns the allocation or this.
    for a, rows in by.items():
        if a not in functions or len(rows) != 38:
            continue
        labels = {int(r['address'], 16): i for i, r in enumerate(rows)}
        code, tables, frees = [], set(), []
        for r in rows:
            text = r['instruction']
            m = re.fullmatch(r'J(Z|S|NZ) (0x[0-9a-f]+)', text)
            if m:
                text = 'J%s @%s' % (m[1], labels.get(int(m[2], 16), 'outside'))
            m = re.fullmatch(r'MOV dword ptr \[(EAX|ESI)\],(0x[0-9a-f]+)', text)
            if m:
                tables.add(int(m[2], 16))
                text = 'MOV dword ptr [%s],TABLE' % m[1]
            if text.startswith('CALL '):
                frees.append(imported(pe, by, text, functions).split('!')[-1])
                text = 'CALL DELETE'
            code.append(text)
        expected = ['PUSH EBP', 'MOV EBP,ESP', 'MOV DL,byte ptr [EBP + 0x8]', 'TEST DL,0x2',
            'PUSH ESI', 'MOV ESI,ECX', 'JZ @28', 'MOV ECX,dword ptr [ESI + -0x4]', 'PUSH EDI',
            'LEA EDI,[ESI + -0x4]', 'LEA EAX,[ESI + ECX*0x4]', 'SUB ECX,0x1', 'JS @18',
            'ADD ECX,0x1', 'SUB EAX,0x4', 'SUB ECX,0x1', 'MOV dword ptr [EAX],TABLE', 'JNZ @14',
            'TEST DL,0x1', 'JZ @23', 'PUSH EDI', 'CALL DELETE', 'ADD ESP,0x4', 'MOV EAX,EDI',
            'POP EDI', 'POP ESI', 'POP EBP', 'RET 0x4',
            'TEST DL,0x1', 'MOV dword ptr [ESI],TABLE', 'JZ @34', 'PUSH ESI', 'CALL DELETE',
            'ADD ESP,0x4', 'MOV EAX,ESI', 'POP ESI', 'POP EBP', 'RET 0x4']
        # Label indices above refer to the complete listing, including both
        # return arms; accept only its exact instruction count and branches.
        if (code == expected and len(tables) == 1 and pe.section(next(iter(tables))) in ('.rdata', '.data')
                and len(frees) == 2 and all(n.startswith(('??3@', '??_V@', '?bf_free@memory@hfe@dice@@')) for n in frees)):
            out.setdefault(a, 'vector-deleting-destructor:cookie this-4; four-byte reverse destructor loop; '
                           'flags &2/&1; conditional array/scalar deallocation; table 0x%08X; ret 4' % next(iter(tables)))
    return out
