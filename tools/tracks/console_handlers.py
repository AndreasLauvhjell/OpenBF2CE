#!/usr/bin/env python3
"""Classify Linux ia-32 console executor instructions, independently of source names.

[CHOSEN, not recovered] analysis tooling. Unsupported instructions, paths, calls,
and memory effects remain 'other'. The existing binding ledger is not promoted.
Only addresses, symbolic effects and source locators enter the companion CSV;
objdump listings remain in the caller's scratch directory. No image is executed.
"""
import argparse
import collections
import copy
import csv
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import struct
import sys

import bf2_evidence as be
import bf2_ledger as ledger
import console_bindings as cb
from input_paths import require_input

gc = be.gc
ROOT = Path(__file__).resolve().parents[2]
# These implementations have been read as part of the source comparison.
# A change requires reinspection before reusing the macros' old semantics.
MACRO_CONTRACTS = {
    'Code/BF2/Core/ConsoleObjectMacro.h': '51c87176ea9f220d1795636137424c24d24b91b188f9a41d380bd513b42c8037',
    'Code/BF2/Game/GameServer/ServerSettingsConsole.cpp': '4e58c72ae4fadc4362c47091bbbdc2f3f655d20486430d3418e0008fe0441d09',
    'Code/BF2/AI/AIInterface/Module/BFConsole.cpp': '2fac8f1781253bc9ec23e19b56e4810f9b6183ab996c937dff873bb8fb4f1f74',
}
FIELDS = ('namespace class console_name executor macro file line image_sha256 '
          'set_shape get_shape method_shapes range_shape source_set source_get inspection outcome reason').split()


def instruction_digest(insns):
    return hashlib.sha256(render([(i.addr, i.mn, i.text) for i in insns]).encode()).hexdigest()


def inspected_comparison(entry, row, insns, image_sha256, root=ROOT):
    """Invalidate a hand comparison if its instructions or source dependencies change."""
    if entry['image_sha256'] != image_sha256 or entry['executor'] != row['executor'] or entry['console_name'] != row['console_name']:
        return None, 'hand comparison identifies a different image or binding'
    if entry['instruction_sha256'] != instruction_digest(insns):
        return None, 'hand comparison instructions changed'
    dependencies = json.loads(entry['source_files'])
    if not dependencies or (row['file'] and row['file'] not in dependencies):
        return None, 'hand comparison lacks the source invocation dependency'
    if not row['file'] and entry['outcome'] != 'not established':
        return None, 'a missing source invocation cannot establish equality or a correction'
    for path, digest in dependencies.items():
        source = root / path
        if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            return None, 'hand comparison source changed: ' + path
    return entry['outcome'], entry['reason']


def hx(n):
    return f'0x{n:08x}'


def listing(text, wanted=None):
    """Parse local objdump AT&T output; preserve every non-padding instruction."""
    funcs, current = {}, None
    for line in text.splitlines() if isinstance(text, str) else text:
        m = gc.LABEL_RE.match(line.strip())
        if m:
            a = int(m[1], 16)
            current = funcs.setdefault(a, []) if wanted is None or a in wanted else None
        elif current is not None:
            m = gc.INSN_RE.match(line)
            if m and m[2] not in ('nop', 'nopl', 'nopw'):
                current.append(gc.Insn(int(m[1], 16), m[2], m[3]))
    return funcs


class Unknown(ValueError):
    pass


def const(n):
    return ('constant', n)


def address(base, offset=0):
    if base and base[0] == 'address':
        return ('address', base[1], base[2] + offset)
    return ('address', base, offset)


def signed(n):
    return n - 0x100000000 if n >= 0x80000000 else n


def condition(mn, flags, floating=False):
    if flags is None:
        raise Unknown('condition with unknown flags')
    a, b = flags
    op = mn.removeprefix('cmov').removeprefix('set').removeprefix('j')
    if op.endswith('l') and op not in ('l', 'nl'):
        op = op[:-1]
    if op in ('s', 'ns') and b != const(0):
        raise Unknown('sign-flag condition after a nonzero comparison')
    ops = {'e': '==', 'z': '==', 'ne': '!=', 'nz': '!=', 'l': '<', 'le': '<=',
           'g': '>', 'ge': '>=', 'b': 'u<', 'be': 'u<=', 'a': 'u>', 'ae': 'u>='}
    ops.update(s='<', ns='>=')
    if op in ('p', 'np'):
        if not floating:
            raise Unknown('integer parity condition')
        return ('condition', 'unordered' if op == 'p' else 'ordered', a, b)
    if op not in ops:
        raise Unknown('unsupported condition ' + mn)
    op = ops[op]
    if floating:
        if op not in ('==', '!='):
            raise Unknown('floating relation ' + op)
        return ('condition', 'float' + op, a, b)
    if a and b and a[0] == b[0] == 'constant':
        x, y = a[1], b[1]
        if not op.startswith('u'):
            x, y = signed(x), signed(y)
        return {'==': x == y, '!=': x != y, '<': x < y, '<=': x <= y,
                '>': x > y, '>=': x >= y}[op.removeprefix('u')]
    return ('condition', op, a, b)


def converted(kind, value):
    return (kind, value)


def simplify(value):
    if not isinstance(value, tuple):
        return value
    value = tuple(simplify(v) for v in value)
    if value[0] == 'or' and all(v and v[0] == 'boolean' for v in value[1:]):
        a, b = value[1][1], value[2][1]
        if a[2:] == b[2:] and {a[1], b[1]} == {'unordered', 'float!='}:
            x, y = a[2:]
            if x == const(0): return ('float_to_bool', y)
            if y == const(0): return ('float_to_bool', x)
    if value[0] == 'boolean' and value[1][1] == '!=' and value[1][3] == const(0):
        return ('int_to_bool', value[1][2])
    return value


class Machine:
    """Small fail-closed interpreter for generated executors and scalar leaves.

    It follows argc tests exactly and forks data-dependent branches. All reachable
    instructions must be supported. It never treats an unknown call as plumbing.
    """
    def __init__(self, insns, argc, types, receivers=(), leaf=False, constants=None, params=None):
        self.insns = insns
        self.index = {i.addr: k for k, i in enumerate(insns)}
        self.receivers = set(receivers)
        self.regs = {}
        self.memory = {}
        self.effects = []
        self.flags = None
        self.floating_flags = False
        self.floats = []
        self.argc, self.types, self.leaf = argc, types, leaf
        self.constants = constants or {}
        self.params = params or {}
        self.constraints = []
        self.visited = set()
        self.k = 0
        self.frame_active = True

    def mem(self, op):
        m = gc.parse_mem(op)
        if m:
            off, base, idx = m
            if idx and idx != '%eiz':
                raise Unknown('indexed memory ' + op)
            if base in ('%esp', '%ebp'):
                if base == '%ebp' and not self.frame_active:
                    raise Unknown('frame access after frame restoration')
                return ('stack', base, off)
            value = self.regs.get(base)
            if value is None:
                raise Unknown('unknown memory base ' + op)
            return address(value, off)
        if re.fullmatch('0x[0-9a-f]+', op):
            return ('absolute', int(op, 16))
        raise Unknown('unsupported operand ' + op)

    def read(self, op, width=4):
        if op.startswith('$'):
            return const(gc.imm(op))
        if op in self.regs:
            return self.regs[op]
        if op.startswith('%'):
            if op in gc.REG8:
                v = self.regs.get(gc.REG8[op])
                return v[2] if v and v[0] == 'partial-register' else v
            return None
        loc = self.mem(op)
        if loc in self.params:
            return self.params[loc]
        if loc == ('stack', '%ebp', 8):
            return ('receiver',) if self.leaf else ('console',)
        if self.leaf and loc == ('stack', '%ebp', 12):
            return ('argument', 0, 0, width)
        if loc in self.memory:
            return self.memory[loc]
        if loc[0] == 'stack':
            return ('saved', loc)
        if loc[0] == 'absolute':
            return ('global', loc[1])
        _, base, off = loc
        if base == ('console',):
            if off == 0x20:
                return const(self.argc)
            if 0x24 <= off < 0x4c and off % 4 == 0:
                return ('argument_pointer', (off - 0x24) // 4)
            raise Unknown('unexpected console load ' + hex(off))
        if base and base[0] == 'argument_pointer':
            return ('argument', base[1], off, width)
        return ('load', loc, width)

    def write(self, op, value, width=4):
        value = simplify(value)
        if op.startswith('%'):
            if op not in gc.REG32 and op not in gc.REG8 and not re.fullmatch(r'%xmm[0-7]', op):
                raise Unknown('unsupported register write ' + op)
            if op in gc.REG8:
                reg = gc.REG8[op]
                self.regs[reg] = ('partial-register', self.regs.get(reg), value)
            else:
                self.regs[op] = value
            return
        loc = self.mem(op)
        if loc[0] == 'stack':
            self.memory[loc] = value
        elif loc[0] == 'address' and loc[1] == ('console',):
            if loc[2] == 0xa0 and width == 1 and value in (const(0), const(1)):
                self.effects.append(('result_flag', value))
            elif loc[2] >= 0xa2:
                self.effects.append(('result', loc[2], width, value))
            else:
                raise Unknown('unexpected console store')
        else:
            self.effects.append(('store', loc, width, value))

    def jump(self, target):
        if target not in self.index:
            raise Unknown('branch outside function')
        self.k = self.index[target]

    def run(self):
        pending, complete = [self], []
        while pending:
            s = pending.pop()
            while s.k < len(s.insns):
                i = s.insns[s.k]
                if i.addr in s.visited:
                    raise Unknown('loop')
                s.visited.add(i.addr)
                s.k += 1
                mn, ops = i.mn, i.ops
                width = 1 if mn in ('movb', 'movzbl', 'movsbl') else 2 if mn in ('movw', 'movzwl') else 4
                if mn in ('pushl', 'popl', 'leave', 'leave32'):
                    if ops and ops[0] != '%ebp':
                        raise Unknown('unsupported push/pop ' + ops[0])
                    if mn in ('popl', 'leave', 'leave32'):
                        s.frame_active = False
                    continue
                if mn in ('retl', 'ret'):
                    complete.append(s)
                    break
                if mn in ('movl', 'movb', 'movw', 'movzbl', 'movzwl', 'movss', 'movsbl'):
                    if ops[-1] in ('%esp', '%ebp'):
                        if ops not in (['%esp', '%ebp'], ['%ebp', '%esp']):
                            raise Unknown('stack pointer change')
                        if ops == ['%esp', '%ebp']:
                            s.frame_active = True
                        continue
                    v = s.read(ops[0], width)
                    # movsx's sign extension is observable; do not erase it.
                    if mn == 'movsbl':
                        v = ('sign-extend-byte', v)
                    s.write(ops[1], v, width)
                elif mn == 'leal':
                    padding = re.fullmatch(r'\((%e\w+)(?:,%eiz)?\)', ops[0])
                    if padding and padding[1] == ops[1]:
                        continue  # emitted alignment padding
                    loc = s.mem(ops[0])
                    s.write(ops[1], loc)
                elif mn in ('flds', 'fldl', 'fildl'):
                    v = s.read(ops[0], 8 if mn == 'fldl' else 4)
                    if v and v[0] == 'global' and mn == 'flds' and v[1] in s.constants:
                        v = const(s.constants[v[1]])
                    s.floats.insert(0, converted('int_to_float', v) if mn == 'fildl' else v)
                elif mn in ('fstps', 'fsts', 'fstpl', 'fstl'):
                    if not s.floats:
                        raise Unknown('unknown x87 input')
                    s.write(ops[0], s.floats[0], 8 if mn.endswith('l') else 4)
                    if mn.startswith('fstp'):
                        s.floats.pop(0)
                elif mn == 'fldz':
                    s.floats.insert(0, const(0))
                elif mn == 'cvtsi2ss':
                    s.write(ops[1], converted('int_to_float', s.read(ops[0])))
                elif mn == 'ucomiss':
                    v = s.read(ops[0])
                    if v and v[0] == 'global' and v[1] in s.constants:
                        v = const(s.constants[v[1]])
                    s.flags = (s.read(ops[1]), v)
                    s.floating_flags = True
                elif mn == 'fucompi' and ops == ['%st(1)', '%st'] and len(s.floats) >= 2:
                    s.flags = (s.floats[0], s.floats[1])
                    s.floating_flags = True
                    s.floats.pop(0)
                elif mn == 'fstp' and ops == ['%st(0)'] and s.floats:
                    s.floats.pop(0)
                elif mn == 'orb':
                    a, b = s.read(ops[0]), s.read(ops[1])
                    s.write(ops[1], ('or', a, b), 1)
                    s.flags = None
                elif mn in ('testl', 'testb') and ops[0] == ops[1]:
                    s.flags = (s.read(ops[0]), const(0))
                    s.floating_flags = False
                elif mn in ('cmpl', 'cmpb'):
                    s.flags = (s.read(ops[1]), s.read(ops[0]))
                    s.floating_flags = False
                elif mn == 'xorl' and ops[0] == ops[1]:
                    s.write(ops[1], const(0)); s.flags = (const(0), const(0))
                    s.floating_flags = False
                elif mn in ('decl', 'incl', 'addl', 'subl'):
                    if ops[-1] == '%esp':
                        if mn not in ('addl', 'subl') or not ops[0].startswith('$'):
                            raise Unknown('unknown stack adjustment')
                        continue
                    v = s.read(ops[-1])
                    n = -1 if mn == 'decl' else 1 if mn == 'incl' else gc.imm(ops[0])
                    if v is None or v[0] != 'constant' or n is None:
                        raise Unknown('arithmetic on nonconstant ' + mn)
                    if mn == 'subl':
                        n = -n
                    v = const((v[1] + n) & 0xffffffff)
                    s.write(ops[-1], v); s.flags = (v, const(0))
                    s.floating_flags = False
                elif mn == 'jmp':
                    s.jump(i.target)
                elif mn.startswith(('j', 'cmov')):
                    c = condition(mn, s.flags, s.floating_flags)
                    if isinstance(c, bool):
                        if c:
                            if mn.startswith('cmov'):
                                s.write(ops[1], s.read(ops[0]))
                            else:
                                s.jump(i.target)
                    else:
                        other = copy.copy(s)
                        other.regs = s.regs.copy()
                        other.memory = s.memory.copy()
                        other.effects = s.effects.copy()
                        other.floats = s.floats.copy()
                        other.constraints = s.constraints.copy()
                        other.visited = s.visited.copy()
                        s.constraints.append((c, False))
                        other.constraints.append((c, True))
                        if mn.startswith('cmov'):
                            other.write(ops[1], other.read(ops[0]))
                        else:
                            other.jump(i.target)
                        pending.append(other)
                        if len(pending) + len(complete) > 64:
                            raise Unknown('path limit')
                elif mn.startswith('set'):
                    c = condition(mn, s.flags, s.floating_flags)
                    s.write(ops[0], const(int(c)) if isinstance(c, bool) else ('boolean', c), 1)
                elif mn == 'calll':
                    args = [s.memory.get(('stack', '%esp', k)) for k in range(0, 24, 4)]
                    if i.target in s.receivers:
                        s.effects.append(('receiver_call', i.target))
                        ret = ('receiver',)
                    else:
                        target = hx(i.target) if i.target is not None else i.text
                        s.effects.append(('call', target, i.tsym or '', args))
                        ret = ('call_result', target)
                    for r in ('%eax', '%ecx', '%edx', '%xmm0'):
                        s.regs.pop(r, None)
                    s.regs['%eax'] = ret
                    s.floats = [ret]
                    s.flags = None
                else:
                    raise Unknown('unsupported instruction ' + mn + ' at ' + hx(i.addr))
            else:
                raise Unknown('function falls through')
        return complete


def plain_location(loc):
    return (loc and loc[0] == 'address' and loc[1] and
            loc[1][0] in ('receiver', 'global'))


def interval(constraints, arg, unsigned=False):
    low, high = (0, 0xffffffff) if unsigned else (-0x80000000, 0x7fffffff)
    for (_, op, a, b), taken in constraints:
        if op.startswith('u') != unsigned and op not in ('==', '!='):
            raise Unknown('mixed signed/unsigned range relations')
        op = op.removeprefix('u')
        if a == arg and b and b[0] == 'constant':
            n = b[1] if unsigned else signed(b[1])
        elif b == arg and a and a[0] == 'constant':
            n = a[1] if unsigned else signed(a[1])
            op = {'<': '>', '>': '<', '<=': '>=', '>=': '<='}.get(op, op)
        else:
            raise Unknown('branch does not compare the stored argument with a bound')
        if not taken:
            op = {'<': '>=', '>': '<=', '<=': '>', '>=': '<', '==': '!=', '!=': '=='}.get(op, op)
        if op == '<': high = min(high, n - 1)
        elif op == '<=': high = min(high, n)
        elif op == '>': low = max(low, n + 1)
        elif op == '>=': low = max(low, n)
        elif op == '==': low, high = max(low, n), min(high, n)
        else: raise Unknown('unsupported range relation ' + op)
    return low, high


def summarize(paths, form):
    for p in paths:
        bound = False
        selectors = 0
        for e in p.effects:
            if e[0] == 'receiver_call':
                selectors += 1
                if bound or selectors > 1:
                    raise Unknown('additional receiver selection call')
            elif e[0] in ('store', 'call', 'result'):
                bound = True
    effects = [[e for e in p.effects if e[0] not in ('result_flag', 'receiver_call')] for p in paths]
    if all(len(es) == 1 and es[0][0] == 'store' for es in effects):
        stores = [es[0] for es in effects]
        loc, width = stores[0][1:3]
        if not plain_location(loc) or any(e[1:3] != (loc, width) for e in stores):
            raise Unknown('store receiver/width differs across paths')
        values = [e[3] for e in stores]
        if any(v is None for v in values):
            raise Unknown('unknown stored value')
        if all(not p.constraints for p in paths) and len(set(values)) == 1:
            v = values[0]
            conversion = 'unchanged'
            if v[0] == 'int_to_bool':
                conversion, v = 'bool-from-integer', v[1]
            if v[0] == 'constant':
                return dict(kind='other', reason='constant receiver store; input is ignored',
                            constant_store=dict(offset=hex(loc[2]), width=width, value=v[1]))
            if v[0] != 'argument':
                raise Unknown('store does not copy an argument unchanged')
            if v[3] != width and conversion == 'unchanged':
                raise Unknown('argument/store widths differ')
            return dict(kind='plain-store', offset=hex(loc[2]), width=width, value=v,
                        conversion=conversion, unchanged=conversion == 'unchanged')
        arg = next((v for v in values if v[0] == 'argument'), None)
        if arg is None:
            raise Unknown('conditional store with no unchanged arm')
        if width != 4 or arg[3] != 4:
            raise Unknown('range is not a 32-bit integer operation')
        unsigned = any(c[0][1].startswith('u') for p in paths for c in p.constraints)
        domain = (0, 0xffffffff) if unsigned else (-0x80000000, 0x7fffffff)
        segments = sorted((interval(p.constraints, arg, unsigned), v) for p, v in zip(paths, values))
        segments = [(bounds, v) for bounds, v in segments if bounds[0] <= bounds[1]]
        if not segments or segments[0][0][0] != domain[0] or segments[-1][0][1] != domain[1]:
            raise Unknown('range paths do not cover input domain')
        if any(a[0][1] + 1 != b[0][0] for a, b in zip(segments, segments[1:])):
            raise Unknown('range paths overlap or have gaps')
        constants = [v[1] if unsigned else signed(v[1]) for _, v in segments if v[0] == 'constant']
        if len(constants) != 2:
            raise Unknown('not a two-bound clamp')
        lo, hi = sorted(constants)
        for (a, b), v in segments:
            if v == arg:
                if a < lo or b > hi:
                    raise Unknown('unchanged range exceeds clamp bounds')
            elif v == const(lo & 0xffffffff):
                if b > lo: raise Unknown('lower replacement inside input range')
            elif v == const(hi & 0xffffffff):
                if a < hi: raise Unknown('upper replacement inside input range')
            else: raise Unknown('different conditional replacement')
        return dict(kind='range-store', offset=hex(loc[2]), width=width, value=arg,
                    bounds=[lo, hi], inclusive=True, signed=not unsigned, outside='clamp', unchanged=False)
    if len(paths) != 1 or paths[0].constraints:
        raise Unknown('data-dependent control flow')
    es = effects[0]
    if len(es) > 1 and all(e[0] == 'store' and plain_location(e[1]) and e[2] == 4 for e in es):
        base, offset = es[0][1][1:]
        if all(e[1] == address(base, offset + 4 * n) and e[3] == ('argument', 0, 4 * n, 4)
               for n, e in enumerate(es)):
            return dict(kind='other', reason='several receiver stores (unchanged aggregate copy)',
                        aggregate_copy=dict(offset=hex(offset), bytes=4 * len(es), unchanged=True))
    if form == 'get' and len(es) > 1 and all(e[0] == 'result' and e[2] == 4 for e in es):
        ordered = sorted(es, key=lambda e: e[1])
        values = [e[3] for e in ordered]
        if all(v and v[0] == 'load' and plain_location(v[1]) and v[2] == 4 for v in values):
            base, offset = values[0][1][1:]
            start = ordered[0][1]
            if all(v[1] == address(base, offset + 4 * n) and e[1] == start + 4 * n
                   for n, (e, v) in enumerate(zip(ordered, values))):
                return dict(kind='other', reason='several result stores (unchanged aggregate copy)',
                            aggregate_copy=dict(offset=hex(offset), bytes=4 * len(es), unchanged=True))
    if form == 'get' and len(es) == 1 and es[0][0] == 'result':
        v = es[0][3]
        if v and v[0] == 'load' and plain_location(v[1]):
            return dict(kind='plain-load', offset=hex(v[1][2]), width=v[2], value=v)
        if v and v[0] == 'constant':
            return dict(kind='other', reason='constant result', constant_result=v[1])
        raise Unknown('result is not a receiver field load')
    if not es:
        return dict(kind='other', reason='no bound operation; input is ignored')
    calls = [e for e in es if e[0] == 'call']
    if len(calls) == 1 and all(e[0] in ('call', 'result') for e in es):
        _, target, symbol, args = calls[0]
        if not target.startswith('0x'):
            return dict(kind='other', reason='virtual/indirect call', target=target, outgoing_stack=args,
                        results=[e for e in es if e[0] == 'result'])
        return dict(kind='call', target=target, symbol=symbol, outgoing_stack=args,
                    results=[e for e in es if e[0] == 'result'])
    raise Unknown('several stores, calls, or unsupported result effects')


def classify(insns, form, types=(), receivers=(), leaf=False, constants=None, argc=None):
    try:
        if not insns:
            raise Unknown('missing executor instructions')
        if not leaf and [(i.mn, i.ops) for i in insns[:2]] != [('pushl', ['%ebp']), ('movl', ['%esp', '%ebp'])]:
            raise Unknown('unsupported executor frame setup')
        paths = Machine(insns, (0 if form == 'get' else 1) if argc is None else argc,
                        types, receivers, leaf, constants).run()
        if leaf and form == 'get':
            # A scalar leaf materializes its result in eax or st(0).
            for p in paths:
                p.effects.append(('result', 0, 4, p.floats[0] if p.floats else p.regs.get('%eax')))
        result = summarize(paths, form)
        result['receivers'] = sorted({hx(e[1]) for p in paths for e in p.effects if e[0] == 'receiver_call'})
        result['result_flags'] = sorted({e[1][1] for p in paths for e in p.effects if e[0] == 'result_flag'})
        return result
    except Unknown as error:
        result = dict(kind='other', reason=str(error))
        if 'paths' in locals():
            result['paths'] = [{'conditions': p.constraints, 'effects': p.effects} for p in paths]
        return result


def range_hook(insns):
    """Classify a separate checkObjectRange(true) integer clamp, not its executor."""
    try:
        if not insns:
            raise Unknown('missing range hook instructions')
        paths = Machine(insns, 1, (), params={('stack', '%ebp', 12): const(1)}).run()
        arg = ('argument', 0, 0, 4)
        for p in paths:
            if p.regs.get('%eax') != const(0):
                raise Unknown('range hook may report a rejection')
            es = [e for e in p.effects if e[0] != 'result_flag']
            loc = address(('argument_pointer', 0))
            if len(es) > 1 or es and (es[0][0] != 'store' or es[0][1] != loc or es[0][2] != 4):
                raise Unknown('range hook has additional effects')
            p.effects = [('store', address(('receiver',)), 4, es[0][3] if es else arg)]
        result = summarize(paths, 'set')
        if result['kind'] != 'range-store':
            raise Unknown('not a two-bound integer clamp')
        result.pop('offset')
        result.update(kind='argument-clamp', mode='checkObjectRange(true)', returns=False)
        return result
    except Unknown as error:
        return dict(kind='other', reason=str(error))


def render(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'))


def csv_text(rows):
    out = io.StringIO()
    w = csv.DictWriter(out, FIELDS, lineterminator='\n')
    w.writeheader(); w.writerows(rows)
    return out.getvalue()


def source_description(site):
    """Expose source operations, without treating the macro spelling as proof."""
    if not site:
        return {}, {}
    a, macro = site['args'], site['macro']
    if macro in ('BF2_CONSOLE_FIELD', 'BF2_CONSOLE_FIELD_RANGED'):
        get = dict(kind='field', type=a[1], receiver=a[2], member=a[3])
        set_ = dict(get, operation='assign')
    elif macro in ('BF2_SV_FIELD', 'BF2_AI_PLUGIN_FIELD', 'BF2_AI_WEAPON_FIELD'):
        get = dict(kind='field', type=a[1], receiver='ServerSettings' if macro == 'BF2_SV_FIELD' else
                   a[2] if macro == 'BF2_AI_PLUGIN_FIELD' else 'WeaponTemplate', member=a[-1])
        set_ = dict(get, operation='assign')
    elif macro == 'BF2_SV_CLAMPED':
        get = dict(kind='field', type=a[1], receiver='ServerSettings', member=a[2])
        set_ = dict(get, operation='signed-integer-clamp-assign', bounds=a[3:5], inclusive=True)
    elif macro == 'BF2_CONSOLE_PROPERTY_STATIC':
        get = dict(kind='expression', type=a[1], expression=a[2])
        set_ = dict(kind='call', type=a[1], expression=a[3])
    elif macro == 'BF2_CONSOLE_PROPERTY_READONLY':
        get = dict(kind='expression', type=a[1], receiver=a[2], expression=a[3])
        set_ = dict(kind='not-applicable', reason='read-only property')
    elif macro.startswith('BF2_CONSOLE_PROPERTY_SETONLY'):
        get = dict(kind='not-applicable', reason='set-only property')
        set_ = dict(kind='call', type=a[1], receiver=a[2], expression=a[3])
    elif macro.startswith('BF2_CONSOLE_PROPERTY'):
        member_pair = macro in ('BF2_CONSOLE_PROPERTY', 'BF2_CONSOLE_PROPERTY_RANGED', 'BF2_CONSOLE_PROPERTY_RANGE_INFO')
        get = dict(kind='expression', type=a[1], receiver=a[2], expression=a[4] if
                   member_pair else a[3])
        set_ = dict(kind='call', type=a[1], expression=a[3] if member_pair else a[4])
    elif macro.startswith('BF2_CONSOLE_METHOD_'):
        shape = site.get('shape', {})
        set_ = dict(kind='method', target=a[1], signature=shape, arguments=a)
        get = dict(kind='not-applicable', reason='method binding')
    elif macro == 'BF2_CONSOLE_GETSET_1':
        get = dict(kind='format-expression', type='std::string', expression=a[3])
        set_ = dict(kind='call', type=a[1], expression=a[4], result='std::string', result_flag=True)
    else:
        get = dict(kind='binding', macro=macro, arguments=a)
        set_ = get.copy()
    if macro in ('BF2_CONSOLE_FIELD', 'BF2_CONSOLE_PROPERTY', 'BF2_CONSOLE_PROPERTY_FN',
                 'BF2_CONSOLE_PROPERTY_FN_NAMED', 'BF2_CONSOLE_PROPERTY_FN_VALUE',
                 'BF2_CONSOLE_PROPERTY_FN_RANGED', 'BF2_CONSOLE_PROPERTY_FN_RANGED_FLOAT',
                 'BF2_CONSOLE_PROPERTY_SETONLY', 'BF2_CONSOLE_GETSET_1',
                 'BF2_CONSOLE_METHOD_2_3_RET_ACTIVE', 'BF2_CONSOLE_METHOD_3_4_RET_ACTIVE',
                 'BF2_CONSOLE_METHOD_3_5_RET_ACTIVE', 'BF2_CONSOLE_METHOD_1_2_ACTIVE',
                 'BF2_CONSOLE_METHOD_1_2_RET_ACTIVE', 'BF2_CONSOLE_METHOD_1_2_DISCARD_ACTIVE',
                 'BF2_CONSOLE_METHOD_2_3_ACTIVE', 'BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE') or re.fullmatch(
                     r'BF2_CONSOLE_METHOD_[1-5](?:_(?:RET|STATIC|ACTIVE))*', macro):
        set_['input_snapshot'] = 'copy before SET flag and receiver selection'
    if 'RANGED' in macro:
        set_['range_arguments'] = a[4:-1] if macro == 'BF2_CONSOLE_FIELD_RANGED' else a[5:-1]
    return set_, get


def asserted_field_offset(code, cls, member, offset):
    """Use an ELF comment as an offset comparison only with a matching assertion."""
    if offset is None:
        return None
    assertion = re.search(r'\bstatic_assert\s*\(\s*offsetof\s*\(\s*(?:\w+::)*'
        + re.escape(cls) + r'\s*,\s*' + re.escape(member)
        + r'\s*\)\s*==\s*(0x[0-9a-fA-F]+|\d+)\s*[,)]', code)
    return offset if assertion and int(assertion[1], 0) == offset else None


class Source:
    """Current scalar bodies, declarations and asserted ELF-labelled offsets.

    Unattested offsets are deliberately absent: type/width comparisons are useful
    on the native ports without pretending that their layouts are the ELF ABI.
    """
    def __init__(self, sites, cache):
        self.methods = collections.defaultdict(list)
        self.fields = collections.defaultdict(list)
        self.returns = collections.defaultdict(set)
        self.selectors = {}
        self.bases = collections.defaultdict(list)
        self.contracts = {path: (ROOT / path).is_file() and
                               hashlib.sha256((ROOT / path).read_bytes()).hexdigest() == digest
                          for path, digest in MACRO_CONTRACTS.items()}
        wanted = set()
        for s in sites:
            if s['macro'] == 'BF2_CONSOLE_PROPERTY':
                wanted.update(s['args'][3:5])
            wanted.update(re.findall(r'\b(\w+)\s*\(', ' '.join(s['args'])))
            wanted.update(a.split('::')[-1] for a in s['args'] if re.fullmatch(r'[\w:]+', a))
        parser = ledger.cached_parser(str(cache))
        for path in ledger.source_files():
            if '/External/' in path:
                continue
            raw = (ROOT / path).read_text(errors='replace')
            if wanted & set(re.findall(r'\b\w+(?=\s*\()', raw)):
                lines = raw.splitlines()
                for d in ledger.parse_source(path, parser)[0]:
                    line = lines[d['line'] - 1] if d['line'] <= len(lines) else ''
                    ret = re.search(r'\b([\w:]+(?:\s*[*&])?)\s+' + re.escape(d['qual']) + r'\s*\(', line)
                    d['declared_return_type'] = ret[1].strip() if ret else None
                    self.methods[d['comps'][-1]].append(d)
                code, _ = be.srv.bl.blank_code(raw)
                for m in re.finditer(r'\b([\w:]+)\s*\*\s*([\w:]+)\s*\(([^;{}]*)\)\s*\{', code):
                    self.returns[(path, m[2])].add(m[1].split('::')[-1])
                    if m[3].strip() not in ('', 'void'):
                        continue
                    end = be.srv.bl.find_matching(code, m.end() - 1, '{', '}')
                    body = code[m.end():end].strip()
                    ret = re.fullmatch(r'return\s+(.+);', body, re.S)
                    key = path, m[2]
                    valid = bool(ret and self.selector_expression(ret[1], m[1].split('::')[-1]))
                    self.selectors[key] = self.selectors.get(key, True) and valid
            # Keep the raw comment text inside each exact class definition.
            code, _ = be.srv.bl.blank_code(raw)
            for m in re.finditer(r'\b(?:class|struct)\s+(\w+)\b[^;{]*\{', code):
                end = be.srv.bl.find_matching(code, m.end() - 1, '{', '}')
                head = code[m.start():m.end()]
                if ':' in head:
                    self.bases[m[1]].extend(re.findall(r'(?:public|protected|private)\s+([\w:]+)', head))
                depth = 0
                for line, clean in zip(raw[m.end():end].splitlines(), code[m.end():end].splitlines()):
                    fm = re.fullmatch(r'\s*([\w:]+(?:\s+(?:char|int|long|short))*)\s+'
                                      r'(m_\w+(?:\[[\w\s]+\])?(?:\s*,\s*m_\w+(?:\[[\w\s]+\])?)*)\s*;\s*', clean)
                    off = re.search(r'ELF\s*\+?(0x[0-9a-fA-F]+)', line)
                    if fm and depth == 0:
                        names = [name.strip() for name in fm[2].split(',')]
                        for name in names:
                            member = re.fullmatch(r'(m_\w+)(\[[\w\s]+\])?', name)
                            offset = int(off[1], 16) if off and len(names) == 1 else None
                            self.fields[(m[1], member[1])].append(dict(type=fm[1],
                                offset=asserted_field_offset(code, m[1], member[1], offset),
                                file=path, declaration=line.strip(), array=bool(member[2])))
                    depth += clean.count('{') - clean.count('}')

    def field(self, cls, member, seen=()):
        if cls in seen:
            return []
        own = self.fields.get((cls, member), [])
        if own:
            return own
        # A base member's offset is relative to that base, not necessarily cls.
        return [dict(f, offset=None) for base in getattr(self, 'bases', {}).get(cls, [])
                for f in self.field(base.split('::')[-1], member, (*seen, cls))]

    def function(self, name, site):
        parts = name.split('::')
        ds = [d for d in self.methods.get(parts[-1], []) if
              len(parts) == 1 or d['comps'][-len(parts):] == parts]
        local = [d for d in ds if d['file'] == site['file']]
        ds = local or ds
        return ds[0] if len(ds) == 1 else None

    def expression_field(self, expression, site, depth=0):
        """Resolve only single-expression forwarding; never drop extra statements."""
        if depth > 6:
            return None
        m = re.fullmatch(r'(.+)->(m_\w+(?:\[\d+\])?)', expression.strip())
        if m:
            receiver = self.receiver(dict(site, macro='BF2_CONSOLE_FIELD', args=['', '', m[1]]))
            return (receiver, m[2]) if receiver else None
        m = re.fullmatch(r'([\w:]+)\(\)', expression.strip())
        if not m:
            return None
        d = self.function(m[1], site)
        if not d or d['nparams'] != 0 or canonical_type(d['declared_return_type']) != canonical_type(site['args'][1]):
            return None
        body = be.srv.bl.blank_code(d['body'])[0]
        ret = re.fullmatch(r'\{\s*return\s+(.+?);\s*\}', body, re.S)
        if not ret:
            return None
        return self.expression_field(ret[1].strip(), dict(site, file=d['file']), depth + 1)

    def function_pair(self, site):
        a = site['args']
        setter = self.function(a[4], site)
        if not setter or setter['nparams'] != 1 or canonical_type(setter['types'][0]) != canonical_type(a[1]):
            return None, 'source function setter signature is ambiguous or needs conversion analysis'
        param = re.search(r'(\w+)\s*$', setter['params'])
        body = be.srv.bl.blank_code(setter['body'])[0]
        sm = re.fullmatch(r'\{\s*(.+?)\s*=\s*(\w+)\s*;\s*\}', body, re.S)
        if not sm or not param or sm[2] != param[1] or setter['declared_return_type'] != 'void':
            return None, 'source function setter is not a single unchanged assignment'
        sf = self.expression_field(sm[1], dict(site, file=setter['file']))
        gf = self.expression_field(a[3], site)
        if sf is None or gf is None or sf != gf:
            return None, 'source function assignment and getter do not resolve to one field'
        cls, member = sf
        pair, why = self.scalar_pair(dict(site, macro='BF2_CONSOLE_FIELD', resolved_receiver=cls,
            args=[a[0], a[1], 'static_cast<' + cls + '*>(nullptr)', member, a[-1]]))
        if pair:
            pair['bodies'] = [f"{setter['file']}:{setter['line']}"]
            if pair['width'] > 4:
                pair['input_snapshot'] = True
        return pair, why

    def receiver(self, site):
        a = site['args']
        if 'resolved_receiver' in site:
            return site['resolved_receiver']
        if site['macro'].startswith('BF2_SV_'):
            return 'ServerSettings'
        if site['macro'] == 'BF2_AI_PLUGIN_FIELD':
            return a[2]
        if site['macro'] == 'BF2_AI_WEAPON_FIELD':
            return 'WeaponTemplate'
        expr = a[2] if site['macro'].startswith('BF2_CONSOLE_') and len(a) > 2 else ''
        cast = re.search(r'static_cast\s*<\s*([\w:]+)\s*\*', expr)
        if cast:
            cls = cast[1].split('::')[-1]
            return cls if self.selector_expression(expr, cls) else None
        name = re.match(r'\s*(\w+)\s*\(', expr)
        types = self.returns.get((site['file'], name[1]), set()) if name else set()
        if name and not getattr(self, 'selectors', {}).get((site['file'], name[1]), False):
            return None
        return next(iter(types)) if len(types) == 1 else None

    @staticmethod
    def selector_expression(expr, cls):
        expr = re.sub(r'\s+', '', expr)
        return bool(re.fullmatch(r'static_cast<(?:[\w]+::)*' + re.escape(cls) + r'\*>\('
            r'getActiveTemplate(?:Component)?\((?:IID_\w+,)?CID_' + re.escape(cls) + r'\)\)', expr))

    def scalar_pair(self, site):
        for path, valid in getattr(self, 'contracts', {}).items():
            if not valid and (path.endswith('ConsoleObjectMacro.h') or site and site['file'] == path):
                return None, 'source macro implementation changed and needs inspection: ' + path
        fields = ('BF2_CONSOLE_FIELD', 'BF2_CONSOLE_FIELD_RANGED', 'BF2_SV_FIELD',
                  'BF2_AI_PLUGIN_FIELD', 'BF2_AI_WEAPON_FIELD', 'BF2_SV_CLAMPED')
        properties = ('BF2_CONSOLE_PROPERTY', 'BF2_CONSOLE_PROPERTY_RANGED', 'BF2_CONSOLE_PROPERTY_RANGE_INFO')
        if site and site['macro'] in ('BF2_CONSOLE_PROPERTY_FN', 'BF2_CONSOLE_PROPERTY_FN_NAMED',
                                     'BF2_CONSOLE_PROPERTY_FN_VALUE'):
            return self.function_pair(site)
        if not site or site['macro'] not in fields + properties:
            return None, 'source operation is not a supported scalar pair'
        a = site['args']
        cls = self.receiver(site)
        if not cls:
            return None, 'source receiver type is not established'
        locators = []
        if site['macro'] in fields:
            member = a[4] if site['macro'] == 'BF2_AI_PLUGIN_FIELD' else a[2] if site['macro'].startswith(('BF2_SV_', 'BF2_AI_WEAPON')) else a[3]
        else:
            sets = [d for d in self.methods[a[3]] if d['comps'][-2:] == [cls, a[3]]]
            gets = [d for d in self.methods[a[4]] if d['comps'][-2:] == [cls, a[4]]]
            if len(sets) != 1 or len(gets) != 1:
                return None, 'source setter/getter body is ambiguous or unavailable'
            setter, getter = sets[0], gets[0]
            sb = be.srv.bl.blank_code(setter['body'])[0]
            gb = be.srv.bl.blank_code(getter['body'])[0]
            sm = re.fullmatch(r'\{\s*(m_\w+(?:\[\d+\])?)\s*=\s*(\w+)\s*;\s*\}', sb)
            gm = re.fullmatch(r'\{\s*return\s+(m_\w+(?:\[\d+\])?)\s*;\s*\}', gb)
            param = re.search(r'(\w+)\s*$', setter['params'])
            if not sm or not gm or sm[1] != gm[1] or not param or sm[2] != param[1]:
                return None, 'source setter/getter is not a plain scalar pair'
            if tuple(canonical_type(t) for t in setter['types']) != (canonical_type(a[1]),):
                return None, 'source setter parameter needs conversion analysis'
            if setter['declared_return_type'] != 'void' or canonical_type(getter['declared_return_type']) != canonical_type(a[1]) or getter['nparams'] != 0:
                return None, 'source accessor return type needs conversion analysis'
            member = sm[1]
            locators = [f"{d['file']}:{d['line']}" for d in (setter, getter)]
        component = re.fullmatch(r'(m_\w+)\.([xyz])', member)
        indexed = re.fullmatch(r'(m_\w+)\[(\d+)\]', member)
        fs = self.field(cls, indexed[1] if indexed else component[1] if component else member)
        if len(fs) != 1 or bool(fs[0]['array']) != bool(indexed):
            return None, 'source scalar member declaration is ambiguous or unavailable'
        f = fs[0]
        if component:
            components = {'Vec2': 'xy', 'Vec3': 'xyz'}.get(canonical_type(f['type']), '')
            if component[2] not in components:
                return None, 'source component layout is not established'
            f = dict(f, type='float', offset=f['offset'] + 4 * components.index(component[2])
                     if f['offset'] is not None else None)
        if canonical_type(f['type']) != canonical_type(a[1]):
            return None, 'source field and console types need conversion analysis'
        width = {'bool': 1, 'int': 4, 'float': 4, 'unsigned': 4,
                 'Vec2': 8, 'Vec3': 12, 'RandomDistribution': 20}.get(canonical_type(f['type']))
        if width is None:
            return None, 'source field width is not established'
        pair = dict(receiver=cls, member=member, offset=f['offset'], width=width, type=a[1],
                    field_file=f['file'], bodies=locators)
        if width > 4:
            pair['input_snapshot'] = site['macro'] in ('BF2_CONSOLE_FIELD', 'BF2_CONSOLE_PROPERTY') or (
                site['macro'] in properties and '&' not in setter['params'])
        if indexed and pair['offset'] is not None:
            pair['offset'] += int(indexed[2]) * width
        if site['macro'] == 'BF2_SV_CLAMPED':
            pair['clamp'] = [int(x, 0) for x in a[3:5]]
        return pair, ''


def canonical_type(value):
    if value is None:
        return None
    value = re.sub(r'\bconst\s*|\s*&', '', value).strip()
    return {'Math::Vec3': 'Vec3', 'U32': 'unsigned', 'unsigned int': 'unsigned', 'unsignedint': 'unsigned',
            'hfe::io::PlayerInputMap': 'io::PlayerInputMap'}.get(value, value)


def scalar_leaf(shape, form):
    """Use a leaf only after checking the executor's receiver/argument forwarding."""
    callee = shape.get('callee')
    if shape['kind'] != 'call' or not isinstance(callee, dict):
        return shape
    args = shape['outgoing_stack']
    if not args or args[0] != ('receiver',):
        return shape
    if form == 'set':
        if callee['kind'] not in ('plain-store', 'range-store') or shape['results']:
            return shape
        value = callee.get('value')
        if len(args) < 2 or args[1] != value:
            return shape
    elif callee['kind'] != 'plain-load' or len(shape['results']) != 1 or shape['results'][0][3] != ('call_result', shape['target']):
        return shape
    else:
        if shape['results'][0][2] != callee['width']:
            return shape
    return dict(callee, result_flags=shape['result_flags'], leaf_target=shape['target'])


def dedicated_availability(outcome, reason, site):
    """A handler body cannot prove a binding omitted from the dedicated build."""
    if site and site.get('dedicated') is False and outcome != 'differs':
        return 'not established', 'source binding is client-only; dedicated registration/behavior needs inspection; body comparison: ' + outcome + ': ' + reason
    return outcome, reason


def compare_scalar(r, site, source, set_shape, get_shape):
    if site is None:
        return 'not established', 'source invocation not resolved'
    name = site.get('prefix', '') + '.' + site['name']
    if name.lower() != r['console_name'].lower() or site['macro'] != r['macro']:
        return 'not established', 'source locator no longer names the recorded invocation'
    binary_shape = dict(item.split('=', 1) for item in r['binary_shape'].split('; ') if '=' in item)
    source_shape = {k: str(v) for k, v in site.get('shape', {}).items()}
    disagreements = [f'{k}: image {v}, source {source_shape[k]}' for k, v in binary_shape.items()
                     if k in source_shape and v != source_shape[k]]
    if disagreements:
        return 'differs', 'registration contract differs: ' + '; '.join(disagreements)
    pair, reason = source.scalar_pair(site)
    if pair is None:
        return 'not established', 'recorded registration fields agree; ' + reason
    set_shape, get_shape = scalar_leaf(set_shape, 'set'), scalar_leaf(get_shape, 'get')
    aggregate = pair['width'] > 4
    if aggregate:
        copies = [s.get('aggregate_copy', {}) for s in (set_shape, get_shape)]
        if not all(s.get('unchanged') and s.get('bytes') == pair['width'] for s in copies):
            return 'not established', 'source aggregate pair established; image effects need inspection'
        if copies[0]['offset'] != copies[1]['offset'] or pair['offset'] is not None and int(copies[0]['offset'], 16) != pair['offset']:
            return 'differs', 'image aggregate offsets differ from source pair'
    elif set_shape['kind'] != ('range-store' if 'clamp' in pair else 'plain-store') or get_shape['kind'] != 'plain-load':
        return 'not established', 'source scalar pair established; image effects need inspection'
    if pair['receiver'] not in r['receiver_cids'].split('/') and not site['macro'].startswith(('BF2_SV_', 'BF2_AI_')):
        return 'not established', 'source receiver and original CID require ancestry analysis'
    binary = dict(item.split('=', 1) for item in r['binary_shape'].split('; ') if '=' in item)
    if binary.get('range') != '0':
        return 'not established', 'separate range hook needs source comparison'
    if canonical_type(binary.get('arg1')) != canonical_type(pair['type']):
        return 'differs', 'console argument type differs'
    if aggregate:
        if set_shape.get('result_flags') != [0] or get_shape.get('result_flags') != [1]:
            return 'not established', 'image aggregate result publication differs from source pair'
        if not pair.get('input_snapshot'):
            return 'not established', 'aggregate type/width agree; input snapshot across source receiver selection not established'
        return 'equal', 'unchanged aggregate SET/GET agree (type/width; offset checked only when ELF-labelled): ' + render(pair)
    if any(s['width'] != pair['width'] or pair['offset'] is not None and int(s['offset'], 16) != pair['offset'] for s in (set_shape, get_shape)):
        return 'differs', 'image field offset/width differs from the explicit ELF source member layout'
    if set_shape['offset'] != get_shape['offset']:
        return 'differs', 'image SET and GET access different fields, source uses one member'
    if 'clamp' in pair and (set_shape['bounds'] != pair['clamp'] or not set_shape['signed'] or set_shape['outside'] != 'clamp'):
        return 'differs', 'source and image integer clamp differ'
    if 'clamp' not in pair and set_shape.get('conversion') not in ('unchanged', 'bool-from-integer'):
        return 'not established', 'source and image conversion need inspection'
    if set_shape.get('conversion') == 'bool-from-integer' and pair['type'] != 'bool':
        return 'not established', 'image normalization needs source conversion analysis'
    if tuple(set_shape.get('value', ())) != ('argument', 0, 0, pair['width']):
        return 'not established', 'image argument access differs from the source scalar slot'
    if set_shape.get('result_flags') != [0] or get_shape.get('result_flags') != [1]:
        return 'not established', 'image result publication differs from a source property pair'
    coverage = 'ELF offset/type/width' if pair['offset'] is not None else 'type/width only; member offset not established'
    return 'equal', 'executor SET/GET and current scalar pair agree (' + coverage + '): ' + render(pair)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--binary', type=Path)
    ap.add_argument('--listing', type=Path, required=True, help='scratch objdump listing, generated if absent')
    ap.add_argument('--bindings', type=Path, default=ROOT / 'docs/tracks/bf2/console-bindings.csv')
    ap.add_argument('--output', type=Path, default=ROOT / 'docs/tracks/bf2/console-handlers.csv')
    ap.add_argument('--inspected', type=Path, default=ROOT / 'docs/tracks/bf2/console-handler-evidence.csv')
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args(argv)
    require_input(ap, args, '--binary', 'BF2_LINUX_SERVER_DIR', 'bin', 'ia-32', 'bf2')
    data = args.binary.read_bytes()
    if data[:7] != b'\x7fELF\x01\x01\x01' or data[18:20] != b'\x03\x00':
        ap.error('expected ELF32 little-endian i386')
    digest = hashlib.sha256(data).hexdigest()
    provenance = args.listing.with_suffix(args.listing.suffix + '.sha256')
    if not args.listing.exists() or not provenance.exists() or provenance.read_text().strip() != digest:
        args.listing.parent.mkdir(parents=True, exist_ok=True)
        with args.listing.open('w') as output:
            subprocess.run(['objdump', '-d', '--no-show-raw-insn', str(args.binary)], stdout=output, check=True)
        provenance.write_text(digest + '\n')
    bindings = list(csv.DictReader(args.bindings.open()))
    inspected = {}
    if args.inspected.exists():
        for entry in csv.DictReader(args.inspected.open()):
            key = entry['namespace'], entry['class']
            if key in inspected or entry['outcome'] not in ('equal', 'differs', 'not established'):
                ap.error('invalid or duplicate inspected comparison: ' + repr(key))
            inspected[key] = entry
    def original_evidence(binding):
        entry = inspected.get((binding['namespace'], binding['class']), {})
        return entry.get('original_evidence', binding['evidence'])
    elf = gc.Elf(str(args.binary))
    wanted = {int(r['executor'], 16) for r in bindings if r['executor']}
    range_targets = {int(r['vtable'], 16): elf.u32(int(r['vtable'], 16) + 31 * 4)
                     for r in bindings if r['vtable'] and 'range=1' in r['binary_shape']}
    wanted.update(range_targets.values())
    with args.listing.open() as stream:
        funcs = listing(stream, wanted)
    callees = {i.target for insns in funcs.values() for i in insns if i.mn == 'calll' and i.target is not None}
    with args.listing.open() as stream:
        funcs.update(listing(stream, callees - wanted))
    # These are receiver selectors, not bound operations. Keep their identities
    # in each result so consumers can audit the excluded calls independently.
    receivers = {s['addr'] for s in elf.syms if re.search(
        r'::(?:getActiveTemplate|getActiveTemplateComponent|getActiveWeaponTemplate|CAM_acc_active)\(', s['dem']) or
        '::getActiveTemplatePlugInIfMatch<' in s['dem'] and s['dem'].endswith('::get(int)')}
    constants = {}
    for insns in funcs.values():
        for i in insns:
            if i.mn in ('ucomiss', 'flds') and i.ops and re.fullmatch('0x[0-9a-f]+', i.ops[0]):
                a = int(i.ops[0], 16)
                off = elf.offset(a)
                if off is not None:
                    constants[a] = struct.unpack_from('<f', elf.data, off)[0]
    paths = sorted({r['file'] for r in bindings if r['file']})
    sites = {(s['file'], str(s['line'])): s for s in be.source_bindings(paths, str(ROOT))}
    source = Source([sites[(r['file'], r['line'])] for r in bindings
                     if (r['file'], r['line']) in sites], args.listing.parent / 'analysis')
    rows = []
    for r in bindings:
        row = {k: r[k] for k in FIELDS if k in r}
        row['image_sha256'] = digest
        metadata = dict(item.split('=', 1) for item in r['binary_shape'].split('; ') if '=' in item)
        types = [metadata[k] for k in sorted((k for k in metadata if re.fullmatch(r'arg\d+', k)),
                                           key=lambda k: int(k[3:]))]
        body = funcs.get(int(r['executor'], 16), []) if r['executor'] else []
        row['method_shapes'] = ''
        shapes = {}
        for form in ('set', 'get'):
            shape = classify(body, form, types, receivers, constants=constants)
            if shape['kind'] == 'call':
                a = int(shape['target'], 16)
                nested = classify(funcs.get(a, []), form, leaf=True)
                shape['callee'] = nested if nested['kind'] in ('plain-store', 'plain-load', 'range-store') else 'not classified'
            shape['input_types'] = types
            shape['value_formatter_present'] = metadata.get('result')
            shapes[form] = shape
            row[form + '_shape'] = render(shape)
        if metadata.get('kind') == '0':
            row['method_shapes'] = render({str(n): classify(body, 'set', types, receivers,
                constants=constants, argc=n) for n in range(int(metadata.get('min', 0)), int(metadata.get('max', 0)) + 1)})
            row['set_shape'] = row['get_shape'] = render(dict(kind='not-applicable', reason='method binding'))
        a = range_targets.get(int(r['vtable'], 16)) if r['vtable'] else None
        row['range_shape'] = render(dict(address=hx(a), **range_hook(funcs.get(a, [])))) if a else ''
        site = sites.get((r['file'], r['line']))
        set_, get = source_description(site)
        row.update(source_set=render(set_), source_get=render(get), outcome='not established',
                   inspection='',
                   reason='source behavior not inspected' if site else 'source invocation not resolved')
        if site:
            row['outcome'], row['reason'] = compare_scalar(r, site, source, shapes['set'], shapes['get'])
            entry = inspected.get((r['namespace'], r['class']))
            if entry:
                outcome, reason = inspected_comparison(entry, r, body, digest)
                row['inspection'] = reason
                if outcome is not None and row['outcome'] != 'differs':
                    row.update(outcome=outcome, reason=reason)
            row['outcome'], row['reason'] = dedicated_availability(row['outcome'], row['reason'], site)
        else:
            row['reason'] = 'source invocation not resolved'
            entry = inspected.get((r['namespace'], r['class']))
            if entry:
                outcome, reason = inspected_comparison(entry, r, body, digest)
                row['inspection'] = reason
                if outcome == 'not established':
                    row['reason'] = reason
        rows.append(row)
    expected = csv_text(rows)
    if args.check:
        if not args.output.exists() or args.output.read_text() != expected:
            print('console handler table differs', file=sys.stderr)
            return 1
    else:
        args.output.write_text(expected)
    for form in ('set', 'get'):
        print(form, dict(collections.Counter(json.loads(r[form + '_shape'])['kind'] for r in rows)))
    for evidence in sorted({original_evidence(binding) for binding in bindings}):
        scoped = [r for r, binding in zip(rows, bindings) if original_evidence(binding) == evidence]
        print((evidence or 'unmatched') + ' outcomes', dict(collections.Counter(r['outcome'] for r in scoped)))
        for macro in sorted({r['macro'] for r in scoped}):
            print(macro, dict(collections.Counter(r['outcome'] for r in scoped if r['macro'] == macro)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
