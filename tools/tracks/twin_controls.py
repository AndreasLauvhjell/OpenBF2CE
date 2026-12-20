"""[CHOSEN, not recovered] Controls against private, freshly decoded PE copies.

A previously refused baseline counts only when the mutation exposes an additional
local failed obligation. An unrelated inherited refusal cannot pass a control.
"""
import tempfile
from bisect import bisect_left
from pathlib import Path

import compiler_variants
import pe_flow
from pe_ledger import Image
import server_twins
from twin_operands import Operands


def fresh(original, path):
    """No original dedicated decoder, imports, vtables or proof cache survive."""
    pe = Image(path)
    pe.relocations.sort()
    images = [original.images[0], pe]
    instructions = [original.instructions[0], server_twins.disassembly(path, reuse=original.instructions[1])]
    flows = []
    for side, (source, image, ranges, ins) in enumerate(zip(
            original.flows, images, original.ranges, instructions)):
        facts = source.cleanup_facts
        if side:
            # External cleanup facts require the original ten-byte import
            # wrapper too. Changing its bytes retires that fact in the copy.
            facts = {entry: fact for entry, fact in facts.items()
                     if image.off(entry) is not None and
                     image.data[image.off(entry):image.off(entry)+10] == original.read(1, entry, 10)}
        flow = pe_flow.Flow(source.path if side == 0 else path, image, ranges,
                           ins if side else None, cleanup_facts=facts)
        if not side:
            # Only the untouched client decoder is immutable shared input.
            # All Flow caches and all mutated dedicated decoding are new.
            flow.decoded, flow.decoded_addresses = source.decoded, source.decoded_addresses
        flows.append(flow)
    result = Operands(images, original.ranges, instructions, flows,
                      original.ledger, compiler_variants.protection(pe))
    if original.constant_source is not None:
        result.establish_constants(original.constant_source)
    result.correspondence.sources = original.correspondence.sources
    result.correspondence.joint_citations = original.correspondence.joint_citations
    result.correspondence.seed(result)
    return result


def check(ops, a, b, route='exported-ranges'):
    ops.begin()
    try:
        if route == 'exported-ranges':
            spans = [rs[entry] for rs, entry in zip(ops.ranges, (a, b))]
            reason = server_twins.compare(dict(address=hex(a), server=hex(b),
                size=str(sum(n for _, n in spans[0]))), *ops.images, *ops.ranges, *ops.instructions)
            if reason:
                return reason
            ops.references(ops.export_items(0, spans[0]), ops.export_items(1, spans[1]), route, ranges=spans)
        else:
            pair = [flow.body(entry, sum(n for _, n in rs[entry]))
                    for flow, rs, entry in zip(ops.flows, ops.ranges, (a, b))]
            if route == 'compiler-variant-twin':
                ops.variant(*pair)
            else:
                reason = server_twins.compare(dict(address=hex(a), server=hex(b), size=str(pair[0].size)),
                    *ops.images, {a: pair[0].ranges}, {b: pair[1].ranges},
                    {pc: v[0] for pc, v in pair[0].instructions.items()},
                    {pc: v[0] for pc, v in pair[1].instructions.items()})
                if reason:
                    return reason
                ops.references(ops.items(pair[0]), ops.items(pair[1]), route,
                               ranges=(pair[0].ranges, pair[1].ranges))
        ops.commit()
        return ''
    except ValueError as error:
        return str(error)


def verify(original, only=None):
    flows = [pe_flow.Flow(source.path, image, ranges, cleanup_facts=source.cleanup_facts)
             for source, image, ranges, ins in zip(original.flows, original.images,
                                                  original.ranges, original.instructions)]
    for flow, source in zip(flows, original.flows):
        flow.decoded, flow.decoded_addresses = source.decoded, source.decoded_addresses
    sources = original.correspondence.sources
    joint_citations = original.correspondence.joint_citations
    constant_source = original.constant_source
    original = Operands(original.images, original.ranges, original.instructions, flows,
                        original.ledger, original.security)
    original.correspondence.sources = sources
    original.correspondence.joint_citations = joint_citations
    if constant_source is not None:
        original.establish_constants(constant_source)
    original.correspondence.seed(original)
    pe, results = original.images[1], []
    def read(address, size):
        return original.read(1, address, size)
    def word(address):
        return int.from_bytes(read(address, 4), 'little')
    def le(value):
        return value.to_bytes(4, 'little')
    def call(pc, target):
        return b'\xe8' + ((target-pc-5) & 0xffffffff).to_bytes(4, 'little')
    def site(root, value):
        return next(r for start, size in original.ranges[1][root]
                    for r in pe.relocations if start <= r <= start+size-4 and word(r) == value)
    def partner(a, b, value):
        spans = [rs[x] for rs, x in zip(original.ranges, (a, b))]
        items = [original.export_items(side, spans[side]) for side in (0, 1)]
        for (pc, raw, _), (qc, other, _) in zip(*items):
            start = bisect_left(pe.relocations, qc)
            end = bisect_left(pe.relocations, qc+len(other)-3)
            for r in pe.relocations[start:end]:
                n = r-qc
                if 0 <= n <= len(other)-4 and word(r) == value:
                    return int.from_bytes(raw[n:n+4], 'little')
        raise ValueError('missing paired control operand')
    def failures(ops):
        return {(key, facts['reason']) for key, facts in ops.graph.items() if facts['reason']}
    def focus(ops, key):
        if key:
            ops.begin()
            try:
                if key[0] == 'reference':
                    ops.data(key[2], key[3], ('', ''), key[1], 0)
                elif key[0] == 'instruction':
                    items = [[(pc, ops.instructions[side][pc], ops.instructions[side].texts[pc])]
                             for side, pc in enumerate(key[2:4])]
                    ops.references(*items, key[1])
                elif key[0] == 'bytes':
                    ops.object_bytes(key[2], key[3], key[4], key[1], 0)
                elif key[0] == 'shape':
                    pair = [flow.body(entry, sum(n for _, n in rs[entry]))
                            for flow, rs, entry in zip(ops.flows, ops.ranges, key[2:4])]
                    reason, _ = compiler_variants.compare(*ops.images, *pair, ops.twins, ops.security,
                        tuple(flow.return_cleanup for flow in ops.flows), target_check=lambda a, b: None)
                    return reason
                else:
                    ops.prove(key, 0)
            except ValueError as error:
                return str(error)
        return ''
    def run(name, a, b, edits, key=None, route='exported-ranges', orders=()):
        if only is not None and name not in only:
            return
        print('checking mutation: ' + name, flush=True)
        baseline = check(original, a, b, route)
        baseline_focus = focus(original, key)
        before = failures(original)
        data = bytearray(pe.data)
        for address, old, new in edits:
            offset = pe.off(address)
            if offset is None or bytes(data[offset:offset+len(old)]) != old or len(old) != len(new):
                raise ValueError('stale mutation bytes: ' + name)
            data[offset:offset+len(new)] = new
        with tempfile.TemporaryDirectory(prefix='twin-mutation-') as temporary:
            path = Path(temporary) / 'dedicated.exe'
            path.write_bytes(data)
            ops = fresh(original, path)
            reason = check(ops, a, b, route)
            mutated_focus = focus(ops, key)
            added = failures(ops) - before
            if not reason or (baseline and reason == baseline and not added and mutated_focus == baseline_focus):
                raise ValueError('mutation not detected by a new obligation: ' + name)
            for order in orders:
                ops.cache, ops.graph, ops.origins = {}, {}, {}
                ops.globals, ops.reverse = {}, {}
                for x, y in order:
                    if 'writable global mapping conflict' not in check(ops, x, y, route):
                        raise ValueError('global conflict escaped in one order: ' + name)
            results.append(dict(control=name, reason=reason, baseline=baseline,
                                focused_reason=mutated_focus, baseline_focus=baseline_focus,
                                new_local_failures=len(added)))
            print('mutation refused: ' + name + ': ' + reason, flush=True)
    def byte(address, mask=1):
        old = read(address, 1)
        return address, old, bytes([old[0] ^ mask])
    def swapped(table, slot):
        old = read(table+slot*4, 8)
        return table+slot*4, old, old[4:]+old[:4]
    def obj(a, b, value):
        return 'object', 'exported-ranges', partner(a, b, value), value
    def instruction(a, b, site, route='exported-ranges'):
        if route == 'exported-ranges':
            spans = [original.export_items(side, original.ranges[side][entry])
                     for side, entry in enumerate((a, b))]
        else:
            pair = [flow.body(entry, sum(n for _, n in rs[entry]))
                    for flow, rs, entry in zip(original.flows, original.ranges, (a, b))]
            remove = [compiler_variants.strip(body, original.security if side else None)[0]
                      if route == 'compiler-variant-twin' else set() for side, body in enumerate(pair)]
            spans = [original.items(body, omitted) for body, omitted in zip(pair, remove)]
        for (pc, _, _), (qc, raw, _) in zip(*spans):
            if qc <= site < qc+len(raw):
                return 'instruction', route, pc, qc
        raise ValueError('missing control instruction')

    run('recursive member delete call', 0x6feb10, 0x6b3790,
        [(0x6b3852, call(0x6b3852, 0x402390), call(0x6b3852, 0x6c0b60))],
        ('instruction', 'exported-ranges', 0x6feaf2, 0x6b3852))
    run('table byte at offset 128', 0x73bac0, 0x6f8e20, [byte(0x8069f8+128)],
        ('bytes', 'exported-ranges', partner(0x73bac0, 0x6f8e20, 0x8069f8)+128, 0x8069f8+128, 1))
    string = 0x783760
    length = pe.data[pe.off(string):].index(b'\0')
    old = read(string+length-1, 1)
    run('last narrow string character', 0x401ae0, 0x4018f0,
        [(string+length-1, old, b'#' if old != b'#' else b'$')],
        obj(0x401ae0, 0x4018f0, string))
    for offset in (0x40, 0xa0):
        run(f'printable-prefix integer table byte {offset}', 0x5bc6a0, 0x55bf60,
            [byte(0x7cd348+offset, 0x7f if offset == 0x40 else 1)],
            ('bytes', 'exported-ranges', 0x8e93c8, 0x7cd348, 168))
    run('vtable slots eight and nine', 0x40fc80, 0x40bd00, [swapped(0x7846a0, 8)],
        ('bytes', 'exported-ranges', partner(0x40fc80, 0x40bd00, 0x7846a0)+32, 0x7846a0+32, 8))
    run('EH handler immediate', 0x402530, 0x401f50,
        [(0x401f56, le(0x756e40), le(0x756e50))], instruction(0x402530, 0x401f50, 0x401f56))
    run('FuncInfo catch entry', 0x402530, 0x401f50,
        [(0x816998, le(0x4020bc), le(0x4077ef))],
        ('bytes', 'exported-ranges', 0x950820, 0x816998, 4))
    users = [(0x432ea0, 0x40e740), (0x432fa0, 0x40e840),
             (0x433030, 0x40e8d0), (0x4330f0, 0x40e990)]
    for a, b in users[:2]:
        run('shared writable global first user ' + hex(a), a, b,
            [(site(b, 0x83b0f8), le(0x83b0f8), le(0x83b13c))],
            orders=(users, list(reversed(users))))
    offset = pe.data.index(b'USER32.dll\0')
    address = next(va+offset-raw for _, va, _, raw, size in pe.sections if raw <= offset < raw+size)
    slots = [next(a for a, name in image.imports.items() if name.split('!')[-1] == 'MessageBoxA')
             for image in original.images]
    run('import module identity', 0x444f80, 0x421a20, [(address, b'USER32.dll', b'USER33.dll')],
        ('reference', 'exported-ranges', *slots))
    for target in (0x6c0b60, 0x7772e0):
        run('function pointer immediate ' + hex(target), 0x431910, 0x40c3a0,
            [(0x40c3bf, le(0x7772d0), le(target))], instruction(0x431910, 0x40c3a0, 0x40c3bf))
    run('writable nonzero initializer', 0x402bc3, 0x401809,
        [(0x837f6c, read(0x837f6c, 4), le(word(0x837f6c)^0x5a5a5a5a))],
        instruction(0x402bc3, 0x401809, 0x401832))
    run('single-user writable global', 0x402bc3, 0x401809,
        [(0x401832, le(0x837f6c), le(0x837fb0))], instruction(0x402bc3, 0x401809, 0x401832))
    run('vtable slots beyond interior reference', 0x46c950, 0x5c8030,
        [swapped(0x7df260, 10)], ('bytes', 'exported-ranges', 0x89fc58+40, 0x7df260+40, 8))
    a, b = 0x445200, 0x421b00
    body = original.flows[1].body(b, 4096)
    for name, old, target in (('direct callee', 0x4cb900, 0x402390),
                              ('delete replaced by cookie check', 0x402390, original.security.check)):
        pc, (raw, _) = next((pc, v) for pc, v in body.instructions.items()
                           if v[0][:1] == b'\xe8' and pe_flow.relative(v[0], pc) == old)
        run(name, a, b, [(pc, raw, call(pc, target))], instruction(a, b, pc, 'flow'), route='flow')
    pc = next(pc for pc, (raw, _) in body.instructions.items() if raw == bytes.fromhex('8d4f2c'))
    run('object field displacement', a, b,
        [(pc, bytes.fromhex('8d4f2c'), bytes.fromhex('8d4f30'))], route='flow')
    a, b = 0x437813, 0x414890
    body = original.flows[1].body(b, 4096)
    pc, (raw, _) = next((pc, v) for pc, v in sorted(body.instructions.items())
                       if len(v[0]) == 3 and v[0][0] in (0x8b, 0x8d)
                       and v[0][1] & 0xc7 == 0x45 and v[0][2] != 0xfc)
    run('local stack slot', a, b, [(pc, raw, raw[:2]+bytes([(raw[2]+4)&255]))],
        ('shape', 'compiler-variant-twin', a, b), route='compiler-variant-twin')
    a, b = 0x4f7590, 0x46fbb0
    body = original.flows[1].body(b, 4096)
    pc = next(pc for pc, (raw, _) in body.instructions.items() if raw == b'\xc2\x08\x00')
    run('return cleanup', a, b, [(pc, b'\xc2\x08\x00', b'\xc2\x04\x00')],
        ('shape', 'compiler-variant-twin', a, b), route='compiler-variant-twin')
    a, b = 0x431a60, 0x40c4f0
    body = original.flows[1].body(b, 4096)
    pc, (raw, _) = next((pc, value) for pc, value in sorted(body.instructions.items())
                       if value[0][:1] == b'\xe8')
    run('compiler variant direct callee', a, b, [(pc, raw, call(pc, 0x402390))],
        instruction(a, b, pc, 'compiler-variant-twin'), route='compiler-variant-twin')
    a, b = 0x437813, 0x414890
    body = original.flows[1].body(b, 4096)
    for section, name in (('.data', 'compiler variant writable global'),
                          ('.rdata', 'compiler variant string')):
        candidates = [(pc, r, word(r)) for pc, (raw, _) in sorted(body.instructions.items())
                      for r in pe.relocations[bisect_left(pe.relocations, pc):bisect_left(pe.relocations, pc+len(raw)-3)]
                      if pe.section(word(r)) == section and word(r) not in pe.imports]
        if section == '.rdata':
            candidates = [(pc, r, value) for pc, r, value in candidates
                          if (text := pe.cstr(value)) and len(text) >= 2 and all(32 <= ord(c) < 127 for c in text)]
        pc, r, value = candidates[0]
        replacement = (next(y for ys in original.census.proposals.values() for y in sorted(ys) if y != value)
                       if section == '.data' else 0x783760)
        run(name, a, b, [(r, le(value), le(replacement))],
            instruction(a, b, pc, 'compiler-variant-twin'), route='compiler-variant-twin')
    for name, a, b in (('field-offset pair', 0x446b10, 0x423640),
                       ('different callees', 0x473ad0, 0x5cfda0),
                       ('client chat calls', 0x4d97e0, 0x453610),
                       ('incorrect partner', 0x689ba0, 0x6337f0)):
        for route in ('flow', 'compiler-variant-twin'):
            reason = check(original, a, b, route)
            if not reason:
                raise ValueError('negative pair accepted: ' + name)
            results.append(dict(control=name+': '+route, reason=reason, baseline='', new_local_failures=0))
    return results
