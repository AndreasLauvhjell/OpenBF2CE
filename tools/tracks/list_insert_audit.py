#!/usr/bin/env python3
"""[CHOSEN, not recovered] Compare GCC 3.3 list insertion positions with source.

Read-only inputs are LLVM objdump Intel disassembly and the image ledgers. No
reviewer's first classification is trusted. Unproved data flow or source pairing
stays unresolved. This is an audit aid, not a claim of instruction equivalence.
"""
import argparse
import collections
import csv
import dataclasses
import functools
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/ai-reconstruct'))
import build_ledger as source

FIELDS = ['image', 'call_address', 'function', 'source', 'retail_position',
          'tree_operation', 'verdict', 'reason', 'callee', 'list_address', 'position', 'empty_destination', 'kind']
REGS = set('eax ebx ecx edx esi edi ebp esp'.split())
INSERT = r'_ZNSt4list.*(?:6insertE|18_M_insert_dispatch)'
ERASE = r'_ZNSt4list.*5eraseE'
OPERATIONS = r'_ZNSt4list.*(?:6insertE|18_M_insert_dispatch|5eraseE)'


def header_offset(callee):
    # Non-static custom allocators precede the header word. Direct caller
    # evidence: bf2 83BEF3F/83BEF4C (DllStlAllocator), 8479AF1/8479AF4
    # (MallocAllocator); libaidll 486AD8/486ADB. Default Sa<> uses offset 0.
    return 4 if any(name in callee for name in ('15DllStlAllocator', '15MallocAllocator')) else 0
READ_ONLY = {'cmp', 'test', 'nop', 'prefetchnta', 'fld', 'fild', 'fst', 'fstp',
             'fcom', 'fcomp', 'fucom', 'fucomp', 'fnstsw', 'sahf', 'cld'}


def atom(name):
    return ('atom', name)


def add(*terms):
    """Canonical affine addresses, including computed members and array indexes."""
    counts = collections.Counter()
    constant = 0
    def collect(term, scale=1):
        nonlocal constant
        if isinstance(term, int):
            constant += term * scale
        elif term[0] == 'add':
            constant += term[1] * scale
            for val, coefficient in term[2]:
                collect(val, coefficient * scale)
        else:
            counts[term] += scale
    for term in terms:
        collect(term)
    pairs = tuple(sorted(((t, n) for t, n in counts.items() if n), key=repr))
    if not pairs:
        return constant
    if constant == 0 and len(pairs) == 1 and pairs[0][1] == 1:
        return pairs[0][0]
    return ('add', constant, pairs)


def mul(term, coefficient):
    if isinstance(term, int):
        return term * coefficient
    if coefficient == 1:
        return term
    return add(('add', 0, ((term, coefficient),)))


def load(address, epoch=None):
    return ('load', address) if epoch is None else ('load', address, epoch)


def stack_address(address):
    if isinstance(address, int):
        return False
    if address[0] == 'atom':
        return address[1].endswith((':ebp', ':esp'))
    if address[0] == 'add':
        return any(stack_address(t) for t, _ in address[2])
    return False


def render(value):
    if isinstance(value, int):
        return hex(value)
    if value[0] == 'atom':
        return value[1]
    if value[0] == 'load':
        return '[' + render(value[1]) + ']' + ('@' + str(value[2]) if len(value) > 2 else '')
    return '(' + '+'.join('%s*%s' % (n, render(t)) for t, n in value[2]) + '%+d)' % value[1]


@dataclasses.dataclass(frozen=True)
class Instruction:
    address: int
    mnemonic: str
    operands: tuple
    target: str = ''


def disassembly(text, only_lists=False):
    if only_lists:
        # Select textual function spans before allocating instruction objects.
        # The original executable has millions of unrelated instructions.
        text = '\n'.join(chunk for chunk in re.split(r'(?=^[0-9a-f]+ <(?!\.L))', text, flags=re.M)
                         if re.search(r'call\s+.*<' + OPERATIONS, chunk))
    functions = []
    current = None
    for line in text.splitlines():
        m = re.match(r'^([0-9a-f]+) <(.+)>:$', line)
        if m and m[2].startswith('.L'):
            continue  # GCC local NOTYPE labels do not start a containing function.
        if m:
            current = (int(m[1], 16), m[2], [])
            functions.append(current)
            continue
        m = re.match(r'^\s*([0-9a-f]+):\s+([a-z][a-z0-9]*)\s*(.*)$', line)
        if not m or current is None:
            continue
        operands = m[3].split('#', 1)[0].strip()
        target = re.search(r'<(.+)>', operands)
        operands = re.sub(r'\s*<.*>', '', operands)
        current[2].append(Instruction(int(m[1], 16), m[2],
                                     tuple(x.strip() for x in operands.split(',') if x.strip()),
                                     target[1] if target else ''))
    return functions


def clean(op):
    return re.sub(r'\b(?:byte|word|dword|qword|xmmword) ptr\s*', '', op).strip()


class Trace:
    """Symbolic straight-line block, with exact stack spills and affine addresses.

    Registers entering a block are opaque identities: equal identities can prove a
    relation, but a missing definition cannot prove a search iterator. Calls kill
    caller-saved registers and outgoing stack words. No path is guessed at a join.
    """
    def __init__(self, label):
        self.reg = {r: atom('%s:%s' % (label, r)) for r in REGS}
        self.mem = {}
        self.outgoing = set()
        self.empty_headers = set()
        self.allocations = set()
        self.heap_headers = {}
        self.list_headers = {}
        self.epoch = label + ':entry'
        self.label = label

    def clone(self):
        result = Trace(self.label)
        result.reg = self.reg.copy()
        result.mem = self.mem.copy()
        result.outgoing = self.outgoing.copy()
        result.empty_headers = self.empty_headers.copy()
        result.allocations = self.allocations.copy()
        result.heap_headers = self.heap_headers.copy()
        result.list_headers = self.list_headers.copy()
        result.epoch = self.epoch
        return result

    def address(self, op):
        op = clean(op)
        if not op.startswith('[') or not op.endswith(']'):
            return atom('unparsed:' + op)
        parts = re.findall(r'[+-]?[^+-]+', op[1:-1].replace(' ', ''))
        terms = []
        for part in parts:
            sign = -1 if part.startswith('-') else 1
            part = part.lstrip('+-')
            factors = part.split('*')
            if len(factors) == 2:
                a, b = factors
                if a in REGS or a == 'eiz':
                    a, b = b, a
                terms.append(mul(self.reg[b] if b in REGS else 0, sign * int(a, 0)))
            elif part in REGS:
                terms.append(mul(self.reg[part], sign))
            elif part == 'eiz':
                continue
            else:
                try:
                    terms.append(sign * int(part, 0))
                except ValueError:
                    return atom('unparsed:' + op)
        return add(*terms)

    def read(self, op):
        op = clean(op)
        if op in REGS:
            return self.reg[op]
        if op.startswith('['):
            address = self.address(op)
            return self.deref(address)
        try:
            return int(op, 0)
        except ValueError:
            return atom('unparsed:' + op)

    def deref(self, address):
        if address in self.empty_headers:
            return address
        if address in self.heap_headers:
            return self.heap_headers[address]
        if address in self.list_headers:
            return self.list_headers[address]
        return self.mem.get(address, load(address, None if stack_address(address) else self.epoch))

    def write(self, op, value):
        op = clean(op)
        if op in REGS:
            self.reg[op] = value
        elif op.startswith('['):
            address = self.address(op)
            # Follow spills, not arbitrary heap writes. In particular folding
            # an empty list's next=head would destroy the begin/end distinction.
            if stack_address(address):
                self.mem[address] = value
                if re.match(r'\[esp(?:\s|\+|\-|\])', op):
                    self.outgoing.add(address)
            elif address == value:
                # Self-linked empty sentinel. Retain this only until insertion;
                # a cached initial begin iterator still equals end afterwards.
                self.empty_headers.add(address)
            elif value in self.allocations:
                # A just-allocated list object/member receives its separately
                # allocated header. Retain that exact store through the local
                # constructor tail; generic calls invalidate it below.
                self.heap_headers[address] = value
            else:
                self.heap_headers.pop(address, None)
        elif re.fullmatch('[abcd][lh]', op):
            self.reg['e' + op[0] + 'x'] = atom('partial:' + op)

    def step(self, ins):
        mn, ops = ins.mnemonic, ins.operands
        if mn == 'mov' and len(ops) == 2:
            self.write(ops[0], self.read(ops[1]))
        elif mn == 'lea' and len(ops) == 2:
            self.write(ops[0], self.address(ops[1]))
        elif mn in ('add', 'sub') and len(ops) == 2:
            self.write(ops[0], add(self.read(ops[0]), mul(self.read(ops[1]), -1 if mn == 'sub' else 1)))
        elif mn in ('inc', 'dec') and len(ops) == 1:
            self.write(ops[0], add(self.read(ops[0]), -1 if mn == 'dec' else 1))
        elif mn == 'xor' and len(ops) == 2 and ops[0] == ops[1]:
            self.write(ops[0], 0)
        elif mn in ('shl', 'sal') and len(ops) == 2:
            n = self.read(ops[1])
            self.write(ops[0], mul(self.read(ops[0]), 1 << n) if isinstance(n, int) and 0 <= n < 32
                       else atom('shift:%x' % ins.address))
        elif mn == 'imul' and len(ops) == 3 and isinstance(self.read(ops[2]), int):
            self.write(ops[0], mul(self.read(ops[1]), self.read(ops[2])))
        elif mn == 'push':
            value = self.read(ops[0])
            self.reg['esp'] = add(self.reg['esp'], -4)
            self.mem[self.reg['esp']] = value
            self.outgoing.add(self.reg['esp'])
        elif mn == 'pop':
            self.write(ops[0], self.deref(self.reg['esp']))
            self.reg['esp'] = add(self.reg['esp'], 4)
        elif mn == 'call':
            thunk = re.fullmatch(r'__i686\.get_pc_thunk\.([abcd]x|[sd]i|bp)', ins.target)
            if thunk:
                # libaidll 0x185CD0 is mov ebx,[esp]; ret. This leaf changes
                # only the named register; it is not a general cdecl call.
                self.reg['e' + thunk[1]] = ins.address + 5
                return
            list_iterator_result = bool(re.match(r'_ZNSt4list.*(?:6insertE.*ERK|5eraseESt14_List_iterator)', ins.target))
            list_clear = bool(re.match(r'_ZNSt10_List_base.*7__clearEv', ins.target))
            string_receiver_only = bool(re.match(r'_ZNSs(?:C[12]|D[12]|6assign)', ins.target))
            string_sum_result = ins.target.startswith('_ZStplIcSt11char_traitsIcESaIcEE')
            list_object = self.mem.get(add(self.reg['esp'], 4 if list_iterator_result else 0))
            header = self.deref(add(list_object, header_offset(ins.target))) if list_object is not None else None
            if header is not None and (list_iterator_result or list_clear):
                self.list_headers[add(list_object, header_offset(ins.target))] = header
            # The GCC 3.3 insert/erase bodies write only the hidden result
            # iterator on the caller's stack, retain the heap-header pointer,
            # and RET 4. Position and const value references are read-only.
            arguments = ({self.reg['esp']} if list_iterator_result or string_receiver_only or string_sum_result
                         else set() if list_clear else self.outgoing)
            for address in arguments:
                argument = self.mem.get(address)
                if argument is not None and stack_address(argument):
                    self.mem[argument] = atom('escaped:%x:%s' % (ins.address, render(address)))
            for r in ('eax', 'ecx', 'edx'):
                self.reg[r] = atom('call:%x:%s' % (ins.address, r))
            if ('8allocateE' in ins.target and ins.target.startswith('_ZNSt')) or ins.target.startswith(('_Znwj', '_Znwm')):
                self.allocations.add(self.reg['eax'])
            if not list_iterator_result and not list_clear:
                self.heap_headers.clear()
                if not string_receiver_only and not string_sum_result:
                    self.list_headers.clear()
            # GCC 3.3 aggregate returns pop their hidden result pointer. The
            # local window is restarted after unknown stack effects below.
            for address in self.outgoing:
                self.mem.pop(address, None)
            self.outgoing.clear()
            self.empty_headers.clear()
            self.epoch = '%x-call' % ins.address
            if header is not None and list_clear:
                self.empty_headers.add(header)
            if list_iterator_result or string_sum_result:
                self.reg['esp'] = add(self.reg['esp'], 4)
        elif mn not in READ_ONLY and not mn.startswith(('j', 'f')) and ops:
            self.write(ops[0], atom('write:%x' % ins.address))

    def position(self, list_slot=4, iterator_slot=8, head_offset=0):
        obj = self.deref(add(self.reg['esp'], list_slot))
        ptr = self.deref(add(self.reg['esp'], iterator_slot))
        pos = self.deref(ptr)
        header = self.deref(add(obj, head_offset))
        # insert/erase/clear keep this header pointer, while node links may
        # change. Never equate a cached old begin with a fresh begin after a call.
        self.list_headers[add(obj, head_offset)] = header
        if pos == header:
            return 'back', obj, pos, 'position = [list%s] = header (end)' % ('+4' if head_offset else '')
        if pos == self.deref(header):
            return 'front', obj, pos, 'position = [[list]] = header->next (begin)'
        return 'unresolved', obj, pos, 'position relation not proved by instruction data flow'


def join_states(old, new, label):
    """Meet reaching definitions; divergent values get stable opaque phi names."""
    joined = Trace(label)
    joined.outgoing = old.outgoing | new.outgoing
    joined.empty_headers = old.empty_headers & new.empty_headers
    joined.allocations = old.allocations & new.allocations
    joined.heap_headers = {a: v for a, v in old.heap_headers.items() if new.heap_headers.get(a) == v}
    joined.list_headers = {a: v for a, v in old.list_headers.items() if new.list_headers.get(a) == v}
    joined.epoch = old.epoch if old.epoch == new.epoch else label + ':epoch'
    for reg in REGS:
        joined.reg[reg] = old.reg[reg] if old.reg[reg] == new.reg[reg] else atom(label + ':' + reg)
    for address in old.mem.keys() | new.mem.keys():
        a, b = old.deref(address), new.deref(address)
        joined.mem[address] = a if a == b else atom(label + ':spill:' + render(address))
    return joined


def block_states(instructions):
    """Propagate proven register/spill identities along the decoded CFG.

    Unknown indirect jumps do not invent successors. Loops widen to opaque phi
    values; any relation they lose is reported unresolved.
    """
    by_address = {i.address: n for n, i in enumerate(instructions)}
    starts = {0}
    for n, i in enumerate(instructions):
        if i.mnemonic.startswith('j') or i.mnemonic.startswith('ret'):
            if n + 1 < len(instructions):
                starts.add(n + 1)
            if i.operands and re.fullmatch(r'0x[0-9a-f]+', i.operands[0]):
                target = by_address.get(int(i.operands[0], 16))
                if target is not None:
                    starts.add(target)
    starts = sorted(starts)
    blocks = {start: instructions[start:end] for start, end in zip(starts, starts[1:] + [len(instructions)])}
    incoming = {0: Trace('%x-entry' % instructions[0].address)}
    queue = collections.deque([0])
    updates = collections.Counter()
    while queue:
        start = queue.popleft()
        updates[start] += 1
        if updates[start] > 32:
            # Refuse a nonconverging block rather than publishing a guess.
            return [(block, Trace('%x-cfg-limit' % block[0].address)) for block in blocks.values()]
        trace = incoming[start].clone()
        block = blocks[start]
        for i in block:
            trace.step(i)
        last = block[-1]
        successors = []
        after = start + len(block)
        if not last.mnemonic.startswith('ret') and last.mnemonic != 'jmp' and after in blocks:
            successors.append(after)
        if last.mnemonic.startswith('j') and last.operands and re.fullmatch(r'0x[0-9a-f]+', last.operands[0]):
            target = by_address.get(int(last.operands[0], 16))
            if target in blocks:
                successors.append(target)
        for target in successors:
            before = incoming.get(target)
            merged = trace if before is None else join_states(before, trace, '%x-join' % blocks[target][0].address)
            if (before is None or before.reg != merged.reg or before.mem != merged.mem
                    or before.outgoing != merged.outgoing or before.empty_headers != merged.empty_headers
                    or before.allocations != merged.allocations or before.heap_headers != merged.heap_headers
                    or before.list_headers != merged.list_headers or before.epoch != merged.epoch):
                incoming[target] = merged.clone()
                if target not in queue:
                    queue.append(target)
    # A switch's indirect targets need not be exposed by objdump. Preserve its
    # sites and allow only local proofs in blocks with no decoded incoming edge.
    return [(block, incoming.get(start, Trace('%x-unknown-edge' % block[0].address)))
            for start, block in blocks.items()]


def insertion_sites(function):
    """Include push bodies that inline at callers as calls to list::insert.

    Fully inlined allocation/link sequences are deliberately not inferred from
    generic pointer stores; they require separate inventory/evidence.
    """
    start, name, instructions = function
    if not any(i.mnemonic == 'call' and re.match(OPERATIONS, i.target)
               for i in instructions):
        return
    digest = function_digest(function)
    if '__static_initialization' in name:
        # Large console initializers repeat a self-contained constructor tail.
        # Each exact site is independently provable without a whole-TU CFG.
        targets = {int(i.operands[0], 0) for i in instructions if i.mnemonic.startswith('j')
                   and i.operands and re.fullmatch(r'0x[0-9a-f]+', i.operands[0])}
        blocks, block = [], []
        for i in instructions:
            if i.address in targets and block:
                blocks.append(block)
                block = []
            block.append(i)
            if i.mnemonic.startswith(('j', 'ret')):
                blocks.append(block)
                block = []
        if block:
            blocks.append(block)
        states = [(b, Trace('%x' % b[0].address)) for b in blocks]
    else:
        states = block_states(instructions)
    for block, trace in states:
        local = Trace('%x-local' % block[0].address)
        for i in block:
            if i.mnemonic == 'call' and re.match(OPERATIONS, i.target):
                slots = (0, 4) if '18_M_insert_dispatch' in i.target else (4, 8)
                offset = header_offset(i.target)
                position, obj, pos, reason = trace.position(*slots, head_offset=offset)
                kind = 'erase' if re.match(ERASE, i.target) else 'insert'
                if position == 'unresolved' and kind == 'insert':
                    local_position, local_obj, local_pos, local_reason = local.position(*slots, head_offset=offset)
                    if local_position != 'unresolved':
                        position, obj, pos = local_position, local_obj, local_pos
                        reason = local_reason + ' (independent local-block proof)'
                if kind == 'erase':
                    header = trace.deref(add(obj, offset))
                    if pos == trace.deref(header):
                        position, reason = 'front', 'erase position = header->next'
                    elif pos == trace.deref(add(header, 4)):
                        position, reason = 'back', 'erase position = header->prev'
                    else:
                        position, reason = 'unresolved', 'erase iterator requires search/loop or caller-context review'
                yield dict(call_address='0x%08X' % i.address, mangled=name, callee=i.target,
                           _function_sha256=digest,
                           function_address='0x%08X' % start,
                           retail_position=position, list_address=render(obj), position=render(pos), reason=reason,
                           empty_destination=trace.deref(add(obj, offset)) in trace.empty_headers, kind=kind)
            trace.step(i)
            local.step(i)


@functools.lru_cache(None)
def instruction_digest(instructions):
    return hashlib.sha256('\n'.join('%x %s %s <%s>' %
        (i.address, i.mnemonic, ','.join(i.operands), i.target) for i in instructions).encode()).hexdigest()


def function_digest(function):
    return instruction_digest(tuple(function[2]))


def inline_link_candidates(text):
    """Find the four pointer stores of a fully inlined doubly-linked insertion.

    Do not infer a list from allocation size: other containers share allocators.
    Callers must review an unbound candidate's type and receiver. Named list
    insert bodies are implementations of already inventoried calls, not new sites.
    """
    candidates = []
    for chunk in re.split(r'(?=^[0-9a-f]+ <(?!\.L))', text, flags=re.M):
        if not re.search(r'call\s+.*(?:alloc|_Znwj|_Znwm|_M_get_node)', chunk):
            continue
        functions = disassembly(chunk)
        if not functions:
            continue
        start, name, instructions = functions[0]
        if re.match(INSERT, name):
            continue
        trace = Trace('%x-inline' % start)
        stores = collections.deque(maxlen=24)
        heap = {}
        for i in instructions:
            if i.mnemonic.startswith(('j', 'ret')):
                stores.clear()
                heap.clear()
                trace = Trace('%x-inline' % i.address)
            if (i.mnemonic == 'mov' and len(i.operands) == 2
                    and i.operands[0].startswith('dword ptr [')):
                address = trace.address(i.operands[0])
                value = trace.read(i.operands[1])
                if isinstance(value, tuple) and value[0] == 'load':
                    value = heap.get(value[1], value)
                if not stack_address(address):
                    stores.append((address, value))
                    heap[address] = value
                    node, pos = value, add(address, -4)
                    prev = trace.deref(add(pos, 4))
                    pairs = set(stores)
                    if {(node, pos), (add(node, 4), prev), (prev, node), (add(pos, 4), node)} <= pairs:
                        candidates.append((start, name, i.address, render(pos), render(node)))
            trace.step(i)
            if i.mnemonic == 'call':
                heap.clear()
                stores.clear()
    return candidates


def linkage_inventory(text):
    """Inventory allocation-free transfer/reverse motifs and named list sorts.

    The six transfer stores and the two reversed links are structural candidates,
    not type or source-identity proofs. Retain the instruction fingerprint so a
    hand mapping cannot silently survive changed input instructions.
    """
    for chunk in re.split(r'(?=^[0-9a-f]+ <(?!\.L))', text, flags=re.M):
        if 'St4list' not in chunk or not re.search(r'mov\s+dword ptr|call\s+.*_ZNSt4list.*4sort', chunk):
            continue
        functions = disassembly(chunk)
        if not functions:
            continue
        start, name, instructions = functions[0]
        if name.endswith('@plt'):
            continue
        trace = Trace('%x-linkage' % start)
        stores = collections.deque(maxlen=6)
        for i in instructions:
            if i.mnemonic == 'call' and re.match(r'_ZNSt4list.*4sort(?:I|E)', i.target):
                yield dict(function=name, address='0x%08X' % i.address, kind='sort<Pred>' if '4sortI' in i.target else 'sort',
                           evidence=i.target, function_sha256=function_digest(functions[0]))
            if i.mnemonic.startswith(('j', 'ret', 'call')):
                stores.clear()
                # A conditional branch's fallthrough preserves registers and
                # frame spills (PrettyPrinter saves first/last before its JE).
                # Motifs are candidates; no join-state identity is claimed.
                if i.mnemonic in ('jmp', 'ret', 'call'):
                    trace = Trace('%x-linkage' % i.address)
            if i.mnemonic == 'mov' and len(i.operands) == 2 and i.operands[0].startswith('dword ptr ['):
                address, value = trace.address(i.operands[0]), trace.read(i.operands[1])
                if not stack_address(address):
                    stores.append((address, value))
                    pairs = set(stores)
                    # reverse: node.next=old prev; node.prev=old next.
                    node = address
                    if (node, trace.deref(add(node, 4))) in pairs and (add(node, 4), trace.deref(node)) in pairs:
                        yield dict(function=name, address='0x%08X' % i.address, kind='reverse candidate',
                                   evidence=render(node), function_sha256=function_digest(functions[0]))
                    node = add(address, -4)
                    if (node, trace.deref(add(node, 4))) in pairs and (add(node, 4), trace.deref(node)) in pairs:
                        yield dict(function=name, address='0x%08X' % i.address, kind='reverse candidate',
                                   evidence=render(node), function_sha256=function_digest(functions[0]))
                    if len(pairs) == 6 and sum(isinstance(a, tuple) and a[0] == 'load' for a, _ in pairs) == 3:
                        nodes = [add(a, -4) for a, _ in pairs if not (isinstance(a, tuple) and a[0] == 'load')]
                        for position in nodes:
                            for first in nodes:
                                for last in nodes:
                                    if len({position, first, last}) != 3:
                                        continue
                                    prev = lambda x: trace.deref(add(x, 4))
                                    expected = {(prev(last), position), (prev(first), last), (prev(position), first),
                                                (add(position, 4), prev(last)), (add(last, 4), prev(first)), (add(first, 4), prev(position))}
                                    if pairs == expected:
                                        yield dict(function=name, address='0x%08X' % i.address, kind='transfer candidate',
                                                   evidence='boundary nodes (roles require review): ' + '; '.join(sorted(map(render, (position, first, last)))),
                                                   function_sha256=function_digest(functions[0]))
                                        stores.clear()
                                        break
                                else:
                                    continue
                                break
                            else:
                                continue
                            break
            if i.mnemonic in ('mov', 'lea', 'push', 'pop', 'call'):
                trace.step(i)
            elif i.operands and i.mnemonic not in READ_ONLY:
                # Link motifs need address/stack moves, not unbounded symbolic
                # polynomial expansion through unrelated gameplay arithmetic.
                trace.write(i.operands[0], atom('linkage:%x' % i.address))


def split_arguments(text):
    """Split C++ arguments, preserving member arrows and nested template commas."""
    depths = {'(': 0, '[': 0, '{': 0, '<': 0}
    closing = {')': '(', ']': '[', '}': '{', '>': '<'}
    result, start = [], 0
    for n, char in enumerate(text):
        if char in depths:
            if char != '<' or (n + 1 < len(text) and text[n + 1] not in '<='):
                depths[char] += 1
        elif char in closing:
            if char == '>' and n and text[n - 1] == '-':
                continue
            key = closing[char]
            depths[key] = max(0, depths[key] - 1)
        elif char == ',' and not any(depths.values()):
            result.append(text[start:n])
            start = n + 1
    result.append(text[start:])
    return result


def source_operations(body, removal=False):
    """Find explicit operations without mistaking comments or literals for code."""
    code, _ = source.blank_code(body)
    ops = []
    methods = 'pop_back|pop_front|erase' if removal else 'push_back|push_front|emplace_back|emplace_front|insert|emplace|splice'
    pattern = r'([\w:]+(?:\[[^\]\n]+\])?)\s*(?:\.|->)\s*(' + methods + r')\s*\('
    for m in re.finditer(pattern, code):
        end = source.find_matching(code, m.end() - 1, '(', ')')
        args = code[m.end():end]
        position = 'unresolved'
        if m[2].endswith('_back'):
            position = 'back'
        elif m[2].endswith('_front'):
            position = 'front'
        else:
            arguments = split_arguments(args)
            first = arguments[0]
            if m[2] == 'insert' and len(arguments) < 2:
                # list::insert requires a position plus value/range/count.
                # This is an associative/unordered container insertion.
                ops.append((m[1] + '.' + m[2] + '(' + re.sub(r'\s+', ' ', args).strip() + ')', 'not-list'))
                continue
            if re.search(r'\b(?:c?begin)\s*\(\s*\)', first):
                position = 'front'
            elif re.search(r'\b(?:c?end)\s*\(\s*\)', first):
                position = ('back' if not removal or '--' in first or 'prev(' in first
                            else 'unresolved')
            elif first.strip():
                position = 'middle'
                if removal and re.fullmatch(r'\w+', first.strip()):
                    iterator = re.escape(first.strip())
                    receiver = re.escape(m[1])
                    aliases = list(re.finditer(r'\b' + iterator + r'\s*=\s*' + receiver +
                                               r'\s*(?:\.|->)\s*(begin|end)\s*\(\s*\)', code[:m.start()]))
                    if aliases:
                        alias = aliases[-1]
                        between = code[alias.end():m.start()]
                        mutation = re.search(r'(?:\+\+|--)\s*\b' + iterator + r'\b|\b' + iterator +
                                             r'\s*(?:\+\+|--|=(?!=))', between)
                        # A loop back edge can carry an update textually after
                        # this erase (AnimationSystem::update assigns it=next).
                        # Only a reset to this receiver's begin is harmless.
                        later = code[m.start():]
                        later_updates = re.finditer(r'(?:\+\+|--)\s*\b' + iterator + r'\b|\b' +
                                                    iterator + r'\s*(?:\+\+|--|=(?!=))', later)
                        for update in later_updates:
                            reset = re.match(r'\b' + iterator + r'\s*=\s*' + receiver +
                                             r'\s*(?:\.|->)\s*begin\s*\(\s*\)', later[update.start():])
                            if not reset:
                                mutation = update
                        if not mutation and alias[1] == 'begin':
                            position = 'front'
        ops.append((m[1] + '.' + m[2] + '(' + re.sub(r'\s+', ' ', args).strip() + ')', position))
    if not removal:
        for m in re.finditer(r'\bstd::(back_inserter|front_inserter|inserter)\s*\(', code):
            end = source.find_matching(code, m.end() - 1, '(', ')')
            args = re.sub(r'\s+', ' ', code[m.end():end]).strip()
            direction = {'back_inserter': 'back', 'front_inserter': 'front', 'inserter': 'middle'}[m[1]]
            ops.append(('std::' + m[1] + '(' + args + ')', direction))
    return ops


def list_element(text):
    """Read the first balanced list template argument, never its allocator."""
    match = re.search(r'\bstd::list\s*<', text)
    if not match:
        return ''
    start = match.end()
    end = source.find_matching(text, start - 1, '<', '>')
    return split_arguments(text[start:end])[0].strip()


def canonical_type(text):
    # Keep namespace distinctions outside the engine's common enclosing scope.
    text = text.replace('dice::hfe::', '')
    text = re.sub(r'\b(?:class|struct)\s+', '', text)
    return re.sub(r'\s+', '', text)


@functools.lru_cache(None)
def retail_element(callee):
    return canonical_type(list_element(subprocess.run(
        ['c++filt', '-n'], input=callee + '\n', capture_output=True, text=True, check=True).stdout))


def container_declarations(text):
    """Conservative explicit declarations; unknown aliases stay unknown.

    This deliberately does not infer a container from push_back or an element's
    spelling. A vector with the same payload must never prove a list operation.
    """
    code, _ = source.blank_code(text)
    result = collections.defaultdict(set)
    for match in re.finditer(r'\bstd::(list|vector|deque|set|map)\s*<', code):
        end = source.find_matching(code, match.end() - 1, '<', '>')
        tail = re.match(r'\s*[*&]*\s*(\w+)\s*(?:[;,)=\[{]|$)', code[end + 1:])
        if tail:
            element = split_arguments(code[match.end():end])[0]
            result[tail[1]].add((match[1], canonical_type(element)))
    return result


def scoped_container_declarations(text, owner, offsets=False):
    """Retain only the function owner's fields and enclosing namespace globals.

    A list field or parameter in an unrelated class/function cannot type an
    unknown alias with the same spelling in the selected definition. Inherited
    fields that require resolving a base class remain unproved.
    """
    code, _ = source.blank_code(text)
    masked = list(code)

    def erase(first, last):
        masked[first:last] = ['\n' if c == '\n' else ' ' for c in code[first:last]]

    def walk(first, last, scope):
        cursor = boundary = first
        while cursor < last:
            if code[cursor] == ';':
                # Prototypes and their parameter names are not field declarations.
                if '(' in code[boundary:cursor]:
                    erase(boundary, cursor + 1)
                boundary = cursor + 1
            elif code[cursor] == '{':
                end = source.find_matching(code, cursor, '{', '}')
                kind, name = source.parse_head(code[boundary:cursor])
                if kind in ('namespace', 'class'):
                    nested = scope + (name,)
                    if tuple(owner[:len(nested)]) == nested:
                        walk(cursor + 1, end, nested)
                    else:
                        erase(boundary, end + 1)
                elif kind == 'transparent':
                    walk(cursor + 1, end, scope)
                else:
                    erase(boundary, end + 1)
                cursor = end
                boundary = end + 1
            cursor += 1

    walk(0, len(code), ())
    retained = ''.join(masked)
    declarations = container_declarations(retained)
    if not offsets:
        return declarations
    result = collections.defaultdict(set)
    for match in re.finditer(r'/\*\s*\+?\s*(0x[\da-fA-F]+|\d+)\s*\*/([^;\n]+);', text):
        tail = re.search(r'\b(\w+)\s*(?:\[[^\]]*\])?\s*$', match[2])
        if not tail or tail[1] not in declarations:
            continue
        start = match.start(2) + tail.start(1)
        if retained[start:start + len(tail[1])] != tail[1]:
            continue
        result[tail[1]].add(int(match[1], 16 if match[1].startswith('0x') else 10))
    return result


def this_member_offset(expression):
    """Only a direct entry-stack this plus a constant proves a member receiver."""
    base = r'\[\(1\*[0-9a-f]+-entry:esp\+4\)\]'
    match = re.fullmatch(r'\(1\*' + base + r'\+(-?\d+)\)', expression)
    if match:
        return int(match[1])
    return 0 if re.fullmatch(base, expression) else None


def read_ledgers(root):
    index = collections.defaultdict(list)
    for image, rel in [('bf2', 'docs/tracks/bf2/ledger.csv'),
                       ('libaidll.so', 'docs/ai-reconstruct/ledger.csv')]:
        with (root / rel).open(newline='') as f:
            for row in csv.DictReader(f):
                for symbol in row['symbol'].split(' | '):
                    index[image, int(row['address'], 16)].append(row)
                    index[image, symbol].append(row)
    return index


def qualified_definitions(path, text, info):
    """Find an explicit qualified body if the broad TU parser lost its scope.

    Restrict this fallback to the ledger's file and exact Class::method spelling;
    never find a similarly named free function by searching the whole tree.
    """
    if len(info['comps']) < 2:
        return []
    qualified = '::'.join(info['comps'][-2:])
    code, _ = source.blank_code(text)
    result = []
    for match in re.finditer(r'(?<![\w:])' + re.escape(qualified) + r'\s*\(', code):
        close = source.find_matching(code, match.end() - 1, '(', ')')
        tail = re.match(r'\s*(const\s*)?\{', code[close + 1:])
        if not tail:
            continue
        brace = close + 1 + tail.end() - 1
        end = source.find_matching(code, brace, '{', '}')
        params = code[match.end():close]
        result.append(dict(file=path, line=text[:match.start()].count('\n') + 1,
                           qual=qualified, comps=info['comps'][-2:], namespaces=[],
                           params=params,
                           nparams=source.count_params(params), types=source.norm_types(params, True),
                           const=bool(tail[1]), comment='', body=text[brace:end + 1]))
    return result


class SourceIndex:
    def __init__(self, root):
        self.root = root
        self.ledgers = read_ledgers(root)
        self.console_sites = {}
        self.reviews = {}
        review_path = root / 'tools/tracks/list_insert_reviews.csv'
        if review_path.is_file():
            with review_path.open(newline='') as f:
                for row in csv.DictReader(f):
                    key = row['image'], int(row['call_address'], 16)
                    if key in self.reviews:
                        raise ValueError('duplicate manual review: %r' % (key,))
                    self.reviews[key] = row
        with (root / 'docs/tracks/bf2/console-bindings.csv').open(newline='') as f:
            for row in csv.DictReader(f):
                for address in re.findall(r'insert (0x[0-9a-fA-F]+)', row['list_evidence']):
                    self.console_sites[int(address, 16)] = row

    @functools.lru_cache(None)
    def definitions(self, path):
        p = self.root / path
        print('source:', path, file=sys.stderr, flush=True)
        if not p.is_file():
            return []
        raw = p.read_text(errors='replace')
        fingerprint = hashlib.sha256(Path(source.__file__).read_bytes()).digest()
        key = hashlib.sha256(fingerprint + path.encode() + b'\0' + raw.encode()).hexdigest()
        for directory in ['out/ledger-round2/source-parses', 'out/list-order/source-parses']:
            cache = self.root / directory / (key + '.json')
            if cache.is_file():
                return json.loads(cache.read_text())[0]
        result = source.parse_file(path, raw)
        cache = self.root / 'out/list-order/source-parses' / (key + '.json')
        cache.parent.mkdir(parents=True, exist_ok=True)
        cache.write_text(json.dumps(result))
        return result[0]

    @functools.lru_cache(None)
    def declarations(self, path, owner=(), offsets=False):
        """Only declarations reachable from this translation unit's includes.

        Conflicting names are retained as a set and cannot establish agreement.
        Local declarations take precedence in compare(). No repository-wide
        variable-name lookup is used.
        """
        result = collections.defaultdict(set)
        pending, seen = [self.root / path], set()
        while pending:
            p = pending.pop()
            if p in seen or not p.is_file():
                continue
            seen.add(p)
            text = p.read_text(errors='replace')
            for name, types in scoped_container_declarations(text, owner, offsets).items():
                result[name].update(types)
            for include in re.findall(r'^\s*#include\s*"([^"]+)"', text, re.M):
                for base in (p.parent, self.root / 'Code/BF2', self.root / 'Code'):
                    target = (base / include).resolve()
                    if target.is_file():
                        pending.append(target)
                        break
        return result

    @functools.lru_cache(None)
    def compare(self, image, address, call_address, symbol, retail, callee, empty=False, kind='insert', reviewed_operation='', list_address=''):
        info = source.parse_demangled(symbol)
        candidates = []
        ledger_rows = self.ledgers.get((image, int(address, 16)), [])
        files = {r['file'] for r in ledger_rows if r['file']}
        console = self.console_sites.get(int(call_address, 16)) if image == 'bf2' and kind == 'insert' else None
        if console and '13ConsoleObject' in callee:
            macro_path = self.root / 'Code/BF2/Core/ConsoleObjectMacro.h'
            macro = macro_path.read_text()
            expected = re.search(r'consoleBindingList\(listTag\)\.(push_back|push_front)\(this\)', macro)
            if (not expected
                    and re.search(r'appendConsoleBinding<BindingListOwner>\(this\)', macro)
                    and re.search(r'typedef\s+std::list<ConsoleObject\*>\s+ConsoleObjectList\s*;', macro)
                    and re.search(r'return\s+::dice::hfe::consoleBindingList\(listTag\)', macro)):
                expected = re.search(r'ListOwner::list\(\)\.(push_back|push_front)\(object\)', macro)
            if expected:
                direction = 'back' if expected[1] == 'push_back' else 'front'
                return ('%s:%s' % (console['file'], console['line']),
                        'BF2_CC_TAIL: consoleBindingList(listTag).%s(this)' % expected[1],
                        'unresolved' if retail == 'unresolved' else 'agree' if direction == retail else 'DISAGREE',
                        'console ledger maps exact insert to binding macro; shared operation in Core/ConsoleObjectMacro.h')
        if (image == 'libaidll.so' and int(address, 16) == 0x3eee90
                and '13ConsoleObject' in callee):
            path = 'Code/BF2/AI/AIDLL/AI/Main/AIModuleConsole.inc'
            text = (self.root / path).read_text()
            op = re.search(r'(?m)^\s*aiList\.(push_back|push_front)\(this\)', text)
            if op:
                direction = 'back' if op[1] == 'push_back' else 'front'
                return (path + ':' + str(text[:op.start()].count('\n') + 1),
                        'AIMODULE_CC_TAIL: aiList.%s(this)' % op[1],
                        'unresolved' if retail == 'unresolved' else 'agree' if direction == retail else 'DISAGREE',
                        'AIModule initializer 0x3EEE90; shared constructor tail for generated console bindings')
        if symbol.startswith(('_Z41__static_initialization', '__static_initialization', '_GLOBAL_')):
            return '|'.join(sorted(files)), '', 'unresolved', 'static initializer: macro-expanded insertion needs explicit source mapping'
        for path in sorted(files):
            for d in self.definitions(path):
                if ((source.names_agree(d['comps'], info['comps'])
                     or source.names_agree(d.get('namespaces', []) + d['comps'], info['comps']))
                        and d['nparams'] == info['nparams']):
                    candidates.append(d)
        if not candidates:
            for path in sorted(files):
                p = self.root / path
                if p.is_file():
                    candidates.extend(d for d in qualified_definitions(path, p.read_text(errors='replace'), info)
                                      if d['nparams'] == info['nparams'])
        exact = [d for d in candidates if tuple(d['types']) == tuple(info['types'])
                 and d['const'] == info['const']]
        if exact:
            candidates = exact
        cited = [d for d in candidates if int(address, 16) in
                 {a for a, _ in source.comment_addresses(d['comment'])}]
        if cited:
            candidates = cited
        if not candidates:
            return '|'.join(sorted(files)), '', 'function not in tree', 'no unique ledger-backed definition'
        if len(candidates) != 1:
            return '|'.join('%s:%s' % (d['file'], d['line']) for d in candidates), '', 'unresolved', 'ambiguous source definition'
        d = candidates[0]
        location = '%s:%s' % (d['file'], d['line'])
        ops = source_operations(d['body'], removal=kind == 'erase')
        all_ops = ops[:]
        mapped_line = 0
        at = re.match(r'at: (\d+): (.+)', reviewed_operation)
        if at:
            mapped_line, reviewed_operation = int(at[1]), at[2]
            raw = (self.root / d['file']).read_text(errors='replace')
            raw_lines = raw.splitlines()
            statement = reviewed_operation.removeprefix('copy: ')
            if not 0 < mapped_line <= len(raw_lines) or re.sub(r'\s+', '', statement) not in re.sub(r'\s+', '', raw_lines[mapped_line - 1]):
                raise ValueError('reviewed source line changed at ' + location)
            start = sum(len(x) for x in raw.splitlines(keepends=True)[:d['line'] - 1])
            body_start = raw.find(d['body'], start)
            line_start = sum(len(x) for x in raw.splitlines(keepends=True)[:mapped_line - 1])
            if (body_start < 0 or line_start >= body_start + len(d['body'])
                    or line_start + len(raw_lines[mapped_line - 1]) < body_start):
                raise ValueError('reviewed source line is outside the selected function at ' + location)
            location = d['file'] + ':' + str(mapped_line)
        if reviewed_operation.startswith('chosen: '):
            operation = reviewed_operation.removeprefix('chosen: ')
            if operation not in {x[0] for x in ops}:
                raise ValueError('reviewed chosen operation disappeared at ' + location)
            return location, reviewed_operation, 'unresolved', 'source deliberately changes the retail container operation; compare its documented policy separately'
        if reviewed_operation.startswith('copy: '):
            # A fingerprinted review may identify an inlined list assignment
            # tail. Existing nodes are assigned; remaining values append in
            # source order. This does not infer the receiver's type by spelling.
            statement = reviewed_operation[len('copy: '):]
            code, _ = source.blank_code(d['body'])
            if re.sub(r'\s+', '', statement) not in re.sub(r'\s+', '', code):
                raise ValueError('reviewed copy operation disappeared at ' + location)
            ops = [(reviewed_operation, 'back')]
        elif reviewed_operation:
            ops = [x for x in ops if x[0] == reviewed_operation]
            if not ops:
                raise ValueError('reviewed source operation disappeared at ' + location)
            if mapped_line:
                ops = ops[:1]
        if not ops:
            helpers = [name for name in ('appendBoxTopology', 'newVariable', 'burstFinished', 'addVariable', 'update')
                       if re.search(r'\b' + name + r'\s*(?:<[^;{}]*>)?\s*\(', d['body'])]
            return location, 'helper: ' + ' / '.join(helpers) if helpers else '', 'tree has no list here', 'no explicit insertion; inspect the named delegated effect or implicit copy'
        retail_type = retail_element(callee)
        code, _ = source.blank_code(d['body'])
        parameters = d.get('params', '')
        local = container_declarations(parameters + ';' + d['body'])
        declarations = self.declarations(d['file'], tuple(info['comps'][:-1]))
        typed_ops = []
        unknown = []
        for operation, direction in ops:
            receiver = re.match(r'(\w+)', operation)
            name = receiver[1] if receiver else ''
            # An unknown local/parameter can shadow an explicitly typed member.
            # Never use the member's declaration to prove that receiver's type.
            shadow = bool(name and re.search(r'\b' + re.escape(name) + r'\b', parameters))
            if name and name not in local:
                declaration = (r'(?:^|[;{}(])\s*(?!(?:return|throw|delete|case)\b)'
                               r'(?:const\s+|volatile\s+|static\s+)*[\w:]+'
                               r'(?:\s*<[^;{}]*>)?(?:\s+|\s*[*&]+\s*)' + re.escape(name)
                               + r'\s*(?:[=;,\[({:]|$)')
                shadow = shadow or bool(re.search(declaration, code))
            types = local.get(name, set() if shadow else declarations.get(name, set()))
            if types == {('list', retail_type)} and retail_type:
                typed_ops.append((operation, direction))
            elif not types or len(types) != 1 or any(kind == 'list' for kind, _ in types):
                unknown.append(operation)
        if reviewed_operation.startswith('copy: '):
            return location, reviewed_operation, 'unresolved', 'implicit list copy: element/receiver mapping requires typed source review'
        if not typed_ops:
            # Keep delegated effects visible rather than pairing e.g. a Mesh's
            # vector<Vec3> with its hidden list<triple> topology helper.
            helpers = [name for name in ('appendBoxTopology', 'newVariable', 'burstFinished', 'addVariable', 'update')
                       if re.search(r'\b' + name + r'\s*(?:<[^;{}]*>)?\s*\(', d['body'])]
            operation = ' | '.join(x[0] for x in ops)
            if helpers:
                operation = 'helper: ' + ' / '.join(helpers) + '; explicit candidates: ' + operation
            verdict = 'unresolved' if unknown or helpers else 'tree has no list here'
            return location, operation, verdict, 'no proved std::list<' + retail_type + '> receiver; declarations or helper/copy mapping required'
        ops = typed_ops
        # A selected expression has a source line even if all other operations
        # happen to point in the same direction. Repeated identical expressions
        # also need a site-specific review; a spelling alone is not a line map.
        code, _ = source.blank_code(d['body'])
        compact = re.sub(r'\s+', '', code)
        if len(ops) == 1:
            expression = re.sub(r'\s+', '', ops[0][0])
            if compact.count(expression) != 1 and not mapped_line:
                return location, ops[0][0], 'unresolved', 'repeated expression needs call-site-to-line mapping'
            # Definitions carry the declarator line; locate the body in the
            # actual file rather than assuming its opening brace shares it.
            raw = (self.root / d['file']).read_text(errors='replace') if (self.root / d['file']).is_file() else ''
            offset = raw.find(d['body'], sum(len(x) for x in raw.splitlines(keepends=True)[:d['line'] - 1]))
            op_match = next((m for m in re.finditer(r'\b' + re.escape(ops[0][0].split('.')[0]) + r'\s*(?:\.|->)', code)), None)
            if offset >= 0 and op_match and not mapped_line:
                location = d['file'] + ':' + str(raw[:offset + op_match.start()].count('\n') + 1)
        if len(all_ops) > 1 and not reviewed_operation:
            return location, ' | '.join(x[0] for x in ops), 'unresolved', 'typed receiver found; multiple function operations require a call-site-to-source-line review'
        operation = ' | '.join(x[0] for x in ops)
        member = this_member_offset(list_address)
        if member is not None and len(ops) == 1:
            name = re.match(r'(\w+)', ops[0][0])
            known = self.declarations(d['file'], tuple(info['comps'][:-1]), True).get(name[1], set()) if name else set()
            if len(known) != 1:
                return location, operation, 'unresolved', 'direct this member at +%#x lacks a unique source layout annotation' % member
            if known != {member}:
                return location, operation, 'DISAGREE', 'retail list member +%#x differs from source %s at %s' % (member, name[1], sorted(known))
        list_ops = [x for x in ops if x[1] != 'not-list']
        directions = {x[1] for x in list_ops}
        if not list_ops:
            return location, operation, 'tree has no list here', 'explicit insertion belongs to a different container (no position argument)'
        if len(list_ops) != 1:
            return location, operation, 'unresolved', 'multiple operations require site-to-operation pairing'
        if directions == {retail} and retail != 'unresolved':
            return location, operation, 'agree', 'typed std::list<' + retail_type + '> receiver and unique source operation have matching direction'
        if kind == 'insert' and empty and directions <= {'front', 'back'} and retail in ('front', 'back'):
            return location, operation, 'agree', 'proved empty destination: begin equals end, so either direction has the same sole-entry result'
        if retail == 'unresolved' or 'unresolved' in directions:
            return location, operation, 'unresolved', 'retail or source position unresolved'
        return location, operation, 'DISAGREE', 'single source operation has different direction; requires instruction review'


def audit(image, text, index):
    sites = [s for f in disassembly(text, only_lists=True) for s in insertion_sites(f)]
    names = sorted({s['mangled'] for s in sites})
    demangled = subprocess.run(['c++filt', '-n'], input='\n'.join(names) + '\n', text=True,
                               capture_output=True, check=True).stdout.splitlines()
    if len(demangled) != len(names):
        raise ValueError('c++filt changed symbol count')
    mapping = dict(zip(names, demangled))
    for s in sites:
        s['function'] = mapping[s.pop('mangled')]
        s['image'] = image
        digest = s.pop('_function_sha256')
        review = index.reviews.get((image, int(s['call_address'], 16)))
        if review and review['kind'] == s['kind']:
            if review['function_sha256'] != digest:
                raise ValueError('manual review instruction fingerprint changed at ' + s['call_address'])
            s['retail_position'] = review['position']
            s['reason'] += '; manual: ' + review['reason']
        else:
            review = None
        location, operation, verdict, why = index.compare(image, s.pop('function_address'), s['call_address'], s['function'], s['retail_position'], s['callee'], s['empty_destination'], s['kind'], review['operation'] if review else '', s['list_address'])
        s.update(source=location, tree_operation=operation, verdict=verdict, reason=s['reason'] + '; ' + why)
    return sites


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bf2-disassembly', required=True, type=Path)
    p.add_argument('--ai-disassembly', required=True, type=Path)
    p.add_argument('--root', type=Path, default=ROOT)
    p.add_argument('--csv', type=Path, default=Path('docs/tracks/list-insert-audit.csv'))
    p.add_argument('--summary', type=Path, default=Path('docs/tracks/list-insert-audit.md'))
    a = p.parse_args(argv)
    index = SourceIndex(a.root)
    rows, removals, identities, inline, linkage = [], [], [], [], []
    for image, path in [('bf2', a.bf2_disassembly), ('libaidll.so', a.ai_disassembly)]:
        data = path.read_bytes()
        identities.append((image, hashlib.sha256(data).hexdigest()))
        all_operations = audit(image, data.decode(), index)
        rows.extend(s for s in all_operations if s['kind'] == 'insert')
        removals.extend(s for s in all_operations if s['kind'] == 'erase')
        print('inline insert scan:', image, file=sys.stderr, flush=True)
        inline.extend((image, *candidate) for candidate in inline_link_candidates(data.decode()))
        print('linkage scan:', image, file=sys.stderr, flush=True)
        linkage.extend(dict(image=image, **candidate) for candidate in linkage_inventory(data.decode()))
    with (a.root / a.csv).open('w', newline='') as f:
        w = csv.DictWriter(f, FIELDS, lineterminator='\n')
        w.writeheader()
        w.writerows(rows)
    with (a.root / 'docs/tracks/list-removal-audit.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, FIELDS, lineterminator='\n')
        w.writeheader()
        w.writerows(removals)
    with (a.root / 'docs/tracks/list-linkage-inventory.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, ['image', 'address', 'function', 'kind', 'evidence', 'function_sha256'], lineterminator='\n')
        w.writeheader()
        w.writerows(linkage)
    summary = ['# List insertion audit', '',
               '[CHOSEN, not recovered] Generated instruction/source audit aid. GCC 3.3 lists hold a heap-header pointer: `[list]` is end; `[[list]]` is begin.', '',
               '| Image | Sites | agree | DISAGREE | unresolved | tree has no list here | function not in tree |',
               '| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
    for image, digest in identities:
        count = collections.Counter(r['verdict'] for r in rows if r['image'] == image)
        summary.append('| %s | %d | %d | %d | %d | %d | %d |' %
                       (image, sum(count.values()), *(count[v] for v in ['agree', 'DISAGREE', 'unresolved', 'tree has no list here', 'function not in tree'])))
    summary += ['', 'Position classification is independent of source availability:', '',
                '| Image | front | back | middle | unresolved position |', '| --- | ---: | ---: | ---: | ---: |']
    for image, _ in identities:
        count = collections.Counter(r['retail_position'] for r in rows if r['image'] == image)
        summary.append('| %s | %d | %d | %d | %d |' %
                       (image, *(count[v] for v in ['front', 'back', 'middle', 'unresolved'])))
    summary += ['', 'Named erasure companion:', '',
                '| Image | Sites | agree | DISAGREE | unresolved | tree has no list here | function not in tree |',
                '| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
    for image, _ in identities:
        count = collections.Counter(r['verdict'] for r in removals if r['image'] == image)
        summary.append('| %s | %d | %d | %d | %d | %d | %d |' %
                       (image, sum(count.values()), *(count[v] for v in ['agree', 'DISAGREE', 'unresolved', 'tree has no list here', 'function not in tree'])))
    summary += ['', 'This pass inventories named single-value insert and range-dispatch calls, including inlined push_front/push_back wrappers. The companion `list-removal-audit.csv` inventories named list::erase calls (header->next is front; header->prev is back). Direct node erasure without an erase call still requires manual review.', '',
                'A four-store linkage scan over allocation-bearing functions found %d unbound fully inlined insertion candidates outside named insert implementations. This pattern scan is bounded to one basic block and is not a proof that arbitrary optimized linkage is absent.' % len(inline), '',
                'An agree row requires a uniquely typed list receiver of the retail element type and a unique source operation. Functions with several operations require a fingerprinted call-site mapping. Unknown aliases and helper/copy effects stay unresolved; direction alone never establishes agreement.', '',
                'Middle denotes another position expression (searched, retained or loop iterator); its current node can happen to be first or last. In particular, stepping a cursor to prev before erasing its saved current node does not imply pop_back: inspect the subsequent loop increment.', '',
                'Unresolved rows remain open; no mismatch is repaired automatically. Tree operations may belong to another container and need manual typing checks. A tree-has-no-list row can be an implicit copy or delegated helper, not a missing gameplay operation. Generic STL bodies have no project definition and remain function-not-in-tree rows.', '',
                'Stateful DllStlAllocator/MallocAllocator lists put the header word at list+4. Link reads carry call epochs: a retained initial begin iterator is not silently identified with a fresh begin after insertion. A proved empty destination makes front/back equivalent for that insertion only.', '',
                'The inventory extends the supplied 2,372 bf2 and 652 AI sites with anonymous-namespace types, substituted iterator types and range dispatches. Fingerprinted instruction reviews are retained in tools/tracks/list_insert_reviews.csv. PE comparisons are recorded beside corrected source sites; this table does not imply PE coverage for every ELF site.', '',
                'Disassembly SHA-256 (LLVM objdump Intel syntax, no raw bytes):']
    summary += ['', 'Allocation-free transfer/reverse motifs and named list sort callers (including sort<Pred>) are inventoried separately in `list-linkage-inventory.csv`. Motifs remain candidates until their list type and source site are inspected; absence of a match is not proof of absence.', '']
    summary += ['- `%s`: `%s`' % item for item in identities]
    summary += ['', '## Open insertion comparisons or positions', '',
                'These rows remain explicit work items. The CSV includes the instruction expression and all source-operation candidates.', '',
                '| Image | Call | Function | Reason |', '| --- | --- | --- | --- |']
    for row in rows:
        if row['verdict'] == 'unresolved' or row['retail_position'] == 'unresolved':
            summary.append('| %s | %s | %s | %s |' % tuple(
                row[key].replace('|', '\\|').replace('\n', ' ')
                for key in ('image', 'call_address', 'function', 'reason')))
    summary += ['', 'Reproduce from the original ia-32 files with `objdump -d --x86-asm-syntax=intel --no-show-raw-insn IMAGE > FILE`, then:', '', '```sh',
                'python3 tools/tracks/list_insert_audit.py --bf2-disassembly BF2_ASM --ai-disassembly AI_ASM', '```', '']
    (a.root / a.summary).write_text('\n'.join(summary))
    print(json.dumps({image: dict(collections.Counter(r['verdict'] for r in rows if r['image'] == image))
                      for image, _ in identities}, sort_keys=True))


if __name__ == '__main__':
    main()
