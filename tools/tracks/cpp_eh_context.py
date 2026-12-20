"""[CHOSEN, not recovered] Inspect consumed x86 VC7.1 C++ exception records.

Metadata equality alone never proves a parent body, its live state transitions,
or a catch handler's continuation. Every pointer and scalar is retained.
"""
from seh_scope import read, import_thunk
import pe_flow
from exception_context import require_owned_joins

# Selectors for independently bounded contexts, not admission exceptions.
PARENTS = ((0x402530, 0x401f50), (0x45b570, 0x45b1f0))


def context(pe, parent, *, require_null_unwind=False):
    prefix = read(pe, parent, 24)
    if prefix[:6] != bytes.fromhex('558bec6aff68') or parent + 6 not in pe.relocations:
        raise ValueError('unproved C++ frame owner')
    if prefix[10:24] != bytes.fromhex('64a1000000005064892500000000'):
        raise ValueError('unproved C++ frame installation')
    handler = int.from_bytes(prefix[6:10], 'little')
    stub = read(pe, handler, 10)
    if stub[:1] != b'\xb8' or stub[5:6] != b'\xe9' or handler + 1 not in pe.relocations:
        raise ValueError('unproved C++ FuncInfo publisher')
    info = int.from_bytes(stub[1:5], 'little')
    runtime_entry = pe_flow.relative(stub[5:], handler + 5)
    runtime = import_thunk(pe, runtime_entry, '__CxxFrameHandler')
    relocations = set(pe.relocations)
    spans = []
    def words(address, count, role):
        if pe.section(address) != '.rdata':
            raise ValueError('C++ metadata outside readonly section')
        raw = read(pe, address, count * 4)
        spans.append(dict(role=role, address=address, size=count*4, words=[
            dict(address=address+i*4, value=int.from_bytes(raw[i*4:i*4+4], 'little'),
                 relocated=address+i*4 in relocations) for i in range(count)]))
        return [w['value'] for w in spans[-1]['words']]
    def pointer(address, value, section):
        if not value or address not in relocations or pe.section(value) != section:
            raise ValueError('unproved C++ metadata pointer')
    magic, states, unwind, tries, try_map, ip_count, ip_map = words(info, 7, 'FuncInfo')
    if magic != 0x19930520 or not 0 < states <= 1024 or not 0 < tries <= 1024 or ip_count or ip_map:
        raise ValueError('unsupported C++ FuncInfo fields')
    pointer(info+8, unwind, '.rdata')
    pointer(info+16, try_map, '.rdata')
    unwind_rows, try_rows, catches = [], [], []
    for i in range(states):
        state, action = words(unwind+i*8, 2, 'unwind state ' + str(i))
        signed_state = state if state < 0x80000000 else state - 0x100000000
        if not -1 <= signed_state < states:
            raise ValueError('invalid C++ unwind state')
        if action:
            pointer(unwind+i*8+4, action, '.text')
        unwind_rows.append(dict(state=i, to_state=signed_state, action=action))
    if require_null_unwind and any(r['action'] for r in unwind_rows):
        raise ValueError('C++ unwind actions require body proofs')
    for i in range(tries):
        low, high, catch_high, count, handlers = words(try_map+i*20, 5, 'try block ' + str(i))
        if not (0 <= low <= high <= catch_high < states and 0 < count <= 1024):
            raise ValueError('invalid C++ try state range')
        pointer(try_map+i*20+16, handlers, '.rdata')
        try_rows.append(dict(low=low, high=high, catch_high=catch_high, count=count, handlers=handlers))
        for j in range(count):
            flags, type_, displacement, target = words(handlers+j*16, 4, f'catch {i}:{j}')
            # The selected parents use catch-all handlers. Non-null type
            # descriptors require an independent type/lifetime certificate.
            if type_:
                raise ValueError('typed C++ catch requires type certificate')
            pointer(handlers+j*16+12, target, '.text')
            catches.append(dict(try_block=i, index=j, flags=flags, type=type_, displacement=displacement,
                                target=target, parent_offset=target-parent))
    referrers = lambda value: {slot for slot in pe.relocations if pe.dword(slot) == value}
    if referrers(handler) != {parent+6}:
        raise ValueError('C++ handler has ambiguous parent ownership')
    if (referrers(info) != {handler+1} or referrers(unwind) != {info+8} or
            referrers(try_map) != {info+16} or any(
                referrers(row['handlers']) != {try_map+i*20+16}
                for i, row in enumerate(try_rows))):
        raise ValueError('C++ metadata has ambiguous parent ownership')
    catch_targets = {r['target'] for r in catches}
    observed_uses = {target: set() for target in catch_targets}
    for slot in pe.relocations:
        value = pe.dword(slot)
        if value in observed_uses:
            observed_uses[value].add(slot)
    for target in catch_targets:
        claimed = {word['address'] for span in spans if span['role'].startswith('catch ')
                   for word in span['words'][-1:] if word['value'] == target}
        observed = observed_uses[target]
        if observed != claimed:
            raise ValueError('C++ catch handler has ambiguous parent ownership')
    objects = [dict(role='FuncInfo', address=info, size=28),
               dict(role='unwind map', address=unwind, size=states*8),
               dict(role='try map', address=try_map, size=tries*20)]
    objects += [dict(role='catch array '+str(i), address=r['handlers'], size=r['count']*16)
                for i, r in enumerate(try_rows)]
    return dict(parent=parent, handler=handler, info=info, runtime=runtime, runtime_entry=runtime_entry, states=states,
                unwind=unwind_rows, tries=try_rows, catches=catches, spans=spans, objects=objects)


def structural(record):
    return (record['runtime'], record['states'],
            [(r['state'], r['to_state'], bool(r['action'])) for r in record['unwind']],
            [(r['low'], r['high'], r['catch_high'], r['count']) for r in record['tries']],
            [(r['try_block'], r['index'], r['flags'], r['type'], r['displacement'], r['parent_offset'])
             for r in record['catches']])


def paired(images, parents):
    records = [context(pe, parent, require_null_unwind=True) for pe, parent in zip(images, parents)]
    if structural(records[0]) != structural(records[1]):
        raise ValueError('different consumed C++ exception fields')
    if any(r['action'] for record in records for r in record['unwind']):
        raise ValueError('C++ unwind actions require body proofs')
    return records


def owned_body(flow, record, budget=32768):
    """Keep all normal paths and the uniquely owned, catch-all exception paths."""
    import re
    parent, pe = record['parent'], flow.pe
    handlers = {r['target'] for r in record['catches']}
    allowed = handlers | {parent}
    limit = parent + max(2*budget, budget+2048)
    def instruction(pc):
        if flow.decoded is not None and pc in flow.decoded:
            item = flow.decoded[pc]
        else:
            if pc not in decoded:
                decoded.update(pe_flow.decode(flow.path, pc, min(512, limit-pc)))
            item = decoded.get(pc)
        if item is None:
            raise ValueError('incomplete C++ context instructions')
        raw, text = item
        if pe.section(pc) != '.text' or read(pe, pc, len(raw)) != raw or text.startswith(('<unknown>', '(bad)', '.')):
            raise ValueError('invalid C++ context instruction')
        return raw, text
    decoded = {}
    def walk(starts):
        seen, covered, work = {}, set(), list(starts)
        while work:
            pc = work.pop()
            while pc not in seen:
                if not parent <= pc < limit:
                    raise ValueError('C++ context escaped search budget')
                raw, text = instruction(pc)
                if any(x in covered for x in range(pc, pc+len(raw))):
                    raise ValueError('overlapping C++ context instructions')
                seen[pc] = raw, text
                covered.update(range(pc, pc+len(raw)))
                op, nxt, target = text.split()[0], pc+len(raw), pe_flow.relative(raw, pc)
                if op.startswith('ret') or op in ('int3', 'ud2', 'hlt'):
                    break
                if op == 'call' and (pe_flow.import_slot(raw) in flow.nonreturn_slots or
                                       target is not None and flow.nonreturn(target)):
                    break
                if op == 'jmp':
                    if target is not None:
                        if target in flow.entries and target not in allowed:
                            break
                        if not parent <= target < limit:
                            raise ValueError('unproved C++ context tail')
                        pc = target
                        continue
                    if pe_flow.import_slot(raw) in pe.imports or re.fullmatch(
                            r'jmp (?:e[a-z]{2}|dword ptr \[e[a-z]{2}(?: [+-] 0x[0-9a-f]+)?\])', text):
                        break
                    raise ValueError('unbounded C++ context jump')
                if op.startswith('j'):
                    if target is None or not parent <= target < limit or target in flow.entries - allowed:
                        raise ValueError('unproved C++ context conditional target')
                    work.append(target)
                if nxt in flow.entries - allowed:
                    raise ValueError('C++ context falls into another function')
                pc = nxt
        return seen
    normal = walk([parent])
    end = max(pc+len(raw) for pc, (raw, _) in normal.items())
    if any(not parent <= target < end for target in handlers):
        raise ValueError('C++ catch lies outside owning normal body')
    catch = walk(handlers)
    continuations, continuation_entries = set(), set()
    for pc, (raw, text) in catch.items():
        if text.startswith('ret'):
            previous = catch.get(pc-5)
            if (previous is None or previous[0][:1] != b'\xb8' or
                    pc-4 not in pe.relocations or raw != b'\xc3'):
                raise ValueError('unproved C++ catch return continuation')
            continuation = int.from_bytes(previous[0][1:5], 'little')
            # Ghidra can export this explicitly returned parent continuation as
            # a separate entry. Its relocated EAX publisher and the complete
            # reference census below establish ownership, not that export.
            allowed.add(continuation)
            if continuation not in normal:
                # A catch can first restore a register that normal flow already
                # holds, then join an ordinary block. Require that complete
                # straight-line prefix and its actual join, never an arbitrary
                # external address or an unchecked continuation range.
                pc = continuation
                prefix = {}
                while pc not in normal and len(prefix) < 32:
                    if not parent <= pc < end:
                        raise ValueError('C++ catch continuation is not an owning normal block')
                    if pc in flow.entries:
                        continuation_entries.add(pc)
                    code, spelling = instruction(pc)
                    op = spelling.split()[0]
                    if op.startswith(('j', 'ret', 'call')) or op in ('int3', 'ud2', 'hlt'):
                        raise ValueError('unproved C++ continuation prefix')
                    prefix[pc] = code, spelling
                    pc += len(code)
                if pc not in normal:
                    raise ValueError('C++ continuation prefix has no normal join')
                normal.update(prefix)
            continuations.add(continuation)
    seen = dict(normal)
    seen.update(catch)
    occupied = set()
    for pc, (raw, _) in sorted(seen.items()):
        cells = set(range(pc, pc+len(raw)))
        if cells & occupied:
            raise ValueError('overlapping C++ normal and catch instructions')
        occupied.update(cells)
    if continuations:
        require_owned_joins(flow, continuations | continuation_entries, seen)
    ranges, holes = [], []
    for pc, (raw, _) in sorted(seen.items()):
        if ranges and ranges[-1][0]+ranges[-1][1] == pc:
            start, size = ranges[-1]
            ranges[-1] = start, size+len(raw)
        else:
            ranges.append((pc, len(raw)))
    for (start, size), (stop, _) in zip(ranges, ranges[1:]):
        cursor = start+size
        while cursor < stop:
            raw, _ = instruction(cursor)
            if raw not in pe_flow.ALIGNMENT or cursor+len(raw) > stop:
                raise ValueError('unowned C++ context code gap')
            cursor += len(raw)
        holes.append((start+size, stop-start-size))
    body = pe_flow.Body(parent, seen, ranges, holes, [])
    return body, sorted(continuations)
