"""Conservative library membership from complete tables and checked code blocks.

Raw strings stay in private exports. RTTI class identities are read from each
image independently. Stored framework tables establish their own entries only;
application overrides and neighbouring functions never inherit library status.
"""
import hashlib
import re
import struct

import pe_compiler as pc

MEMORY_SHA = '6940da10520c59ba857144efc0541f399d2c1f659ea8e2abd5fcde0fb670689f'
LAUNCHER_SHA = '53816e7c92455334a42d61a3ea1f9e9b5608b0da3a501570ce952abc3ef2149d'
MFC_CLASSES = {'CObject', 'CCmdTarget', 'CWnd', 'CDialog', 'CStatic', 'CEdit',
               'CComboBox', 'CButton', 'CTabCtrl', 'CSliderCtrl', 'CIPAddressCtrl',
               'CGdiObject', 'CBitmap', 'CPen', 'CBrush', 'CFont', 'CDC', 'CRgn',
               'CMenu', 'CCommonDialog', 'CColorDialog', 'COleDropTarget'}


def data_words(pe):
    for name, (va, size, _, raw_size) in pe.extents.items():
        if name in ('.rdata', '.data'):
            yield from range(va, va + min(size, raw_size) - 3, 4)


def rtti_tables(pe):
    """MSVC PE32 COL -> TypeDescriptor -> full consecutive code-pointer table."""
    for slot in data_words(pe):
        col = pe.dword(slot)
        if pe.section(col) not in ('.rdata', '.data') or pe.dword(col) != 0:
            continue
        td = pe.dword(col + 12)
        if pe.section(td) not in ('.rdata', '.data'):
            continue
        name = pe.cstr(td + 8, 512)
        if not name or not name.startswith(('.?AV', '.?AU')):
            continue
        entries = []
        for i in range(256):
            a = pe.dword(slot + 4 + i * 4)
            if pe.section(a) != '.text':
                break
            entries.append(a)
        if entries:
            yield slot + 4, td, name, entries


def framework_leaf_returns(pe, by):
    """MFC runtime-class and message-map macro bodies, including application classes.

    A function must be exactly mov eax,table; ret (optional frame pointer).
    Runtime records validate all six fields and their base getter; message maps
    validate every six-word entry, its signature/handler and null terminator.
    The base getter must reach a BFMFC import or another validated record.
    """
    leaves = {}
    for a, rows in by.items():
        ts = [r['instruction'] for r in rows if r['instruction'] not in
              ('PUSH EBP', 'MOV EBP,ESP', 'POP EBP')]
        if len(ts) == 2 and ts[1] == 'RET':
            m = re.fullmatch(r'MOV EAX,(0x[0-9a-f]+)', ts[0])
            if m and pe.section(int(m[1], 16)) in ('.rdata', '.data'):
                leaves[a] = int(m[1], 16)
    found = {}
    for _ in range(len(leaves) + 1):
        changed = False
        for a, table in sorted(leaves.items()):
            if a in found:
                continue
            words = [pe.dword(table + i * 4) for i in range(6)]
            if any(w is None for w in words):
                continue
            base = words[4]
            base_import = pc.imported(pe, by, 'JMP 0x%x' % base, {})
            name = pe.cstr(words[0], 256) if pe.section(words[0]) in ('.rdata', '.data') else None
            if (name and re.fullmatch(r'[A-Za-z_]\w*', name) and 4 <= words[1] <= 65536
                    and words[2] == 0xffff and (not words[3] or pe.section(words[3]) == '.text')
                    and (not words[5] or pe.section(words[5]) in ('.data', '.rdata'))
                    and (base_import.upper().startswith('BFMFC.DLL!') or found.get(base, ('',))[0] == 'mfc-runtime-class')):
                found[a] = ('mfc-runtime-class', table)
                changed = True
                continue
            base, entries = words[:2]
            base_import = pc.imported(pe, by, 'JMP 0x%x' % base, {})
            if not (base_import.upper().startswith('BFMFC.DLL!') or found.get(base, ('',))[0] == 'mfc-message-map'):
                continue
            if pe.section(entries) not in ('.rdata', '.data'):
                continue
            valid = False
            for i in range(256):
                row = [pe.dword(entries + i * 24 + j * 4) for j in range(6)]
                if row == [0] * 6:
                    valid = True
                    break
                if (any(v is None for v in row) or row[2] > row[3] or not 1 <= row[4] <= 256
                        or pe.section(row[5]) != '.text'):
                    break
            if valid:
                found[a] = ('mfc-message-map', table)
                changed = True
        if not changed:
            break
    return {a: ('mfc', '%s:table 0x%08X; exact return wrapper; validated base and complete record' % (kind, table))
            for a, (kind, table) in found.items()}


def classify(pe, functions, instructions, ranges):
    by = pc.bodies(instructions)
    out = {}
    for table, td, name, entries in rtti_tables(pe):
        # Exact SDK classes only. A derived application table cannot classify
        # its overrides as MFC, even if most slots are inherited.
        cls = name[4:-2] if name.endswith('@@') else ''
        lib = ('stl' if '@std@@' in name else
               'crt' if cls in ('exception', 'bad_cast', 'type_info') else
               'mfc' if cls in MFC_CLASSES or name.startswith('.?AV?$CArray@') else '')
        if not lib:
            continue
        for slot, a in enumerate(entries):
            if a in functions:
                out.setdefault(a, (lib, 'rtti-library-table:table 0x%08X; type descriptor 0x%08X; slot %d/%d' % (
                    table, td, slot, len(entries))))
    if any(n.upper().startswith('BFMFC.DLL!') for n in pe.imports.values()):
        out.update(framework_leaf_returns(pe, by))

    sha = hashlib.sha256(pe.data).hexdigest()
    if sha == MEMORY_SHA:
        # The entire red-black tree instantiation was inspected: left/right
        # traversal, iterator increment/decrement, both rotations, node
        # construction/allocation, insert+erase rebalancing and range erasure.
        # Payload includes a string, but the operations are STL node machinery.
        for a in functions:
            if 0x100032D0 <= a < 0x10003DDE or a in (0x10002920, 0x10002930, 0x10002970, 0x100029A0):
                if 0x100032D0 <= a < 0x10003DDE and any(
                        start < 0x100032D0 or start + size > 0x10003DDE
                        for start, size in ranges.get(('Memory.dll', a), ())):
                    raise ValueError('Memory.dll STL body crosses checked block')
                out[a] = ('stl', 'identified-template-body:MSVC tree/standard-exception instantiation; '
                          'nil +0x145; colour +0x144; node 0x148; exception tables 0x10005810|0x10005818|0x10005820')
        for a, evidence in ((0x10003DDE, 'allocation retry loop; malloc/new-handler imports'),
                            (0x10003FBB, 'CRT DLL entry; __CRT_INIT and three-argument user entry calls'),
                            (0x100041BA, 'RTC termination; registered by __CRT_INIT'),
                            (0x10004152, 'vector-destructor iterator exception arm; direct __ArrayUnwind call 0x100040AC')):
            if a in functions:
                out[a] = ('crt', 'checked-runtime-body:' + evidence)
    if sha == LAUNCHER_SHA:
        # Complete reflected CRC-32 table (crc32.c), independent of markers.
        crc = []
        for i in range(256):
            value = i
            for _ in range(8):
                value = (value >> 1) ^ (0xedb88320 if value & 1 else 0)
            crc.append(value)
        off = pe.off(0x004C3DE8)
        if pe.data[off:off + 1024] != struct.pack('<256I', *crc):
            raise ValueError('launcher zlib CRC table mismatch')
        adler = [r['instruction'] for r in by[0x004A1400]]
        if not all(t in adler for t in ('CMP EBX,0x15b0', 'MOV ESI,0xfff1', 'MOV ECX,0xfff1')):
            raise ValueError('launcher zlib Adler-32 constants changed')
        callback_stores = [r['instruction'] for r in by[0x004A0B10]]
        if len(callback_stores) != 9 or callback_stores[-2:] != ['MOV dword ptr [ECX + 0x1c],0x0', 'RET']:
            raise ValueError('launcher minizip callback table changed')
        for a in functions:
            lib = ('minizip' if 0x0049DE60 <= a < 0x0049F100 or 0x004A0A00 <= a < 0x004A0B50 else
                   'zlib' if 0x0049F100 <= a < 0x004A0A00 or 0x004A0B50 <= a < 0x004A1530 else '')
            if lib:
                if any(start < 0x0049DE60 or start + size > 0x004A1530
                       for start, size in ranges.get(('BF2ServerLauncher.exe', a), ())):
                    raise ValueError('launcher library body crosses checked block')
                for row in by.get(a, ()):
                    call = re.fullmatch(r'CALL (0x[0-9a-f]+)', row['instruction'])
                    if call and not 0x0049DE60 <= int(call[1], 16) < 0x004A1530:
                        target = pc.imported(pe, by, row['instruction'], functions)
                        if not target.upper().startswith('MSVCR71.DLL!'):
                            raise ValueError('launcher library has an unverified outgoing direct call')
                out[a] = (lib, 'identified-static-library-block:CRC table 0x004C3DE8; '
                          'inflate 0x0049F630; Adler-32 0x004A1400; minizip callback stores 0x004A0B10; '
                          'ZIP crypto seeds and central-directory signatures; checked outgoing calls')
    # Named entry is not sufficient. These are startup bodies with actual CRT
    # setup imports or a call to a separately recognized CRT initialization body.
    crt_init = {a for a, f in functions.items() if f['name'] == '__CRT_INIT@12'}
    for a, f in functions.items():
        if f['name'] != 'entry' or a not in by:
            continue
        imports = [pc.imported(pe, by, r['instruction'], functions).split('!')[-1] for r in by[a]]
        calls_init = any(r['instruction'] == 'CALL 0x%x' % target for r in by[a] for target in crt_init)
        if calls_init or '__getmainargs' in imports or '__wgetmainargs' in imports:
            out[a] = ('crt', 'crt-startup-body:CRT initialization call or argument/environment setup import; not entry name alone')
    for a, rows in by.items():
        imports = [pc.imported(pe, by, r['instruction'], functions).split('!')[-1]
                   for r in rows if r['instruction'].startswith('CALL')]
        if (a in functions and imports == ['GetSystemTimeAsFileTime', 'GetCurrentProcessId',
                'GetCurrentThreadId', 'GetTickCount', 'QueryPerformanceCounter']
                and any('0xbb40e64e' in r['instruction'] for r in rows)):
            # This table entry is a source CRT function, not per-object $E code.
            out[a] = ('crt', 'security-cookie-runtime:complete five-import entropy sequence; '
                      'cookie sentinel 0xBB40E64E; CRT security-cookie initialization')
    return out


def canonical_tree(rows):
    """Complete call-free tree kernel; normalize branch labels and nil offset only."""
    if any(r['instruction'].startswith('CALL') for r in rows):
        return None
    nil_offsets = {m[1] for r in rows for m in [re.search(
        r'CMP byte ptr \[E[A-Z]+ \+ (0x[0-9a-f]+)\],0x0', r['instruction'])] if m}
    if len(nil_offsets) != 1:
        return None
    nil = next(iter(nil_offsets))
    labels = {int(r['address'], 16): i for i, r in enumerate(rows)}
    code = []
    for r in rows:
        text = r['instruction']
        if re.match(r'J\w+ 0x', text):
            target = int(text.split()[1], 16)
            if target not in labels:
                return None
            text = text.split()[0] + ' @%d' % labels[target]
        text = re.sub(r'(CMP byte ptr \[E[A-Z]+ \+ )' + re.escape(nil) + r'(\],0x0)', r'\1NIL\2', text)
        code.append(text)
    return tuple(code)


def tree_signatures(memory_pe, instructions):
    """Six fully inspected Memory.dll STL tree traversal/rotation bodies."""
    if hashlib.sha256(memory_pe.data).hexdigest() != MEMORY_SHA:
        raise ValueError('expected original Memory.dll for template evidence')
    by = pc.bodies(instructions)
    signatures = {}
    for a in (0x100032D0, 0x10003300, 0x10003320, 0x100033D0, 0x10003430, 0x10003490):
        pattern = canonical_tree(by[a])
        if pattern is None:
            raise ValueError('Memory.dll template kernel changed')
        signatures[pattern] = a
    return signatures


def match_tree_signatures(functions, instructions, signatures):
    out = {}
    for a, rows in pc.bodies(instructions).items():
        pattern = canonical_tree(rows)
        if a in functions and pattern in signatures:
            out[a] = ('stl', 'complete-template-instructions:Memory.dll 0x%08X; '
                      'all instructions equal with internal branch labels and nil-member offset parameterized; no calls' % signatures[pattern])
    return out
