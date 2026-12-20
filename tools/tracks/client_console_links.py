"""[CHOSEN, not recovered] Exact client console ownership and duplicate rules.

PE constructors supply list insertions; a module's primary table connects its
getClassList literal registry names to init, which passes that list to the
inspected registerConsoleObjects body. Source accessors and macro list tags must
name the same module. No Linux registration, generated binding-class number, line-number equality,
or neighbouring source file supplies a client tie.
"""
import collections
import bisect
import hashlib
import re

import console_bindings as c
import bf2_console_links as lists


def source_models(root, sites):
    """Read literal tags, declaration blocks, receiver CIDs and own PE citations.

    Receiver types come from unique pointer-returning local helpers or explicit
    casts. A helper's literal CID is retained independently of its return type.
    Targets use the existing own-address comment grammar. Field offsets require
    an explicit PE/BF2.exe annotation inside the named class; an unqualified or
    ELF-only layout comment cannot establish a client offset. Unknown expressions abstain.
    """
    paths = sorted(str(p.relative_to(root)) for p in (root / 'Code/BF2').rglob('*')
                   if p.suffix in ('.h', '.cpp', '.inl') and 'External' not in p.parts)
    old = c.be.srv.bl.REPO
    c.be.srv.bl.REPO = str(root)
    parsed = {}
    def parser(path):
        if path not in parsed:
            parsed[path] = c.be.srv.bl.parse_file(path)
        return parsed[path]
    try:
        ownership = lists.source_links([p for p in paths if p.endswith('.cpp')], parser, str(root))
        modules, offsets = {}, collections.defaultdict(set)
        cid_definitions = collections.defaultdict(set)
        raw_at = {p: (root / p).read_text(errors='replace') for p in paths}
        for raw in raw_at.values():
            if not re.search(r'\bCID_\w+\s*=', raw):
                continue
            code, _ = c.be.srv.bl.blank_code(raw)
            for m in re.finditer(r'\b(CID_\w+)\s*=\s*(0x[\da-fA-F]+|\d+)\s*;', code):
                cid_definitions[m[1]].add(int(m[2], 0))
        cid_values = {name: next(iter(values)) for name, values in cid_definitions.items() if len(values) == 1}
        for path, raw in raw_at.items():
            if '/*' in raw:
                code, _ = c.be.srv.bl.blank_code(raw)
                for m in re.finditer(r'\b(?:class|struct)\s+(\w+)\b[^;{]*\{', code):
                    end = c.be.srv.bl.find_matching(code, m.end() - 1, '{', '}')
                    if end < 0:
                        continue
                    for f in re.finditer(r'/\*([^*]*)\*/\s*[\w:<>* ]+?\s+(\w+)\s*(?:;|\[)', raw[m.end():end]):
                        values = re.findall(r'(?:^|/)\s*(?:PE|BF2\.exe)\s+\+(0x[\da-fA-F]+|\d+)\s*(?=/|$)', f[1])
                        if len(values) == 1:
                            offsets[m[1], f[2]].add(int(values[0], 0))
            if path.endswith('.cpp') and ('PE' in raw or 'BF2.exe' in raw or path.endswith('ModuleRegistry.cpp')):
                for d in parser(path)[0]:
                    if d['comps'][-1] == 'getClassList' and len(d['comps']) >= 2:
                        from client_classify import c_literals
                        names = frozenset(name.decode('ascii') for name in c_literals(d['body'])
                                          if re.fullmatch(rb'dice\.hfe\.[\w.]+', name))
                        if names:
                            modules[d['comps'][-2]] = names
        local_info = {}
        for path in sorted({s['file'] for s in sites}):
            raw = (root / path).read_text(errors='replace')
            code, _ = c.be.srv.bl.blank_code(raw)
            returns = collections.defaultdict(set)
            helpers = collections.defaultdict(list)
            class_ranges = []
            for cls in re.finditer(r'\b(?:class|struct)\s+(\w+)\b[^;{]*\{', code):
                end = c.be.srv.bl.find_matching(code, cls.end() - 1, '{', '}')
                if end >= 0:
                    class_ranges.append((cls.start(), end, cls[1]))
            for m in re.finditer(r'\b([\w:]+)\s*\*\s*([\w:]+)\s*\([^;{}]*\)\s*\{', code):
                end = c.be.srv.bl.find_matching(code, m.end() - 1, '{', '}')
                if end >= 0:
                    owners = [cls for start, stop, cls in class_ranges if start < m.start() < stop]
                    name = '::'.join([*owners, m[2]]) if '::' not in m[2] else m[2]
                    returns[name].add(m[1].split('::')[-1])
                    helpers[name].append(code[m.end():end])
            lines = [0] + [m.end() for m in re.finditer('\n', raw)]
            blocks = [m.start() for m in re.finditer(r'\bBF2_CONSOLE_OBJECT\s*\(', code)]
            local_info[path] = (raw, returns, helpers, lines, blocks)
        for site in sites:
            raw, returns, helpers, lines, blocks = local_info[site['file']]
            position = lines[site['line'] - 1]
            before = bisect.bisect_left(blocks, position)
            site['block'] = (site['file'], blocks[before - 1] if before else None)
            args = site['args']
            site['list_tag'] = lists.literal_tag(args[-1], raw) if args else None
            expr = ''
            adapter_ids = set()
            macro = site['macro']
            if macro in ('BF2_CONSOLE_PROPERTY', 'BF2_CONSOLE_PROPERTY_RANGED', 'BF2_CONSOLE_FIELD'):
                expr = args[2]
            elif macro.startswith('BF2_CONSOLE_METHOD') and '->' in args[1]:
                expr = args[1].rsplit('->', 1)[0]
            elif macro.startswith('BF2_CONSOLE_METHOD'):
                adapters = [d['body'] for d in parsed.get(site['file'], ([],))[0]
                            if d['comps'][-1] == args[1].split('::')[-1]]
                adapter_ids = {cid_values[name] for body in adapters for name in
                               re.findall(r'\bgetActiveTemplate\s*\(\s*(CID_\w+)\s*\)', body)
                               if name in cid_values}
                receivers = {m[1] for body in adapters for m in
                             re.finditer(r'([\w:]+\([^;{}]*?\))\s*->\s*\w+', body)}
                if len(receivers) == 1:
                    expr = next(iter(receivers))
            elif macro.startswith('BF2_CONSOLE_PROPERTY_FN'):
                # A supported explicit activity getter and the operation's own
                # receiver must agree; the predicate alone never proves a target.
                expr = args[3].rsplit('->', 1)[0] if '->' in args[3] else ''
                if not expr:
                    active = re.fullmatch(r'\s*([\w:]+\(\))\s*!=\s*0\s*', args[2])
                    expr = active[1] if active else ''
            getter = re.fullmatch(r'\s*([\w:]+)\s*\(\s*\)\s*', expr)
            cast = re.search(r'static_cast\s*<\s*([\w:]+)\s*\*', expr)
            types = returns.get(getter[1], set()) if getter else {cast[1].split('::')[-1]} if cast else set()
            site['receiver'] = next(iter(types)) if len(types) == 1 else ''
            ids = {cid_values['CID_' + x] for x in c.be.receiver_queries(expr, helpers)
                   if 'CID_' + x in cid_values}
            if cast:
                ids.update(cid_values[x] for x in re.findall(r'\bCID_\w+\b', expr) if x in cid_values)
            if macro.startswith('BF2_CONSOLE_PROPERTY_FN') or '_ACTIVE' in macro:
                active = args[2]
                ids.update(cid_values[x] for x in re.findall(r'\bCID_\w+\b', active) if x in cid_values)
            if not ids and adapter_ids:
                ids = adapter_ids
            if not ids and 'CID_' + site['receiver'] in cid_values:
                ids = {cid_values['CID_' + site['receiver']]}
            site['cids'] = ids if len(ids) == 1 else set()
            field = offsets.get((site['receiver'], args[3]), set()) if macro == 'BF2_CONSOLE_FIELD' else set()
            site['field_offsets'] = field if len(field) == 1 else set()
        return ownership, modules, parsed, raw_at
    finally:
        c.be.srv.bl.REPO = old


def list_helpers(pe, funcs):
    """Exact frame wrapper for list::insert(end(), &incoming binding).

    BF2.exe 0050A373 is one instance; 00410FFF is the inspected list insertion
    (node value at +8, next/previous links at +0/+4, callee pops eight bytes).
    The wrapper passes its own incoming argument's address, list head and list
    receiver; merely loading a nearby static is never an insertion.
    """
    result = {}
    for address, body in funcs.items():
        sh = [(i.mnemonic, i.ops) for i in body]
        if len(sh) == 9 and sh[:2] == [('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP'))] and sh[-2:] == [('POP', ('EBP',)), ('RET', ('0x4',))]:
            prefix, core = ('LEA', ('EAX', '[EBP + 0x8]')), sh[2:7]
        elif len(sh) == 6 and sh[-1] == ('RET', ('0x4',)):
            prefix, core = ('LEA', ('EAX', '[ESP + 0x4]')), sh[:5]
        else:
            continue
        if (core[:2] != [prefix, ('PUSH', ('EAX',))] or
                core[2][0] != 'PUSH' or core[3][0] != 'MOV' or core[3][1][0] != 'ECX' or
                core[4] != ('CALL', ('0x00410fff',))):
            continue
        address_list = c.number(core[3][1][1])
        if pe.section(address_list or 0) == '.data' and c.memory(core[2][1][0], {}) == address_list + 4:
            result[address] = address_list
    return result


def module_lists(pe, funcs, modules):
    """Identify a module by its exact getClassList registry spelling set.

    The primary eight-slot IModule table has getClassList at +0x10 and init at
    +0x18. Require all eight entries to be functions. Init must pass a constant
    writable list to the inspected BF2.exe registerConsoleObjects (004C4030).
    Class spellings are compared as bytes, never translated into C++ names.
    """
    by_names = collections.defaultdict(set)
    for address, body in funcs.items():
        names = set()
        for i in body:
            for op in i.ops:
                value = c.number(op)
                if value and pe.section(value) in ('.data', '.rdata'):
                    name = pe.cstr(value)
                    if name and re.fullmatch(r'dice\.hfe\.[\w.]+', name):
                        names.add(name)
        if names:
            by_names[frozenset(names)].add(address)
    class_lists = {}
    module_names = collections.Counter(modules.values())
    for module, names in modules.items():
        if len(by_names[names]) == 1 and module_names[names] == 1:
            class_lists[next(iter(by_names[names]))] = module
    result = collections.defaultdict(set)
    installed = {c.number(i.ops[1]) for body in funcs.values() for i in body
                 if i.mnemonic == 'MOV' and len(i.ops) == 2 and
                 re.fullmatch(r'dword ptr \[E(?:AX|BX|CX|DX|SI|DI)\]', i.ops[0])}
    for section, start, size, _, raw_size in pe.sections:
        if section != '.rdata':
            continue
        for table in range(start, start + raw_size - 32 + 1, 4):
            cls = pe.dword(table + 16)
            if table not in installed or cls not in class_lists or not all(pe.dword(table + n) in funcs for n in range(0, 32, 4)):
                continue
            init = pe.dword(table + 24)
            def call(i, regs, stack, mem, stores):
                if c.number(i.ops[0]) == 0x4c4030 and stack and pe.section(stack[-1] if isinstance(stack[-1], int) else 0) == '.data':
                    result[stack[-1]].add((class_lists[cls], init, i.address))
                # Calls may pop arguments. Only values prepared since the last
                # call can prove the next outgoing list argument.
                stack.clear()
            c.walk(funcs[init], on_call=call)
    return result


def binary_ownership(pe, funcs, rows, modules):
    helpers = list_helpers(pe, funcs)
    registered = module_lists(pe, funcs, modules)
    for row in rows:
        if row['image'] != c.CLIENT:
            continue
        links = set()
        def call(i, regs, stack, mem, stores):
            target = c.number(i.ops[0])
            if target in helpers and stack and stack[-1] == c.SENTINEL:
                links.add((helpers[target], i.address))
            stack.clear()
        c.walk(funcs[int(row['constructor'], 16)], {'ECX': c.SENTINEL}, on_call=call)
        row['lists'] = links
        row['modules'] = set(registered[next(iter(links))[0]]) if len(links) == 1 else set()
    return helpers, registered


def receiver_evidence(pe, funcs, row, active_template=0x71d140, active_component=0x71af30):
    """Read CID arguments to the inspected active-template query and its fields.

    BF2.exe 0071D140 receives the CID in ECX, obtains the active template through
    +0x54, then queries its implementation through +0x4C. The component query
    0071AF30 receives the component IID in ECX and CID in EDX, queries the active
    template's component, then its implementation. Only constants and
    absolute global loads at that call count. Receiver-relative accesses after
    its return are distinct from accesses through the console binding pointer.
    """
    ids, fields, targets = set(), set(), set()
    for n in (22, 23):
        body = funcs.get(int(row['slots'].split(';')[n], 16), [])
        def call(i, regs, stack, mem, stores):
            target = c.number(i.ops[0])
            if target is not None:
                targets.add(target)
            if target is not None and target in (active_template, active_component):
                value = regs.get('ECX' if target == active_template else 'EDX')
                if isinstance(value, tuple) and value[0] == 'global':
                    value = pe.dword(value[1])
                if isinstance(value, int):
                    ids.add(value)
        c.walk(body, on_call=call)
        receiver_regs = set()
        for i in body:
            for op in i.ops:
                m = re.fullmatch(r'(?:\w+ ptr )?\[(E\w{2}) \+ (0x[\da-f]+)\]', op)
                if m and m[1] in receiver_regs:
                    fields.add(int(m[2], 16))
            if i.mnemonic == 'CALL':
                receiver_regs -= {'EAX', 'ECX', 'EDX'}
                target = c.number(i.ops[0])
                if target is not None and target in (active_template, active_component):
                    receiver_regs.add('EAX')
            elif i.mnemonic.startswith('J'):
                receiver_regs.clear()
            elif i.ops and i.ops[0] in c.REGS and i.mnemonic not in ('CMP', 'TEST', 'PUSH'):
                if i.mnemonic == 'MOV' and len(i.ops) == 2 and i.ops[1] in receiver_regs:
                    receiver_regs.add(i.ops[0])
                else:
                    receiver_regs.discard(i.ops[0])
    return ids, fields, targets


def target_evidence(root, funcs, parsed, raw_at, sites):
    """Own PE citations identify operation callees; receiver tests are excluded.

    A member name needs a unique cited declaration in its receiver class.
    Unknown-receiver/free-function targets, overloads and uncited operations
    abstain; an unrelated qualified function with the same leaf name is not
    evidence. An adapter contributes its actual member operations,
    never a helper used solely to select or test the receiver.
    """
    import rend_ledger as rend
    targets = collections.defaultdict(set)
    bodies = collections.defaultdict(list)
    pool = {'BF2.exe': set(funcs), 'RendDX9.dll': set()}
    old = c.be.srv.bl.REPO
    c.be.srv.bl.REPO = str(root)
    try:
        source_paths = {s['file'] for s in sites}
        for path, raw in raw_at.items():
            if not ('PE' in raw or 'BF2.exe' in raw or path in source_paths):
                continue
            if path not in parsed:
                parsed[path] = c.be.srv.bl.parse_file(path)
            defs, decls = parsed[path][:2]
            for d in [*defs, *decls]:
                own, _ = rend.claimed(d['comment'], pool, d.get('file', str(path)))
                key = tuple(d['comps'][-2:])
                for image, address in own:
                    if image == c.CLIENT:
                        targets[key].add(address)
                if d in defs:
                    bodies[path, d['comps'][-1]].append(d['body'])
        for s in sites:
            args, macro, cls = s['args'], s['macro'], s['receiver']
            names = []
            if macro.startswith('BF2_CONSOLE_METHOD'):
                names = [args[1].rsplit('->', 1)[-1].split('::')[-1]]
                if '->' not in args[1]:
                    adapters = bodies.get((s['file'], names[0]), [])
                    member_names = {m[1] for body in adapters for m in re.finditer(r'->\s*(\w+)\s*\(', body)}
                    if member_names:
                        names = sorted(member_names)
            elif macro in ('BF2_CONSOLE_PROPERTY', 'BF2_CONSOLE_PROPERTY_RANGED'):
                names = args[3:5]
            if not names:
                s['targets'] = set()
                continue
            found = []
            for name in names:
                matches = targets.get((cls, name), set()) if cls else set()
                if len(matches) != 1:
                    found = []
                    break
                found.append(next(iter(matches)))
            s['targets'] = set(found)
    finally:
        c.be.srv.bl.REPO = old


def assign(row, site, rule, proof=''):
    row.update(file=site['file'], line=site['line'], macro=site['macro'], source_reason='',
               members=';'.join(sorted(site['members'] - {'ConsoleClass'})),
               source_rule=rule, source_proof=proof)


def resolve(rows, sites, owned, facts, funcs):
    """Apply list, CID, target/field, anchored order, and multiplicity rules.

    Exact public spelling and constructor type/argument limits always apply.
    Duplicate names require the constructor-list/module-init/source-tag chain.
    A known receiver CID disagreement vetoes even a target match. Targets and
    fields are positive distinguishing evidence, never names guessed from offsets.
    Order requires two monotone anchors identifying the same original defaults
    block and current declaration block; a reordered block abstains. Identical
    complete hook instruction sequences and metadata may use identical source
    invocations only with equal multiplicity in that independently tied block.
    Every physical hook remains constrained by all its binding owners.
    """
    index = c.source_index(sites)
    image_counts = collections.Counter(r['console_name'] for r in rows if r['image'] == c.CLIENT)
    pending, tied = [], {}
    for row in rows:
        if row['image'] != c.CLIENT:
            continue
        row.setdefault('source_rule', 'unique' if row['file'] else '')
        row.setdefault('source_proof', '')
        a = int(row['instance'], 16)
        candidates = index.get(row['console_name'], [])
        ids, fields, targets = facts[a]
        if not candidates:
            continue
        # A spelling unique in both image and source keeps the original rule.
        # A repeated image spelling still needs ownership proof when source has
        # only one invocation; that invocation cannot credit two registrations.
        if len(candidates) <= 1 and image_counts[row['console_name']] == 1:
            if row['file']:
                tied[a] = candidates[0]
            continue
        row.update(file='', line='', macro='', members='', source_rule='', source_proof='')
        candidates = [s for s in candidates if c.compatible(row, s) and
                      s.get('dynamic') is not None and str(row['dynamic']) == s['dynamic']]
        if not candidates:
            row['source_reason'] = 'constructor type/argument/dynamic metadata disagrees or is unproved'
            continue
        modules = {m[0] for m in row.get('modules', set())}
        if len(modules) != 1:
            row['source_reason'] = 'registration list/module is unproved or ambiguous'
            continue
        candidates = [s for s in candidates if modules & {m[0] for m in owned.get(s.get('list_tag'), set())}]
        if not candidates:
            row['source_reason'] = 'registration list/module disagrees or is unproved'
            continue
        rule = 'list'
        before = candidates
        candidates = [s for s in candidates if not ids or not s.get('cids') or ids & s['cids']]
        if not candidates:
            row['source_reason'] = 'receiver CID disagreement: image=' + '/'.join(map(c.hx, sorted(ids)))
            continue
        if len(candidates) < len(before):
            rule = 'receiver-cid'
        positive = [s for s in candidates if s.get('targets') and s['targets'] <= targets]
        if len(positive) == 1:
            candidates, rule = positive, 'target'
        else:
            positive = [s for s in candidates if s.get('field_offsets') and s['field_offsets'] <= fields]
            if len(positive) == 1:
                candidates, rule = positive, 'field'
        if len(candidates) == 1:
            s = candidates[0]
            proof = ownership_text(row)
            if rule == 'receiver-cid':
                proof += '; image CID ' + '/'.join(map(c.hx, sorted(ids))) + '; source CID ' + '/'.join(map(c.hx, sorted(s['cids'])))
            elif rule == 'target':
                proof += '; own PE operation targets ' + '/'.join(map(c.hx, sorted(s['targets'])))
            elif rule == 'field':
                proof += '; receiver field ' + '/'.join(hex(n) for n in sorted(s['field_offsets']))
            assign(row, s, rule, proof)
            tied[a] = s
        else:
            row['source_reason'] = 'duplicate name within proved module'
            pending.append((row, candidates))
    inverse = collections.defaultdict(list)
    for r in rows:
        if r['image'] == c.CLIENT and r['file']:
            inverse[r['file'], r['line']].append(r)
    for owners in inverse.values():
        if len(owners) > 1:
            for r in owners:
                if r['source_rule'] != 'unique':
                    tied.pop(int(r['instance'], 16), None)
                    r.update(file='', line='', macro='', members='', source_rule='', source_proof='',
                             source_reason=f"source invocation multiplicity disagreement: {len(owners)} registrations, one invocation")
    resolve_order(rows, pending, tied)
    occupied = {(r['file'], r['line']) for r in rows if r['image'] == c.CLIENT and r['file']}
    resolve_identical(pending, funcs, occupied)


def ownership_text(row):
    return '; '.join([*(f'list {c.hx(a)} insert {c.hx(i)}' for a, i in sorted(row.get('lists', set()))),
                      *(f'{m} init {c.hx(a)} register {c.hx(i)}' for m, a, i in sorted(row.get('modules', set())))])


def resolve_order(rows, pending, tied):
    """Use relative initializer order between anchors, never current line equality."""
    def position(row):
        return row.get('position', int(row['initializer'], 16))
    block_ids = collections.defaultdict(set)
    anchors = collections.defaultdict(list)
    for row in rows:
        s = tied.get(int(row['instance'], 16))
        if s and row.get('declaration') is not None:
            block_ids[s['block']].add(row['declaration'])
            anchors[s['block'], row['declaration']].append((position(row), s['line']))
    occupied = {(s['file'], s['line']) for s in tied.values()}
    for row, candidates in pending:
        choices = []
        for s in candidates:
            if (s['file'], s['line']) in occupied or block_ids[s['block']] != {row.get('declaration')}:
                continue
            bounds = sorted(anchors[s['block'], row['declaration']])
            if len(bounds) < 2 or any(x[1] >= y[1] for x, y in zip(bounds, bounds[1:])):
                continue
            s.setdefault('anchor_declarations', set()).add(row['declaration'])
            if all((a < position(row)) == (line < s['line']) for a, line in bounds):
                choices.append(s)
        if len(choices) == 1:
            proof = ownership_text(row) + '; defaults ' + c.hx(row['declaration']) + '; CRT position ' + c.hx(position(row))
            assign(row, choices[0], 'declaration-order', proof)
            occupied.add((choices[0]['file'], choices[0]['line']))


def resolve_identical(pending, funcs, occupied=()):
    """Equal multiplicity of identical invocations and complete binding hooks.

    Require one already identified declaration block, equal complete metadata,
    and identical instructions in the constructor and every virtual slot.
    Only each binding's own vtable and intra-function branch labels are renamed.
    Locations are interchangeable, assigned in stable order, and reported as such.
    """
    groups = collections.defaultdict(list)
    for row, sites in pending:
        if not row['file']:
            groups[row['console_name'], row.get('declaration')].append((row, sites))
    for entries in groups.values():
        locations = {tuple(sorted((s['file'], s['line']) for s in ss)) for _, ss in entries}
        if len(entries) < 2 or len(locations) != 1 or len(next(iter(locations))) != len(entries):
            continue
        sites = entries[0][1]
        if any((s['file'], s['line']) in occupied for s in sites):
            continue
        if not all(entries[0][0].get('declaration') in s.get('anchor_declarations', set()) for s in sites):
            continue
        def tokens(text):
            code, comments = c.be.srv.bl.blank_code(text)
            for start, end in reversed(comments):
                text = text[:start] + ' ' + text[end:]
            return tuple(re.findall(r'"(?:\\.|[^"\\])*"|\w+|[^\s]', text))
        if len({(s['macro'], tuple(tokens(a) for a in s['args']), s['block']) for s in sites}) != 1:
            continue
        def identity(row):
            bodies = []
            for a in [row['constructor'], *row['slots'].split(';')]:
                ins = funcs.get(int(a, 16))
                if ins is None:
                    return None
                labels = {i.address: n for n, i in enumerate(ins)}
                shape = []
                for i in ins:
                    ops = []
                    for op in i.ops:
                        value = c.number(op)
                        ops.append('vtable' if value == int(row['vtable'], 16) else
                                   f'label:{labels[value]}' if i.mnemonic.startswith('J') and value in labels else op)
                    shape.append((i.mnemonic, tuple(ops)))
                bodies.append(tuple(shape))
            return tuple(str(row[k]) for k in ('type', 'min_args', 'max_args', 'dynamic')), tuple(bodies)
        identities = {identity(r) for r, _ in entries}
        if None in identities or len(identities) != 1:
            continue
        for (row, _), s in zip(sorted(entries, key=lambda e: int(e[0]['initializer'], 16)),
                               sorted(sites, key=lambda s: (s['file'], s['line']))):
            assign(row, s, 'identical-multiplicity', ownership_text(row) +
                   '; interchangeable lines ' + '/'.join(str(s['line']) for s in sites))


def enrich(root, pe, funcs, rows, sites):
    # The inspected PE helper addresses below apply to this original 1.50 image.
    if hashlib.sha256(pe.data).hexdigest() != '2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257':
        raise ValueError('client console ownership requires the inspected BF2.exe 1.50 image')
    owned, modules, parsed, raw = source_models(root, sites)
    binary_ownership(pe, funcs, rows, modules)
    target_evidence(root, funcs, parsed, raw, sites)
    facts = {int(r['instance'], 16): receiver_evidence(pe, funcs, r) for r in rows if r['image'] == c.CLIENT}
    resolve(rows, sites, owned, facts, funcs)
    return rows


def dedicated_receivers(pe, funcs, rows, sites):
    """Distinguish duplicate dedicated bindings by an exact receiver CID.

    Bf2_w32ded.exe 0x006DB3E0 is the inspected getActiveTemplate helper.
    Base 0x004E6F60/0x004E6F9D loads 0x007FEB78 (Bundle), while Vehicle
    0x00526AF0/0x00526B2D loads 0x007FEBB0 (Wing). Require every candidate
    to have a known CID; an unknown receiver cannot be rejected by absence.
    """
    index = c.source_index(sites)
    assigned = []
    for row in rows:
        if row['image'] != c.DED or row['file']:
            continue
        candidates = [s for s in index.get(row['console_name'], []) if c.compatible(row, s)]
        if len(candidates) < 2 or any(not s.get('cids') for s in candidates):
            continue
        ids, _, _ = receiver_evidence(pe, funcs, row, active_template=0x6db3e0, active_component=None)
        if len(ids) != 1:
            continue
        agreeing = [s for s in candidates if s['cids'] == ids]
        if len(agreeing) == 1:
            assign(row, agreeing[0], 'receiver-cid', 'dedicated getActiveTemplate 0x006DB3E0; image/source CID ' +
                   '/'.join(map(c.hx, sorted(ids))))
            assigned.append(row)
    multiplicity = collections.Counter((r['file'], r['line']) for r in rows if r['image'] == c.DED and r['file'])
    for row in assigned:
        if multiplicity[row['file'], row['line']] > 1:
            row.update(file='', line='', macro='', members='', source_rule='', source_proof='',
                       source_reason='dedicated receiver source invocation multiplicity disagreement')
