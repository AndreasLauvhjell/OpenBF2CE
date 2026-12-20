"""[CHOSEN, not recovered] Compare the references hidden by twin signatures.

Every callee requires counterpart evidence, independently of its own body row.
Body comparison is tried first; exact source, established table/import and
independently proved caller positions supply the alternatives.
Fallback pairs form a finite dependency graph, compared by the caller's route.
Strongly connected components use coinduction: assume all their pairings while
checking every member, then accept the group only when every local comparison
and every outgoing dependency passes (the standard bisimulation argument).
Memoised graph traversal replaces the acyclic depth bound. A cached proof still
replays its global-map requirements in the current root transaction.

Strings must occupy their entire reference-bounded object, except zero padding
to the next four-byte alignment. Indexed bases ignore interior-only references.
Vtables end at the next proved RTTI locator or first non-code word in both images.
Writable identities require complete reference-set correspondence through proved
function pairs. Single-user/circular identities need independent initialization
or neighbour anchors. Nonzero writable initializers use the target rule too.
"""
from bisect import bisect_left, bisect_right
from collections import deque
import csv
import json
import hashlib
import re

import compiler_variants
import pe_flow
import server_twins
import seh_scope
import cpp_eh_context
from twin_evidence import Census
from callee_correspondence import Correspondence, citation_files
from pe_data import Evidence

CALLEE_BUDGET = 32768  # Search bound only; never a claimed function extent.


def input_digest(root, ledger):
    digest = hashlib.sha256()
    # Joint-citation refusals inspect declaration and unrelated citation files
    # too. A cached proof must bind every file in that census.
    for path in citation_files(root):
        digest.update(path.relative_to(root).as_posix().encode())
        digest.update(path.read_bytes())
    for name in ('server_twins.py', 'twin_routes.py', 'twin_operands.py',
                 'compiler_variants.py', 'pe_flow.py', 'twin_controls.py', 'twin_evidence.py',
                 'callee_correspondence.py', 'pe_data.py', 'seh_scope.py', 'client_pairings.py',
                 'cpp_eh_context.py', 'exception_context.py', 'memory_library_pair.py',
                 'memory_image_certificate.py', 'twin_imports.py'):
        digest.update((root / 'tools/tracks' / name).read_bytes())
    for name in ('twin-operand-scope.csv', 'twin-export-pass-scope.csv', 'twin-cleanup-scope.csv',
                 'twin-candidate-scope.csv', 'twin-callee-scope.csv', 'twin-string-scope.csv'):
        digest.update((root / 'tools/tracks/fixtures' / name).read_bytes())
    digest.update(json.dumps([(r['address'], r['server'], r['kind'], r['size'])
                              for r in ledger], separators=(',', ':')).encode())
    for name in ('docs/tracks/bf2/ledger.csv', 'docs/tracks/client/names.csv',
                 'docs/tracks/client/memory-library-inputs.json',
                 'docs/tracks/client/memory-library-certificate.json',
                 'out/name-map/class-evidence.json'):
        path = root / name
        if path.exists():
            digest.update(path.read_bytes())
    known_path = root / 'out/name-map/class-evidence.json'
    if known_path.exists():
        known = json.loads(known_path.read_text())['known']
        paths = {r.get('via', '').partition(':')[0] for r in known}
        names_path = root / 'docs/tracks/client/names.csv'
        if names_path.exists():
            with names_path.open(newline='') as stream:
                paths.update(r.get('via', '').partition(':')[0] for r in csv.DictReader(stream))
        for file in sorted(paths):
            path = root / file
            if path.is_file():
                digest.update(file.encode())
                digest.update(path.read_bytes())
    digest.update((root / 'Code/BF2/External/zlib-1.2.3/crc32.h').read_bytes())
    path = root / 'docs/tracks/client/bodies.csv'
    if path.exists():
        with path.open(newline='') as stream:
            source_rows = [r for r in csv.DictReader(stream) if r['body'] and
                           r['evidence'] not in ('server-twin', 'compiler-variant-twin', 'console-registration')]
        digest.update(json.dumps(source_rows, sort_keys=True).encode())
        for file in sorted({r['file'] for r in source_rows if r['file']}):
            path = root / file
            if path.is_file():
                digest.update(file.encode())
                digest.update(path.read_bytes())
    return digest.hexdigest()


def callee_twins(ledger):
    result = {int(r['address'], 16): int(r['server'], 16)
              for r in ledger if r.get('kind') == 'same' and r['server']}
    if result.get(0x5c94e0) == 0x569910:
        del result[0x5c94e0]
    return result


class Operands:
    def __init__(self, images, ranges, instructions, flows, ledger, security):
        self.images, self.ranges, self.instructions = images, ranges, instructions
        # [CHOSEN, not recovered] Evidence-only provider policy. Ordinary
        # verification never enables it; only the non-publishing dry run does.
        self.memory_library_candidate = None
        self.cpp_objects, self.cpp_owned = [{}, {}], [{}, {}]
        self.flows, self.security = flows, security
        self.twins = callee_twins(ledger)
        self.ledger = ledger
        self.correspondence = Correspondence(ledger)
        self.counterpart_details = {}
        self.counterpart_rules = {}
        self.call_sites = set()
        self.globals, self.reverse = {}, {}
        self.events = []
        self.pending = {}
        self.audit = []
        self.relocations = [set(pe.relocations) for pe in images]
        self.cache = {}
        self.graph = {}
        self.origins = {}
        self.building = None
        self.references_by_section = []
        for pe, ins in zip(images, instructions):
            references = set()
            for address in pe.relocations:
                offset = pe.off(address)
                if offset is not None and pe.off(address + 3) == offset + 3:
                    references.add(int.from_bytes(pe.data[offset:offset + 4], 'little'))
            for text in getattr(ins, 'texts', {}).values():
                references.update(int(value, 16) for value in re.findall(r'\b0x([0-9a-f]+)\b', text))
            sections = {}
            for address in references:
                section = pe.section(address)
                if section:
                    sections.setdefault(section, []).append(address)
            self.references_by_section.append({s: sorted(xs) for s, xs in sections.items()})
        # CALL destinations establish entries even when Ghidra exported no body.
        for flow, ins in zip(flows, instructions):
            flow.entries.update(target for pc, raw in ins.items()
                                if raw[:1] == b'\xe8' and (target := pe_flow.relative(raw, pc)) is not None)
        for side, (pe, ins) in enumerate(zip(images, instructions)):
            if hasattr(pe, 'vtable_heads'):
                continue
            pe.vtable_heads = set()
            texts = getattr(ins, 'texts', {})
            for pc, raw in ins.items():
                # A relocated object/stack vptr publication attests the table
                # head. A read-only record merely starting with a code pointer
                # must not be silently treated as a vtable and lose its tail.
                if (len(raw) < 6 or raw[0] != 0xc7 or
                        pc + len(raw) - 4 not in self.relocations[side] or
                        not re.fullmatch(r'mov dword ptr \[[^]]+\], 0x[0-9a-f]+', texts.get(pc, ''))):
                    continue
                value = int.from_bytes(raw[-4:], 'little')
                if (pe.section(value) == '.rdata' and value in self.relocations[side] and
                        pe.section(int.from_bytes(self.read(side, value, 4), 'little')) == '.text'):
                    pe.vtable_heads.add(value)
        self.census = Census(self)
        self.anchor_initializers()
        self.data_evidence = [Evidence(self, side) for side in range(len(images))]
        for record, ins in zip(self.data_evidence, instructions):
            record.rtti_tables()
            record.exception_descriptors(ins)
        self.constant_source = None
        self.cpp_refusals = {}
        if len(self.flows) == 2 and all(isinstance(flow, pe_flow.Flow) for flow in self.flows):
            for pair in cpp_eh_context.PARENTS:
                if all(pe.section(entry) == '.text' for pe, entry in zip(self.images, pair)):
                    try:
                        self.cpp_pair(pair)
                    except ValueError as error:
                        self.cpp_refusals[pair] = str(error)

    def establish_constants(self, source):
        """Recheck the complete upstream initializer against each current image."""
        self.constant_source = source
        for record, ins in zip(self.data_evidence, self.instructions):
            record.zlib_tables(source, ins)

    def anchor_initializers(self):
        self.initial_anchors = {}
        for a, bs in self.census.proposals.items():
            if len(bs) != 1:
                continue
            b = next(iter(bs))
            if self.census.conflict(a, b) or not self.census.correspondence(a, b):
                continue
            try:
                sizes = [self.extent(side, x) for side, x in enumerate((a, b))]
                if sizes[0] != sizes[1] or sizes[0] > 4096:
                    continue
                raw = [self.read(side, x, sizes[side]) for side, x in enumerate((a, b))]
                # Relocated initializers are checked later through the graph;
                # only equal non-pointer bytes seed positional anchors here.
                if raw[0] == raw[1] and any(raw[0]) and not any(
                        bisect_left(pe.relocations, x) != bisect_left(pe.relocations, x+sizes[side])
                        for side, (pe, x) in enumerate(zip(self.images, (a, b)))):
                    self.initial_anchors[a] = b
            except ValueError:
                pass

    def begin(self):
        self.events, self.pending = [], {}
        self.refusal_witness = None

    def commit(self):
        self.globals.update(self.pending)
        self.reverse.update({b: a for a, b in self.pending.items()})

    def record(self, row, route, reason):
        self.audit.append(dict(address=row['address'], server=row['server'], route=route,
                               reason=reason, witness=self.refusal_witness if reason else None,
                               dependencies=list(self.events) if not reason else []))

    def read(self, side, address, size):
        pe = self.images[side]
        if pe.section(address) == '.data' and '.data' in getattr(pe, 'extents', {}):
            start, virtual_size, raw, raw_size = pe.extents['.data']
            if size > 0 and start <= address and address+size <= start+virtual_size:
                offset = address-start
                count = max(0, min(size, raw_size-offset))
                if not count or raw+offset+count <= len(pe.data):
                    # PE loader zero-fill is an initial value, not an unknown
                    # on-disk read. Never apply this rule to read-only objects.
                    return pe.data[raw+offset:raw+offset+count] + b'\0' * (size-count)
        off = pe.off(address)
        if (off is None or size <= 0 or pe.off(address + size - 1) != off + size - 1
                or off + size > len(pe.data)):
            raise ValueError('unreadable relocated data')
        return pe.data[off:off + size]

    def target(self, a, b, route, depth):
        try:
            self.prove(('callee', route, a, b), depth)
        except ValueError as error:
            if str(error).startswith('unproven callee counterpart '):
                raise
            raise ValueError(f'unproven callee counterpart {a:#010x}->{b:#010x}: {error}') from error

    def callee(self, route, a, b):
        """Decode complete flow independently of exported range lengths/entries."""
        contextual = None
        cpp = None
        known_cpp = [self.cpp_owned[side].get(entry) for side, entry in enumerate((a, b))]
        try:
            if any(known_cpp):
                cpp, bodies = self.cpp_pair((a, b))
                left, right = bodies
            else:
                left, right = [flow.body(entry, CALLEE_BUDGET)
                               for flow, entry in zip(self.flows, (a, b))]
        except ValueError as extent_error:
            if not all(isinstance(flow, pe_flow.Flow) for flow in self.flows):
                raise
            prefixes = [self.read(side, entry, 8) for side, entry in enumerate((a, b))]
            if all(raw.startswith(bytes.fromhex('558bec6aff68')) for raw in prefixes):
                try:
                    cpp, bodies = self.cpp_pair((a, b))
                except ValueError:
                    raise extent_error
                left, right = bodies
            elif all(raw.startswith((bytes.fromhex('8b45ec8945e4'), bytes.fromhex('8b65e8eb')))
                     for raw in prefixes):
                contextual = seh_scope.paired(self.flows, (a, b))
                if contextual is None:
                    raise
                left, right = [record.body for record in contextual]
            else:
                raise
        try:
            origins = (left.entry, right.entry) if cpp else (a, b)
            row = dict(address=hex(origins[0]), server=hex(origins[1]), size=str(left.size))
            reason = '' if contextual else server_twins.compare(row, *self.images,
                {origins[0]: left.ranges}, {origins[1]: right.ranges},
                {pc: v[0] for pc, v in left.instructions.items()},
                {pc: v[0] for pc, v in right.instructions.items()})
            if reason:
                raise ValueError('callee fallback: ' + reason)
            if ([[pc-a for pc in ts] for _, ts in left.tables] !=
                    [[pc-b for pc in ts] for _, ts in right.tables]):
                raise ValueError('callee fallback switch destinations')
            self.census.observe(self.items(left), self.items(right))
            self.references(self.items(left), self.items(right), route,
                            ranges=(left.ranges, right.ranges))
        except ValueError as error:
            if contextual or cpp or 'incomplete disassembly' in str(error):
                raise
            if self.building is not None:
                self.graph[self.building]['edges'].clear()
                self.events.clear()
            try:
                self.variant(left, right)
            except ValueError:
                raise error
        self.events.append(('callee-body', route, a, b, 0))
        if contextual:
            self.events.append(('seh3-context', route, contextual[0].scope, contextual[1].scope, 0))
        if cpp:
            self.events.append(('cpp-eh-context', route, cpp[0]['info'], cpp[1]['info'], 0))

    def cpp_pair(self, entries):
        parents = [self.cpp_owned[side].get(entry, {}).get('parent', entry)
                   for side, entry in enumerate(entries)]
        records = cpp_eh_context.paired(self.images, parents)
        if entries[0]-parents[0] != entries[1]-parents[1]:
            raise ValueError('different C++ exception context role')
        for flow, record in zip(self.flows, records):
            established = {record['handler'], record['runtime_entry']}
            if not established <= flow.entries:
                flow.entries.update(established)
                flow.cache.clear()
        owned = [cpp_eh_context.owned_body(flow, record, CALLEE_BUDGET)
                 for flow, record in zip(self.flows, records)]
        bodies = [body for body, _ in owned]
        left, right = bodies
        reason = server_twins.compare(dict(address=hex(left.entry), server=hex(right.entry), size=str(left.size)),
            *self.images, {left.entry: left.ranges}, {right.entry: right.ranges},
            {pc: raw for pc, (raw, _) in left.instructions.items()},
            {pc: raw for pc, (raw, _) in right.instructions.items()})
        if reason:
            raise ValueError('different C++ exception context code: ' + reason)
        added = False
        for side, record in enumerate(records):
            for object_ in record['objects']:
                address, bound = object_['address'], (object_['role'], object_['size'])
                prior = self.cpp_objects[side].get(address)
                if prior is not None and prior != bound:
                    raise ValueError('ambiguous C++ exception metadata bound')
                added |= prior is None
                self.cpp_objects[side][address] = bound
            for entry in (record['parent'], *(r['target'] for r in record['catches']), *owned[side][1]):
                prior = self.cpp_owned[side].get(entry)
                if prior and prior['parent'] != record['parent']:
                    raise ValueError('C++ handler shared by different parents')
                added |= prior is None
                self.cpp_owned[side][entry] = record
        if added:
            for node in [node for node, (reason, _) in self.cache.items() if reason]:
                del self.cache[node]
        return records, bodies

    def prove(self, key, depth):
        if self.building is not None:
            self.graph[self.building]['edges'].add(key)
            return
        while True:
            saved = list(self.events), dict(self.pending)
            try:
                return self._prove(key, depth)
            except ValueError as error:
                # Try alternatives only on the failed body's path, after the
                # equality attempt (including its outgoing obligations) failed.
                witness = self.origins.get(key) or self.refusal_witness
                parents = {}
                reachable, todo = set(), [key]
                while todo:
                    node = todo.pop()
                    if node in reachable:
                        continue
                    reachable.add(node)
                    todo.extend(self.graph.get(node, {}).get('edges', ()))
                for node, facts in self.graph.items():
                    if node not in reachable:
                        continue
                    for child in facts['edges']:
                        parents.setdefault(child, set()).add(node)
                todo, seen, chosen, missing_pair = deque([witness]), set(), None, None
                while todo:
                    node = todo.popleft()
                    if node is None or node in seen:
                        continue
                    seen.add(node)
                    if node[0] == 'callee':
                        if missing_pair is None:
                            missing_pair = node[2:4]
                        alternative = self.correspondence.alternative(node[2], node[3], include_callers=False)
                        if alternative is None:
                            imports = []
                            for side, entry in enumerate(node[2:4]):
                                try:
                                    body = self.flows[side].body(entry, CALLEE_BUDGET)
                                except ValueError:
                                    imports.append(None)
                                    continue
                                slot = pe_flow.import_thunk(body)
                                name = self.images[side].imports.get(slot)
                                imports.append((name.split('!')[0].lower(), name.split('!', 1)[1]) if name else None)
                            if self.import_pair(imports):
                                alternative = 'c', 'import thunk ' + repr(imports[0])
                        if alternative is None:
                            alternative = self.correspondence.alternative(node[2], node[3],
                                excluded={key[2:4], node[2:4]})
                        if alternative and not any(e[0].startswith('counterpart-')
                                                  for e in self.cache.get(node, ('', ()))[1]):
                            chosen = node, alternative
                            break
                    todo.extend(sorted(parents.get(node, ())))
                if chosen is None:
                    if missing_pair:
                        raise ValueError(f'unproven callee counterpart {missing_pair[0]:#010x}->{missing_pair[1]:#010x}: {error}') from error
                    raise
                node, (rule, detail) = chosen
                self.counterpart_details[node[2:4], rule] = detail
                self.counterpart_rules[node] = rule
                # Failed certificates may depend on the newly established
                # counterpart. Successful proofs remain memoised.
                for failed in [n for n, (reason, _) in self.cache.items() if reason]:
                    del self.cache[failed]
                self.graph[node] = dict(edges=set(), events=[], reason='')
                dependencies = self.correspondence.table_dependencies.get(node[2:4], ()) if rule == 'c' else ()
                if rule == 'd':
                    witnesses = self.correspondence.callers[node[2:4]] - {key[2:4], node[2:4]}
                    dependencies = tuple(e for caller in sorted(witnesses)
                        for e in self.correspondence.caller_proofs[caller])
                self.cache[node] = '', (*dependencies, ('counterpart-' + rule, node[1], *node[2:4], 0))
                self.origins[node] = None
                self.events, self.pending = saved

    def _prove(self, key, depth):
        """Check local obligations, then solve SCCs dependency first, without recursion."""
        if self.building is not None:
            self.graph[self.building]['edges'].add(key)
            return
        if key not in self.cache:
            saved_events = self.events
            work, queued = deque([key]), {key}
            created, failed = set(), None
            try:
                while work:
                    node = work.popleft()
                    if node in self.cache:
                        continue
                    kind, route, a, b = node
                    self.counterpart_rules.pop(node, None)
                    facts = self.graph[node] = dict(edges=set(), events=[], reason='')
                    created.add(node)
                    self.building, self.events = node, facts['events']
                    try:
                        if kind == 'callee':
                            self.callee(route, a, b)
                        elif kind == 'object':
                            self.object(a, b, route)
                        else:
                            self.global_object(a, b, route)
                    except ValueError as error:
                        facts['reason'] = str(error)
                    if facts['reason']:
                        failed = node
                        break
                    for child in sorted(facts['edges']):
                        if child not in queued and child not in self.cache:
                            work.append(child)
                            queued.add(child)
            finally:
                self.building, self.events = None, saved_events
            if failed is not None:
                # One reachable local failure suffices to refuse this root.
                # Cache no unvisited/assumed success and retain only a complete
                # refusal certificate. Other dependencies can be proved later.
                reason = self.graph[failed]['reason']
                for node in {key, failed}:
                    self.cache[node] = reason, ()
                    self.origins[node] = failed
                self.refusal_witness = failed
                raise ValueError(reason)
            # Kosaraju's iterative DFS: no Python call-depth dependence.
            nodes = queued - self.cache.keys()
            visited, order, reverse = set(), [], {n: set() for n in nodes}
            for node in nodes:
                for child in self.graph[node]['edges'] & nodes:
                    reverse[child].add(node)
            for start in sorted(nodes):
                if start in visited:
                    continue
                visited.add(start)
                stack = [(start, iter(sorted(self.graph[start]['edges'] & nodes)))]
                while stack:
                    node, children = stack[-1]
                    child = next(children, None)
                    if child is None:
                        order.append(node)
                        stack.pop()
                    elif child not in visited:
                        visited.add(child)
                        stack.append((child, iter(sorted(self.graph[child]['edges'] & nodes))))
            visited, components = set(), []
            for start in reversed(order):
                if start in visited:
                    continue
                group, stack = set(), [start]
                visited.add(start)
                while stack:
                    node = stack.pop()
                    group.add(node)
                    for parent in reverse[node] - visited:
                        visited.add(parent)
                        stack.append(parent)
                components.append(group)
            for group in reversed(components):
                reason, events, origin = '', set(), None
                for node in sorted(group):
                    facts = self.graph[node]
                    initial_anchor = any(child not in group and not self.cache[child][0]
                                         for child in facts.get('initializer_edges', ()))
                    if node[0] == 'global' and not (facts.get('anchored') or initial_anchor):
                        # Reference identities must already be established
                        # outside this circular group. A mapping cannot prove
                        # its own users and then cite them as independent proof.
                        established = [child for child in facts['edges'] - group
                                       if child[0] == 'callee' and not self.cache[child][0]]
                        count = min(len({child[2] for child in established}),
                                    len({child[3] for child in established}))
                        if count < 2 and not facts['reason']:
                            facts['reason'] = 'unestablished writable global reference identities'
                    if not reason and facts['reason']:
                        reason, origin = facts['reason'], node
                    events.update(facts['events'])
                    for child in sorted(facts['edges'] - group):
                        refusal, dependencies = self.cache[child]
                        if not reason and refusal:
                            reason, origin = refusal, self.origins[child]
                        events.update(dependencies)
                if len(group) > 1 or any(n in self.graph[n]['edges'] for n in group):
                    events.update(('coinductive-group', r, a, b, 0) for _, r, a, b in group)
                result = reason, tuple(sorted(events)) if not reason else ()
                for node in group:
                    self.cache[node] = result
                    self.origins[node] = origin
        reason, events = self.cache[key]
        if reason:
            self.refusal_witness = self.origins[key]
            raise ValueError(reason)
        for kind, route, a, b, _ in events:
            if kind == 'global-map':
                if self.census.conflict(a, b):
                    raise ValueError(f'writable global mapping conflict {a:#010x}->{b:#010x}')
                self.pending[a] = b
            self.events.append((kind, route, a, b, depth))

    def import_pair(self, identities):
        if all(identities) and identities[0] == identities[1]:
            return True
        return bool(self.memory_library_candidate and
                    self.memory_library_candidate.allows(*identities))

    def data(self, a, b, texts, route, depth):
        sections = [pe.section(x) for pe, x in zip(self.images, (a, b))]
        imports = [pe.imports.get(x) for pe, x in zip(self.images, (a, b))]
        if any(imports):
            identities = [(n.split('!', 1)[0].lower(), n.split('!', 1)[1]) if n else None for n in imports]
            if not self.import_pair(identities):
                raise ValueError('different import module or name')
            return
        if '.text' in sections:
            if sections != ['.text', '.text']:
                raise ValueError('different relocated operand class')
            self.target(a, b, route, depth)
            return
        if sections == ['.data', '.data']:
            # Data records can introduce mappings too, not only paired code
            # operands seen by the preliminary census. Settle every consumer
            # if such a later dependency exposes a conflict.
            self.census.propose(a, b)
            if self.census.conflict(a, b):
                raise ValueError(f'writable global mapping conflict {a:#010x}->{b:#010x}')
            widths = [self.memory_width(text, x) for text, x in zip(texts, (a, b))]
            if all(widths):
                if widths[0] != widths[1]:
                    raise ValueError('different writable access widths')
                raw = [self.read(side, x, widths[side]) for side, x in enumerate((a, b))]
                if any(raw[0]) or any(raw[1]):
                    self.object_bytes(a, b, widths[0], route, depth, 'different writable initial value')
            self.prove(('global', route, a, b), depth)
            return
        if sections != ['.rdata', '.rdata']:
            raise ValueError('unknown relocated data class')
        widths = []
        for text, address in zip(texts, (a, b)):
            # Only a direct absolute memory operand proves an accessed width;
            # LEA and pointer immediates instead need a complete string/table.
            match = re.search(r'\b(byte|word|dword|qword|tbyte|xmmword) ptr \[0x' + f'{address:x}' + r'\]', text) if not text.startswith('lea ') else None
            widths.append({'byte': 1, 'word': 2, 'dword': 4, 'qword': 8,
                           'tbyte': 10, 'xmmword': 16}[match[1]] if match else None)
        if all(widths):
            if widths[0] != widths[1]:
                raise ValueError('different read-only accessed bytes')
            self.object_bytes(a, b, widths[0], route, depth, 'different read-only accessed bytes')
            return
        self.prove(('object', route, a, b), depth)

    @staticmethod
    def memory_width(text, address):
        match = re.search(r'\b(byte|word|dword|qword|tbyte|xmmword) ptr \[0x' +
                          f'{address:x}' + r'\]', text) if not text.startswith('lea ') else None
        return {'byte': 1, 'word': 2, 'dword': 4, 'qword': 8,
                'tbyte': 10, 'xmmword': 16}[match[1]] if match else None

    def extent(self, side, address, indexed=False):
        pe = self.images[side]
        if hasattr(self, 'data_evidence'):
            evidence = self.data_evidence[side]
            if address in evidence.constants:
                return evidence.constants[address]['size']
            if address in evidence.descriptors:
                return evidence.descriptors[address]['size']
            if address in evidence.tables:
                return evidence.tables[address]['size']
        section = pe.section(address)
        if section not in pe.extents:
            raise ValueError('unknown read-only object extent')
        start, size, _, _ = pe.extents[section]
        if not start <= address < start + size:
            raise ValueError('unknown read-only object extent')
        if indexed and hasattr(self, 'census') and address in self.census.indexed[side]:
            return self.census.independent_end(side, address, start + size) - address
        refs = self.references_by_section[side].get(section, [])
        index = bisect_right(refs, address)
        end = min(refs[index], start + size) if index < len(refs) else start + size
        # The next table's locator belongs to that table, never this one's slots.
        if address in pe.vtable_heads and end in pe.vtable_heads and self.rtti_locator(side, end):
            end -= 4
        if end <= address:
            raise ValueError('unknown read-only object extent')
        return end - address

    def global_object(self, a, b, route):
        if self.census.conflict(a, b):
            raise ValueError(f'writable global mapping conflict {a:#010x}->{b:#010x}')
        descriptors = [e.descriptors.get(x) for e, x in zip(self.data_evidence, (a, b))]
        if any(descriptors):
            if (not all(descriptors) or descriptors[0]['name'] != descriptors[1]['name'] or
                    descriptors[0]['size'] != descriptors[1]['size']):
                raise ValueError('different writable initial value')
            tables = [e.tables.get(d['vptr']) for e, d in zip(self.data_evidence, descriptors)]
            if any(not t or t['name'] != '.?AVtype_info@@' or t['offset'] != 0 for t in tables):
                raise ValueError('unproved writable global reference identity')
            # A consumed exception descriptor's complete decorated name is an
            # independent identity anchor. Its format supplies the bound, not
            # nearby objects or partial stores. The vptr and every slot still
            # require their ordinary complete dependency proofs.
            if self.building is not None:
                self.graph[self.building]['anchored'] = True
            self.object_bytes(a, b, descriptors[0]['size'], route, 0, 'different writable initial value')
            self.events.append(('exception-type-descriptor', route, a, b, 0))
            self.events.append(('global-map', route, a, b, 0))
            return
        sizes = [self.extent(side, x, indexed=True) for side, x in enumerate((a, b))]
        if sizes[0] != sizes[1] or sizes[0] > 4096:
            raise ValueError('unknown writable global size')
        raw = [self.read(side, x, sizes[side]) for side, x in enumerate((a, b))]
        initialized = any(raw[0]) or any(raw[1])
        literal = [bytearray(data) for data in raw]
        imported_initializer = False
        for side, x in enumerate((a, b)):
            pe = self.images[side]
            left, right = bisect_left(pe.relocations, x), bisect_left(pe.relocations, x+sizes[side])
            for reloc in pe.relocations[left:right]:
                offset = reloc-x
                target = int.from_bytes(raw[side][offset:offset+4], 'little')
                imported_initializer |= target in pe.imports
                literal[side][offset:offset+4] = b'\0' * 4
        literal_anchor = any(literal[0]) or any(literal[1])
        if initialized:
            self.object_bytes(a, b, sizes[0], route, 0, 'different writable initial value')
        initializer_edges = (set(self.graph[self.building]['edges'])
                             if self.building is not None else set())
        users = self.census.correspondence(a, b)
        if not users:
            raise ValueError('unproved writable global reference identity')
        neighbours = []
        if not literal_anchor and not imported_initializer:
            lower = [x for x, y in self.initial_anchors.items()
                     if 0 < a-x <= 256 and b-y == a-x]
            upper = [x for x, y in self.initial_anchors.items()
                     if 0 < x-a <= 256 and y-b == x-a]
            if lower and upper:
                neighbours = [max(lower), min(upper)]
                for x in neighbours:
                    self.prove(('global', route, x, self.initial_anchors[x]), 0)
        anchored = literal_anchor or imported_initializer or bool(neighbours)
        if (min(len({x for x, _ in users}), len({y for _, y in users})) < 2 and
                not anchored and not initializer_edges):
            raise ValueError('unanchored single-user writable global')
        if self.building is not None:
            self.graph[self.building]['anchored'] = anchored
            # A pointer initializer proves a second anchor only when its target
            # was established outside this mapping's circular proof group.
            self.graph[self.building]['initializer_edges'] = initializer_edges
        for x, y in sorted(users):
            self.target(x, y, route, 0)
        self.events.append(('global-map', route, a, b, 0))

    def rtti_locator(self, side, head):
        """Require the complete relocated COL/type/hierarchy record chain."""
        try:
            evidence = self.data_evidence[side] if hasattr(self, 'data_evidence') else None
            if evidence is None or len(evidence.relocations) != len(self.images[side].relocations):
                evidence = Evidence(self, side)
            evidence.locator(head)
            return True
        except ValueError:
            return False

    @staticmethod
    def terminated(raw, unit, address=0):
        """A nonempty printable string, including a terminator within the object."""
        for offset in range(0, len(raw) - unit + 1, unit):
            if not any(raw[offset:offset + unit]):
                if not offset:
                    return None  # Zero-leading numeric objects are not empty literals.
                try:
                    text = raw[:offset].decode('ascii' if unit == 1 else 'utf-16-le')
                except UnicodeError:
                    return None
                if all(c.isprintable() or c in '\t\r\n' for c in text):
                    end = offset + unit
                    # The whole reference-bounded object must be this string.
                    # Only zero fill up to the next alignment may follow NUL.
                    padding = (-(address + end)) % 4
                    if len(raw) <= end + padding and not any(raw[end:]):
                        return raw[:end]
                return None
        return None

    def object_bytes(self, a, b, size, route, depth, difference='different read-only object bytes'):
        raw = [bytearray(self.read(side, address, size)) for side, address in enumerate((a, b))]
        offsets = []
        for side, address in enumerate((a, b)):
            relocs = self.images[side].relocations
            left, right = bisect_left(relocs, address - 3), bisect_left(relocs, address + size)
            positions = [x - address for x in relocs[left:right]]
            if any(x < 0 or x + 4 > size for x in positions):
                raise ValueError('partial read-only object relocation')
            offsets.append(positions)
        if offsets[0] != offsets[1]:
            raise ValueError('different read-only object relocation masks')
        targets = [(int.from_bytes(raw[0][n:n+4], 'little'),
                    int.from_bytes(raw[1][n:n+4], 'little')) for n in offsets[0]]
        for n in offsets[0]:
            for data in raw:
                data[n:n+4] = b'\0' * 4
        if raw[0] != raw[1]:
            raise ValueError(difference)
        for x, y in targets:
            self.data(x, y, ('', ''), route, depth)

    def object(self, a, b, route):
        cpp = [records.get(x) for records, x in zip(self.cpp_objects, (a, b))]
        if any(cpp):
            if not all(cpp) or cpp[0] != cpp[1]:
                raise ValueError('unproved C++ exception metadata role or bound')
            self.object_bytes(a, b, cpp[0][1], route, 0)
            self.events.append(('cpp-eh-metadata', route, a, b, 0))
            return
        constants = [e.constants.get(x) for e, x in zip(self.data_evidence, (a, b))]
        if any(constants):
            if (not all(constants) or constants[0]['index'] != constants[1]['index'] or
                    constants[0]['size'] != constants[1]['size']):
                raise ValueError('different read-only object bytes')
            self.object_bytes(a, b, constants[0]['size'], route, 0)
            self.events.append(('zlib-crc-table', route, a, b, 0))
            return
        rtti = [e.tables.get(x) for e, x in zip(self.data_evidence, (a, b))]
        tables = [address in pe.vtable_heads or address in e.locator_candidates
                  for pe, e, address in zip(self.images, self.data_evidence, (a, b))]
        if any(tables):
            if not all(tables):
                raise ValueError('different relocated operand class')
            if any(rtti) or any(x in e.locator_candidates for e, x in zip(self.data_evidence, (a, b))):
                if not all(rtti):
                    raise ValueError('unknown vtable extent: incomplete RTTI')
                if any(rtti[0][key] != rtti[1][key] for key in ('name', 'offset', 'construction', 'hierarchy')):
                    raise ValueError('unknown vtable extent: different RTTI identity')
            sizes = [self.vtable_extent(side, address) for side, address in enumerate((a, b))]
            if sizes[0] != sizes[1]:
                raise ValueError('unknown vtable extent: different leading code-slot counts')
            self.object_bytes(a, b, sizes[0], route, 0, 'different vtable slot bytes')
            if all(rtti):
                self.events.append(('rtti-vtable', route, a, b, 0))
            self.events.append(('vtable-object', route, a, b, 0))
            return
        # Establish the complete base extent before trying a string type. An
        # interior reference after a printable first word cannot turn the
        # leading fragment of an indexed table into a one-character literal.
        sizes = [self.extent(side, address, indexed=True) for side, address in enumerate((a, b))]
        raw = [self.read(side, address, size) for side, (address, size) in enumerate(zip((a, b), sizes))]
        # Prefer UTF-16 over its one-character ASCII prefix; a last wide
        # character must not disappear behind the first high-byte zero.
        narrow = [self.terminated(data, 1, address) for data, address in zip(raw, (a, b))]
        wide = [self.terminated(data, 2, address) for data, address in zip(raw, (a, b))]
        if all(s is not None and len(s) > 2 for s in narrow):
            units = (1,)
        elif any(s is not None for s in wide):
            units = (2,)  # Never fall back to a wide string's ASCII first character.
        else:
            units = (1,)
        for unit in units:
            strings = [self.terminated(data, unit, address) for data, address in zip(raw, (a, b))]
            if all(s is not None for s in strings):
                lengths = [len(s) for s in strings]
                # Strings cannot hide pointer relocation words.
                if any(bisect_left(pe.relocations, address - 3) !=
                       bisect_left(pe.relocations, address + length)
                       for address, length, pe in zip((a, b), lengths, self.images)):
                    continue
                if strings[0] != strings[1]:
                    raise ValueError('different read-only string bytes')
                self.events.append(('string-object', route, a, b, 0))
                return
        if sizes[0] != sizes[1]:
            raise ValueError('unknown read-only object extent: different lengths')
        self.object_bytes(a, b, sizes[0], route, 0)
        self.events.append(('readonly-object', route, a, b, 0))

    def vtable_extent(self, side, address):
        evidence = self.data_evidence[side]
        if address in evidence.tables:
            return evidence.tables[address]['size']
        if address in evidence.locator_candidates:
            raise ValueError('unknown vtable extent: incomplete RTTI')
        pe = self.images[side]
        section = pe.extents.get('.rdata')
        if section is None or address % 4:
            raise ValueError('unknown vtable extent')
        end = section[0] + section[1]
        pc = address
        while pc + 4 <= end:
            if pc != address and pc in pe.vtable_heads:
                # Adjacent heads without a proved locator do not distinguish
                # this class's tail from the next class's leading slots.
                raise ValueError('unknown vtable extent: adjacent head without RTTI')
            if pc + 4 in pe.vtable_heads and self.rtti_locator(side, pc + 4):
                break
            target = int.from_bytes(self.read(side, pc, 4), 'little')
            if pe.section(target) != '.text':
                break
            if pc not in self.relocations[side]:
                raise ValueError('unproved vtable code relocation')
            pc += 4
        if pc == address or pc + 4 > end:
            raise ValueError('unknown vtable extent')
        return pc - address

    def references(self, left, right, route, depth=0, ranges=None):
        if len(left) != len(right):
            raise ValueError('different operand instruction count')
        # Census every aligned site before evaluating the first obligation.
        # A refused earlier reference must not hide later unproven pairings.
        owner = tuple(min(a for a, _ in rs) for rs in ranges) if ranges else (0, 0)
        for l, r in zip(left, right):
            targets = [pe_flow.relative(raw, pc) for pc, raw, _ in (l, r)]
            external = all(t is not None for t in targets)
            if external and ranges:
                external = not any(any(a <= t < a+n for a, n in ranges[side])
                                   for side, t in enumerate(targets))
            if external:
                self.call_sites.add((*owner, route, l[0], r[0], *targets))
            slots = [pe_flow.import_slot(raw) for _, raw, _ in (l, r)]
            if all(slot in image.imports for slot, image in zip(slots, self.images)):
                self.call_sites.add((*owner, route, l[0], r[0], *slots))
        for l, r in zip(left, right):
            targets, relocations, texts = [], [], []
            for side, (pc, raw, text) in enumerate((l, r)):
                target = pe_flow.relative(raw, pc)
                inside = (any(a <= target < a+n for a, n in ranges[side])
                          if ranges is not None and target is not None else False)
                targets.append(None if inside else target)
                texts.append(text)
                pe = self.images[side]
                i = bisect_left(pe.relocations, pc)
                values = []
                while i < len(pe.relocations) and pe.relocations[i] < pc + len(raw):
                    offset = pe.relocations[i] - pc
                    if offset + 4 > len(raw):
                        raise ValueError('partial operand relocation')
                    values.append(int.from_bytes(raw[offset:offset+4], 'little'))
                    i += 1
                relocations.append(values)
            if any(x is not None for x in targets):
                if any(x is None for x in targets):
                    raise ValueError('different direct target class')
                self.target(*targets, route, depth)
            if len(relocations[0]) != len(relocations[1]):
                raise ValueError('different relocation count')
            for a, b in zip(*relocations):
                self.data(a, b, texts, route, depth)

    @staticmethod
    def items(body, remove=()):
        return [(pc, raw, text) for pc, (raw, text) in sorted(body.instructions.items()) if pc not in remove]

    def export_items(self, side, ranges):
        ins = self.instructions[side]
        result = []
        for start, size in ranges:
            pc = start
            while pc < start + size:
                raw = ins[pc]
                result.append((pc, raw, ins.texts[pc]))
                pc += len(raw)
        return result

    def variant(self, a, b, depth=0):
        reason, slots = compiler_variants.compare(*self.images, a, b, self.twins, self.security,
            tuple(flow.return_cleanup for flow in self.flows),
            target_check=lambda x, y: self.target(x, y, 'compiler-variant-twin', depth))
        if reason:
            raise ValueError(reason)
        removes = [compiler_variants.strip(body, self.security if side else None)[0]
                   for side, body in enumerate((a, b))]
        self.census.observe(self.items(a, removes[0]), self.items(b, removes[1]))
        self.references(self.items(a, removes[0]), self.items(b, removes[1]),
                        'compiler-variant-twin', depth, (a.ranges, b.ranges))
        cleanup_sites = [{p[0] for p in side[1]} for side in slots]
        for left, right in zip(self.items(a, removes[0]), self.items(b, removes[1])):
            if left[0] in cleanup_sites[0] or right[0] in cleanup_sites[1]:
                targets = [pe_flow.relative(raw, pc) for pc, raw, _ in (left, right)]
                if all(t is not None for t in targets):
                    self.events.append(('stack-cleanup', 'compiler-variant-twin', *targets, depth))
        return slots

    def settle_conflicts(self, records):
        """Refuse all consumers, including earlier successes, of any conflict."""
        def conflict(events):
            return next((('global', route, a, b) for kind, route, a, b, _ in events
                         if kind == 'global-map' and self.census.conflict(a, b)), None)
        witnesses = set()
        for node, (reason, events) in list(self.cache.items()):
            witness = conflict(events) if not reason else None
            if witness:
                self.cache[node] = ('writable global mapping conflict', ())
                self.origins[node] = witness
                witnesses.add(witness)
        for witness in witnesses:
            facts = self.graph.setdefault(witness, dict(edges=set(), events=[], reason=''))
            facts['reason'] = 'writable global mapping conflict'
            self.cache[witness] = 'writable global mapping conflict', ()
            self.origins[witness] = witness
        for row in self.audit:
            witness = conflict(row['dependencies']) if not row['reason'] else None
            if witness:
                row.update(reason='writable global mapping conflict', witness=witness, dependencies=[])
        for row in records:
            witness = conflict(row.get('dependencies', ())) if row['route'] else None
            if witness:
                row.update(route='', basis='', reason='writable global mapping conflict', dependencies=[])
        correspondence = self.correspondence
        invalid = {caller for caller, proof in correspondence.caller_proofs.items() if conflict(proof)}
        if invalid:
            for caller in invalid:
                del correspondence.caller_proofs[caller]
            correspondence.positions.clear()
            correspondence.reverse_positions.clear()
            for (a, b), callers in correspondence.callers.items():
                callers.difference_update(invalid)
                if callers:
                    correspondence.positions[a].add(b)
                    correspondence.reverse_positions[b].add(a)
        self.globals = {a: b for a, b in self.globals.items() if not self.census.conflict(a, b)}
        self.reverse = {b: a for a, b in self.globals.items()}

    def recheck_dependencies(self, root, records, *, publish=True):
        """Keep formerly unchecked identity dependencies visible after tightening."""
        with (root / 'tools/tracks/fixtures/twin-callee-scope.csv').open(newline='') as stream:
            scope = list(csv.DictReader(stream))
        current = {r['address']: r for r in records}
        results = []
        for row in scope:
            self.begin()
            record = current[row['address']]
            route = record['basis'] or row['route']
            reason = ''
            try:
                self.target(int(row['callee'], 16), int(row['callee_server'], 16), route, 0)
            except ValueError as error:
                reason = str(error)
            results.append(dict(row, checked_route=route, callee_reason=reason,
                                root_route=record['basis'], root_reason=record['reason']))
        # A later counterpart certificate invalidates earlier failed caches.
        # Revisit those obligations until every row has a current certificate.
        while True:
            missing = [row for row in results if
                       ('callee', row['checked_route'], int(row['callee'], 16),
                        int(row['callee_server'], 16)) not in self.cache]
            if not missing:
                break
            for row in missing:
                self.begin()
                try:
                    self.target(int(row['callee'], 16), int(row['callee_server'], 16),
                                row['checked_route'], 0)
                except ValueError:
                    pass
        self.settle_conflicts(records)
        for row in results:
            record = current[row['address']]
            key = ('callee', row['checked_route'], int(row['callee'], 16), int(row['callee_server'], 16))
            row.update(root_route=record['basis'], root_reason=record['reason'], callee_reason=self.cache[key][0])
            if record['route'] and row['callee_reason']:
                raise ValueError('accepted root has a refused same-route identity dependency: ' + row['address'])
        if not publish:
            return results
        fields = ('address', 'server', 'route', 'callee', 'callee_server', 'population', 'prior_reason',
                  'checked_route', 'callee_reason', 'root_route', 'root_reason')
        with (root / 'docs/tracks/client/twin-callee-cascade.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fields, lineterminator='\n')
            writer.writeheader()
            writer.writerows(results)

    def recheck_strings(self, root, *, publish=True):
        with (root / 'tools/tracks/fixtures/twin-string-scope.csv').open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        results = []
        for row in rows:
            self.begin()
            reason = ''
            try:
                self.object(int(row['address'], 16), int(row['server'], 16), 'exported-ranges')
            except ValueError as error:
                reason = str(error)
            results.append(dict(row, reason=reason))
        if not publish:
            return results
        with (root / 'docs/tracks/client/twin-string-recheck.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, ('address', 'server', 'value', 'reason'), lineterminator='\n')
            writer.writeheader()
            writer.writerows(results)

    def recheck_scope(self, root, *, publish=True):
        """Replay every originally accepted flow/variant row, even if source-tied."""
        with (root / 'tools/tracks/fixtures/twin-operand-scope.csv').open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        if len(rows) != 721 or len({r['address'] for r in rows}) != 721:
            raise ValueError('incomplete frozen operand scope')
        callees = []
        all_twins = {int(r['address'], 16): r for r in self.ledger if r['server']}
        for row in rows:
            self.begin()
            route, reason = row['basis'], ''
            left = right = None
            a, b = int(row['address'], 16), int(row['server'], 16)
            try:
                bodies = [flow.body(entry, int(row['size']))
                          for flow, entry in zip(self.flows, (a, b))]
                left, right = bodies
                if left.size != int(row['size']):
                    raise ValueError('reachable size differs from imported ledger')
                if route == 'flow':
                    reason = server_twins.compare(row, *self.images, {a: left.ranges}, {b: right.ranges},
                        {pc: v[0] for pc, v in left.instructions.items()},
                        {pc: v[0] for pc, v in right.instructions.items()})
                    if reason:
                        raise ValueError(reason)
                    if ([[pc-a for pc in ts] for _, ts in left.tables] !=
                            [[pc-b for pc in ts] for _, ts in right.tables]):
                        raise ValueError('different ordered switch destinations')
                    self.references(self.items(left), self.items(right), route,
                                    ranges=(left.ranges, right.ranges))
                elif route == 'compiler-variant-twin':
                    self.variant(left, right)
                else:
                    raise ValueError('unknown frozen operand route')
                self.commit()
            except ValueError as error:
                reason = str(error)
            self.record(row, route, reason)
            if route == 'flow' and left is not None and right is not None:
                for (pc, raw, _), (qc, other, _) in zip(self.items(left), self.items(right)):
                    x, y = pe_flow.relative(raw, pc), pe_flow.relative(other, qc)
                    if (x is None or y is None or raw[0] not in (0xe8, 0xe9, 0xeb) or
                            x in left.instructions or y in right.instructions):
                        continue
                    twin = all_twins.get(x)
                    paired = int(twin['server'], 16) if twin else None
                    if paired == y and twin['kind'] == 'same':
                        continue
                    proof_key = ('callee', route, x, y)
                    proved = proof_key in self.cache and not self.cache[proof_key][0]
                    callees.append(dict(address=row['address'], server=row['server'],
                        client_site=f'0x{pc:08X}', dedicated_site=f'0x{qc:08X}',
                        client_target=f'0x{x:08X}', dedicated_target=f'0x{y:08X}',
                        ledger_target=f'0x{paired:08X}' if paired is not None else '',
                        ledger_kind=twin['kind'] if twin else '',
                        target_rule=self.counterpart_rules.get(proof_key, 'a') if proved else 'unproven',
                        root_reason=reason))
        if not publish:
            return callees
        fields = ('address', 'server', 'client_site', 'dedicated_site', 'client_target',
                  'dedicated_target', 'ledger_target', 'ledger_kind', 'target_rule', 'root_reason')
        with (root / 'docs/tracks/client/twin-callee-fallbacks.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fields, lineterminator='\n')
            writer.writeheader()
            writer.writerows(callees)

    def recheck_sites(self):
        """Evaluate all collected sites before settling writable-map conflicts."""
        pairing_rows = []
        done = set()
        def sites():
            while pending := sorted(self.call_sites - done):
                for site in pending:
                    done.add(site)
                    yield site
        for a, b, route, pc, qc, x, y in sites():
            if len(pairing_rows) % 10000 == 0:
                print(f'callee-site recheck: {len(pairing_rows):,}/{len(self.call_sites):,} collected', flush=True)
            self.begin()
            reason = ''
            imports = [image.imports.get(t) for image, t in zip(self.images, (x, y))]
            try:
                if any(imports):
                    self.data(x, y, ('', ''), route, 0)
                else:
                    self.target(x, y, route, 0)
            except ValueError as error:
                reason = str(error)
            rule = 'unproven'
            if not reason:
                if all(imports):
                    rule = 'c'
                    self.counterpart_details[(x, y), rule] = 'same import module and name: ' + imports[0]
                else:
                    rule = self.counterpart_rules.get(('callee', route, x, y), 'a')
            pairing_rows.append(dict(address=f'0x{a:08X}', server=f'0x{b:08X}', route=route,
                client_site=f'0x{pc:08X}', dedicated_site=f'0x{qc:08X}',
                client_target=f'0x{x:08X}', dedicated_target=f'0x{y:08X}', evidence=rule,
                detail=self.counterpart_details.get(((x, y), rule), ''), reason=reason))
        self.pairing_rows = pairing_rows

    def publish(self, root):
        """Publish all decisions and an unjudged dependency list for independent inspection."""
        directory = root / 'docs/tracks/client'
        witnesses = []
        for caller, proof in sorted(self.correspondence.caller_proofs.items()):
            pairs = sorted(pair for pair, callers in self.correspondence.callers.items() if caller in callers)
            if pairs:
                witnesses.append(dict(address=f'0x{caller[0]:08X}', server=f'0x{caller[1]:08X}',
                    pairs=json.dumps(pairs, separators=(',', ':')),
                    proof_sha256=hashlib.sha256(json.dumps(sorted(proof)).encode()).hexdigest()))
        with (directory / 'callee-caller-witnesses.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, ('address', 'server', 'pairs', 'proof_sha256'), lineterminator='\n')
            writer.writeheader()
            writer.writerows(witnesses)
        pairing_rows = self.pairing_rows
        with (directory / 'callee-correspondence.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, ('address', 'server', 'route', 'client_site', 'dedicated_site',
                'client_target', 'dedicated_target', 'evidence', 'detail', 'reason'), lineterminator='\n')
            writer.writeheader()
            writer.writerows(pairing_rows)
        with (directory / 'callee-correspondence-holdout.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, (*pairing_rows[0].keys(), 'judgment') if pairing_rows else
                ('address', 'server', 'route', 'client_site', 'dedicated_site', 'client_target', 'dedicated_target', 'evidence', 'detail', 'reason', 'judgment'), lineterminator='\n')
            writer.writeheader()
            writer.writerows(dict(r, judgment='pending') for r in pairing_rows if r['evidence'] in ('b', 'c', 'd'))
        (directory / 'twin-operand-inputs.json').write_text(json.dumps(dict(
            comparison_sha256=input_digest(root, self.ledger),
            image_sha256=[hashlib.sha256(pe.data).hexdigest() for pe in self.images]), indent=2) + '\n')
        # Live candidates can repeat the fixed row. The fixed route result is
        # retained separately from acceptance through a different route.
        decisions = {(r['address'], r['server'], r['route']): r for r in self.audit}
        fields = ('address', 'server', 'route', 'reason', 'witness', 'dependencies')
        with (directory / 'twin-operand-recheck.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fields, lineterminator='\n')
            writer.writeheader()
            for _, row in sorted(decisions.items()):
                writer.writerow(dict(row, witness=json.dumps(row['witness'], separators=(',', ':')),
                                     dependencies=json.dumps(row['dependencies'], separators=(',', ':'))))
        with (directory / 'twin-proof-graph.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, ('kind', 'route', 'address', 'server', 'local_reason',
                                             'reason', 'witness', 'dependencies'), lineterminator='\n')
            writer.writeheader()
            for node, facts in sorted(self.graph.items()):
                if node not in self.cache:
                    continue
                kind, route, a, b = node
                writer.writerow(dict(kind=kind, route=route, address=f'0x{a:08X}', server=f'0x{b:08X}',
                    local_reason=facts['reason'], reason=self.cache[node][0],
                    witness=json.dumps(self.origins[node], separators=(',', ':')),
                    dependencies=json.dumps(sorted(facts['edges']), separators=(',', ':'))))
        with (directory / 'twin-operand-holdout.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, ('address', 'server', 'route', 'dependency',
                                             'client_operand', 'dedicated_operand', 'depth', 'judgment'),
                                    lineterminator='\n')
            writer.writeheader()
            for _, row in sorted(decisions.items()):
                if row['reason']:
                    continue
                for kind, route, a, b, depth in sorted(set(tuple(e) for e in row['dependencies'])):
                    writer.writerow(dict(address=row['address'], server=row['server'], route=row['route'],
                        dependency=kind, client_operand=f'0x{a:08X}', dedicated_operand=f'0x{b:08X}',
                        depth=depth, judgment='pending'))
            # Keep newly provable cleanup rows on the same unjudged list even
            # when their other references needed neither callee fallback nor a
            # global mapping. The detailed RET witnesses remain in the recheck.
            with (directory / 'twin-cleanup-recheck.csv').open(newline='') as source:
                for row in csv.DictReader(source):
                    if row['current_reason']:
                        continue
                    targets = [int(row[key].split()[1], 16) for key in ('callee', 'paired_callee')]
                    if int(row['side']):
                        targets.reverse()
                    writer.writerow(dict(address=row['address'], server=row['server'],
                        route='compiler-variant-twin', dependency='stack-cleanup',
                        client_operand=f'0x{targets[0]:08X}', dedicated_operand=f'0x{targets[1]:08X}',
                        depth=0, judgment='pending'))

    def recheck_cleanups(self, root, *, publish=True):
        """Keep the original pending population and publish every RET witness."""
        with (root / 'tools/tracks/fixtures/twin-cleanup-scope.csv').open(newline='') as stream:
            rows = list(csv.DictReader(stream))
        if len(rows) != 118 or len({r['address'] for r in rows}) != 118:
            raise ValueError('incomplete frozen cleanup scope')
        results = []
        def cleanup_summary(side, target):
            proof = self.flows[side].return_cleanup(target)
            if proof is None:
                return 'not established: incomplete callee or nonordinary return'
            return json.dumps(dict(bytes=proof[0], returns=[f'0x{x:08X}' for x in proof[1]]),
                              separators=(',', ':'))
        for row in rows:
            self.begin()
            proofs, reason = [[], []], ''
            callee_cleanup = ''
            paired_site = paired_callee = paired_cleanup = ''
            try:
                bodies = [flow.body(int(row[key], 16), int(row['size']))
                          for flow, key in zip(self.flows, ('address', 'server'))]
                if row.get('site'):
                    side, site = int(row['side']), int(row['site'], 16)
                    raw, text = bodies[side].instructions[site]
                    if not text.startswith(row['callee'].split(' <')[0]):
                        raise ValueError('frozen cleanup call site changed')
                    target = pe_flow.relative(raw, site)
                    if target is not None:
                        callee_cleanup = cleanup_summary(side, target)
                        # This reports the corresponding kept call's own RET
                        # facts; it does not establish callee identity. The full
                        # variant comparison below must independently pass.
                        calls = []
                        for index, body in enumerate(bodies):
                            removed = compiler_variants.strip(body, self.security if index else None)[0]
                            calls.append([(pc, raw, text) for pc, raw, text in self.items(body, removed)
                                          if text.startswith('call ')])
                        ordinal = next(i for i, (pc, _, _) in enumerate(calls[side]) if pc == site)
                        if ordinal < len(calls[1-side]):
                            pc, other, text = calls[1-side][ordinal]
                            paired_site, paired_callee = f'0x{pc:08X}', text
                            other_target = pe_flow.relative(other, pc)
                            if other_target is not None:
                                paired_cleanup = cleanup_summary(1-side, other_target)
                    elif row['cause'] == 'indirect/virtual cleanup':
                        callee_cleanup = 'not established: receiver target set is not proved from vtables'
                    else:
                        callee_cleanup = 'not established: import cleanup is outside the direct-body proof'
                for side, body in enumerate(bodies):
                    _, witnesses = compiler_variants.normalized(self.images[side], body,
                        self.security if side else None, self.flows[side].return_cleanup)
                    proofs[side] = witnesses[1]
                self.variant(*bodies)
                self.commit()
            except ValueError as error:
                reason = str(error)
            self.record(row, 'compiler-variant-twin', reason)
            results.append(dict(row, current_reason=reason,
                callee_cleanup=callee_cleanup,
                paired_site=paired_site, paired_callee=paired_callee, paired_cleanup=paired_cleanup,
                client_cleanups=json.dumps(proofs[0], separators=(',', ':')),
                dedicated_cleanups=json.dumps(proofs[1], separators=(',', ':')),
                judgment='pending' if not reason else ''))
        if not publish:
            return results
        fields = ('address', 'server', 'size', 'prior_reason', 'cause', 'side', 'site', 'callee',
                  'callee_cleanup', 'paired_site', 'paired_callee', 'paired_cleanup', 'current_reason',
                  'client_cleanups', 'dedicated_cleanups', 'judgment')
        with (root / 'docs/tracks/client/twin-cleanup-recheck.csv').open('w', newline='') as stream:
            writer = csv.DictWriter(stream, fields, lineterminator='\n')
            writer.writeheader()
            writer.writerows(results)
