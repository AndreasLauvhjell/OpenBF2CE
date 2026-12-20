"""[CHOSEN, not recovered] Independent reference census for PE twin proofs.

Exported ownership is a census aid, never a recovered function extent. Unknown
owners stay in the census and prevent a global identity claim. Candidate ledger
pairs select comparisons; they do not establish function equivalence.
"""
from bisect import bisect_left, bisect_right
from collections import defaultdict
import re

import server_twins


class Census:
    def __init__(self, ops):
        self.ops = ops
        self.pairs = {int(r['address'], 16): int(r['server'], 16)
                      for r in ops.ledger if r['server']}
        self.users, self.sources, self.indexed = [], [], []
        self.proposals = defaultdict(set)
        self.reverse_proposals = defaultdict(set)
        for side, (pe, ranges, ins) in enumerate(zip(ops.images, ops.ranges, ops.instructions)):
            spans = sorted((s, s+n, entry) for entry, rs in ranges.items() for s, n in rs)
            starts = [s for s, _, _ in spans]
            users, sources, indexed = defaultdict(set), defaultdict(set), set()
            for reloc in pe.relocations:
                offset = pe.off(reloc)
                if offset is None:
                    continue
                value = int.from_bytes(pe.data[offset:offset+4], 'little')
                if pe.section(value) not in ('.data', '.rdata'):
                    continue
                if pe.section(reloc) == '.text':
                    i = bisect_right(starts, reloc) - 1
                    owner = spans[i][2] if i >= 0 and reloc < spans[i][1] else None
                    sources[value].add(('code', owner))
                    if pe.section(value) == '.data':
                        users[value].add(owner)
                else:
                    sources[value].add(('data', reloc))
                    # A pointer loaded through another object may be indexed by
                    # its consumer. Without a direct scalar-width instruction,
                    # no scalar-only use has been established for this base.
                    indexed.add(value)
            # Only a direct absolute memory operand establishes a scalar width.
            # Address materialization, ADD/SUB pointer arithmetic, scaled
            # indexing and escaped pointers all need a complete object bound.
            for pc, raw in ins.items():
                text = getattr(ins, 'texts', {}).get(pc, '')
                i = bisect_left(pe.relocations, pc)
                while i < len(pe.relocations) and pe.relocations[i] <= pc + len(raw) - 4:
                    r = pe.relocations[i] - pc
                    value = int.from_bytes(raw[r:r+4], 'little')
                    if (pe.section(value) in ('.rdata', '.data') and
                            ops.memory_width(text, value) is None):
                        indexed.add(value)
                    i += 1
            self.users.append(users)
            self.sources.append(sources)
            self.indexed.append(indexed)
        # Collect masked-equal exported proposals before any root is accepted.
        # Thus a swapped first user cannot win a processing-order race. The
        # flow/variant routes add proposals in their census pass as well.
        for a, b in self.pairs.items():
            rs = ops.ranges[0].get(a)
            if not rs:
                continue
            row = dict(address=hex(a), server=hex(b), size=str(sum(n for _, n in rs)))
            if not server_twins.compare(row, *ops.images, *ops.ranges, *ops.instructions):
                self.observe(ops.export_items(0, rs), ops.export_items(1, ops.ranges[1][b]))

    def observe(self, left, right):
        for l, r in zip(left, right):
            words = []
            for side, (pc, raw, _) in enumerate((l, r)):
                pe = self.ops.images[side]
                i, values = bisect_left(pe.relocations, pc), []
                while i < len(pe.relocations) and pe.relocations[i] <= pc + len(raw) - 4:
                    offset = pe.relocations[i] - pc
                    value = int.from_bytes(raw[offset:offset+4], 'little')
                    values.append(value)
                    i += 1
                words.append(values)
            for a, b in zip(*words):
                if self.ops.images[0].section(a) == self.ops.images[1].section(b) == '.data':
                    self.propose(a, b)

    def propose(self, a, b):
        self.proposals[a].add(b)
        self.reverse_proposals[b].add(a)

    def conflict(self, a, b):
        return (len(self.proposals.get(a, ())) > 1 or
                len(self.reverse_proposals.get(b, ())) > 1)

    def prepare(self, pairs):
        """Census locally matching routes before solving any global identities."""
        import compiler_variants
        self.prepared_pairs = list(pairs)
        for a, b in self.prepared_pairs:
            try:
                # Exported matching pairs were already included. Other pairs
                # need only their local imported search budgets in this census;
                # actual callee proofs independently decode complete flow.
                rs = [ranges.get(entry) for ranges, entry in zip(self.ops.ranges, (a, b))]
                if not all(rs):
                    continue
                row = dict(address=hex(a), server=hex(b), size=str(sum(n for _, n in rs[0])))
                if not server_twins.compare(row, *self.ops.images, *self.ops.ranges, *self.ops.instructions):
                    continue
                left, right = [flow.body(entry, sum(n for _, n in spans))
                               for flow, entry, spans in zip(self.ops.flows, (a, b), rs)]
                row = dict(address=hex(a), server=hex(b), size=str(left.size))
                if not server_twins.compare(row, *self.ops.images,
                        {a: left.ranges}, {b: right.ranges},
                        {pc: v[0] for pc, v in left.instructions.items()},
                        {pc: v[0] for pc, v in right.instructions.items()}):
                    self.observe(self.ops.items(left), self.ops.items(right))
                else:
                    reason, _ = compiler_variants.compare(*self.ops.images, left, right,
                        self.ops.twins, self.ops.security,
                        tuple(flow.return_cleanup for flow in self.ops.flows),
                        target_check=lambda x, y: None)
                    if not reason:
                        remove = [compiler_variants.strip(body, self.ops.security if side else None)[0]
                                  for side, body in enumerate((left, right))]
                        self.observe(self.ops.items(left, remove[0]), self.ops.items(right, remove[1]))
            except ValueError:
                pass
        self.ops.anchor_initializers()

    def correspondence(self, a, b):
        left, right = self.users[0][a], self.users[1][b]
        # Threshold: complete set correspondence, not one overlapping user or
        # a percentage. Every census user must have a candidate function pair;
        # the proof graph separately proves every such pair under this route.
        if (not left or None in left or None in right or
                any(x not in self.pairs for x in left) or
                {self.pairs[x] for x in left} != right):
            return None
        return {(x, self.pairs[x]) for x in left}

    def independent_end(self, side, address, end):
        """An indexed base cannot end at an interior-only reference.

        A materialized/indexed base from another owning function, or a relocated
        reference from outside the growing object, supplies the next object.
        Plain scalar, same-user and in-object references remain interior.
        """
        sources = self.sources[side]
        base_users = {s for s in sources[address] if s[0] == 'code'}
        refs = self.ops.references_by_section[side].get(self.ops.images[side].section(address), [])
        for candidate in refs[bisect_right(refs, address):]:
            if candidate >= end:
                break
            origins = sources[candidate]
            if any((kind == 'code' and owner is not None and (kind, owner) not in base_users
                    and candidate in self.indexed[side]) or
                   (kind == 'data' and not address <= owner < candidate)
                   for kind, owner in origins):
                return candidate
        raise ValueError('unknown indexed object extent')
