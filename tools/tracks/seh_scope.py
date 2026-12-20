"""[CHOSEN, not recovered] Certificates for the VC7.1 array-unwind SEH scope.

This narrow certificate retains the parent, filter, sibling handler and shared
epilogue. It never treats executable exception fragments as alignment padding.
"""
from dataclasses import dataclass

import pe_flow
import server_twins
from exception_context import require_owned_joins


@dataclass
class Scope:
    parent: pe_flow.Body
    scope: int
    filter: int
    handler: int
    continuation: int
    imports: tuple
    body: pe_flow.Body


def read(pe, address, size):
    offset = pe.off(address)
    if offset is None or pe.off(address + size - 1) != offset + size - 1:
        raise ValueError('unreadable SEH certificate')
    return bytes(pe.data[offset:offset + size])


def import_thunk(pe, entry, expected):
    raw = read(pe, entry, 6)
    slot = pe_flow.import_slot(raw) if raw[:2] == b'\xff\x25' else None
    module, _, symbol = pe.imports.get(slot, '').partition('!')
    if module.lower() != 'msvcr71.dll' or symbol != expected:
        raise ValueError('SEH runtime import identity')
    if {slot for slot in pe.relocations if entry <= slot < entry+6} != {entry+2}:
        raise ValueError('SEH runtime import relocation')
    return module.lower(), symbol


def certificate(flow, entry):
    """Require one relocated scope and its unique complete owning parent."""
    pe = flow.pe
    candidates = set()
    for slot in pe.relocations:
        if pe.section(slot) == '.rdata' and pe.dword(slot) == entry:
            for delta in (4, 8):
                scope = slot - delta
                if pe.section(scope) == '.rdata' and pe.dword(scope) == 0xffffffff:
                    candidates.add(scope)
    if not candidates:
        return None
    if len(candidates) != 1:
        raise ValueError('ambiguous SEH scope ownership')
    scope = candidates.pop()
    if {slot for slot in pe.relocations if scope <= slot < scope+12} != {scope+4, scope+8}:
        raise ValueError('unrelocated SEH scope entries')
    filt, handler = pe.dword(scope + 4), pe.dword(scope + 8)
    if handler != filt + 36 or entry not in (filt, handler):
        raise ValueError('SEH sibling belongs to another parent')
    referrers = lambda value: {slot for slot in pe.relocations if pe.dword(slot) == value}
    owners = referrers(scope)
    if len(owners) != 1:
        raise ValueError('SEH scope does not have one owning parent')
    slot = next(iter(owners))
    parent = slot-3
    if (pe.section(slot) != '.text' or pe.section(parent) != '.text' or
            read(pe, parent, 3) != b'\x6a\x14\x68' or filt != parent+47):
        raise ValueError('SEH scope does not have one owning parent')
    if (referrers(scope) != {parent+3} or referrers(filt) != {scope+4} or
            referrers(handler) != {scope+8}):
        raise ValueError('SEH scope does not have one owning parent: extra referrer')
    raw = read(pe, parent, 94)
    expected = bytearray.fromhex(
        '6a146800000000e8000000008365fc00ff4d10780e8b4d082b4d0c894d08ff5514ebed'
        '834dfcffe800000000c21000'
        '8b45ec8945e48b45e48b008945e08b45e0813863736de07410c745dc000000008b45dcc3'
        '8b65e8ebcb'
        'e800000000cc')
    mask = (range(3, 7), range(8, 12), range(40, 44), range(89, 93))
    actual = bytearray(raw)
    for span in mask:
        for i in span:
            actual[i] = 0
    if actual != expected or parent + 3 not in pe.relocations:
        raise ValueError('SEH parent, filter or shared continuation differs')
    prolog = pe_flow.relative(raw[7:12], parent + 7)
    epilog = pe_flow.relative(raw[39:44], parent + 39)
    terminate = pe_flow.relative(raw[88:93], parent + 88)
    # The entire prolog installs the scope in the FS chain, saves ESP at -18,
    # and sets state -1. No inferred prolog name or frame layout is sufficient.
    p = read(pe, prolog, 59)
    suffix = bytes.fromhex(
        '64a100000000508b442410896c24108d6c24102be05356578b45f88965e8508b45fc'
        'c745fcffffffff8945f88d45f064a300000000c3')
    if p[:1] != b'\x68' or p[5:] != suffix or prolog + 1 not in pe.relocations:
        raise ValueError('SEH parent frame installation not established')
    runtime = import_thunk(pe, int.from_bytes(p[1:5], 'little'), '_except_handler3')
    if read(pe, epilog, 17) != bytes.fromhex('8b4df064890d00000000595f5e5bc951c3'):
        raise ValueError('SEH parent frame restoration not established')
    if ({slot for slot in pe.relocations if prolog <= slot < prolog+59} != {prolog+1} or
            any(epilog <= slot < epilog+17 for slot in pe.relocations)):
        raise ValueError('SEH frame relocation differs')
    termination = import_thunk(pe, terminate, '?terminate@@YAXXZ')
    instructions = pe_flow.decode(flow.path, parent, 94)
    if sum(len(r) for r, _ in instructions.values()) != 94:
        raise ValueError('incomplete SEH context instructions')
    full = pe_flow.Body(parent, instructions, [(parent, 94)], [], [])
    require_owned_joins(flow, [parent+35], instructions)
    ranges = ([(filt, 36), (filt + 41, 6)] if entry == filt else
              [(parent + 35, 12), (handler, 5)])
    selected = {pc: item for pc, item in instructions.items()
                if any(a <= pc < a + n for a, n in ranges)}
    body = pe_flow.Body(entry, selected, ranges, [], [])
    return Scope(full, scope, filt, handler, parent + 35, (runtime, termination), body)


def paired(flows, entries):
    records = [certificate(flow, entry) for flow, entry in zip(flows, entries)]
    if not any(records):
        return None
    if not all(records):
        raise ValueError('SEH scope missing in one image')
    left, right = records
    if left.imports != right.imports or (entries[0] == left.filter) != (entries[1] == right.filter):
        raise ValueError('different SEH role or runtime imports')
    a, b = left.parent, right.parent
    reason = server_twins.compare(dict(address=hex(a.entry), server=hex(b.entry), size=str(a.size)),
        *(f.pe for f in flows), {a.entry: a.ranges}, {b.entry: b.ranges},
        {pc: raw for pc, (raw, _) in a.instructions.items()},
        {pc: raw for pc, (raw, _) in b.instructions.items()})
    if reason:
        raise ValueError('different SEH owning context: ' + reason)
    return records
