"""[CHOSEN, not recovered] Independent identities for paired PE call targets.

Body equality is tried by Operands before these alternatives. Source identities
are exact tree definitions, not leaf-name, class-number or parameter-count ties.
Caller and vtable witnesses are admitted only after their own proofs complete.
"""
import collections
import csv
import json
import re


def rows(path):
    with path.open(newline='') as stream:
        return list(csv.DictReader(stream))


def signature_types(bl, params, source):
    result = []
    for arg in bl.split_top(params, ',') if params.strip() not in ('', 'void') else ():
        arg = bl.split_top(arg, '=')[0].strip()
        if source:
            # Keep namespace qualification. The legacy ledger normalizer
            # intentionally drops it and cannot define this identity contract.
            match = re.match(r'^(.*[\s*&>])\b([A-Za-z_]\w*)$', arg)
            incomplete = {'const', 'volatile', 'struct', 'class', 'enum', 'union', 'typename'}
            if (match and match[2] not in bl.TYPE_WORDS and
                    not set(match[1].split()) <= incomplete):
                arg = match[1].strip()
        arg = arg.replace('std::basic_string<char, std::char_traits<char>, std::allocator<char> >', 'std::string')
        arg = arg.replace('std::basic_string<char, std::char_traits<char>, std::allocator<char>>', 'std::string')
        result.append(canonical_type(bl, arg, parameter=True))
    return tuple(result)


def canonical_type(bl, value, parameter=False):
    """Normalize C++ cv spelling without erasing namespace or pointer levels."""
    value = re.sub(r'\s+', ' ', value).strip()
    if '(' in value or '[' in value:
        # Function and array declarators need a richer parser. In particular,
        # const on a function pointer's return is not parameter top-level cv.
        return re.sub(r'\s*([*&<>,:])\s*', r'\1', value)
    # Template arguments are types in their own right: their top-level const
    # is significant even when the containing function parameter is by value.
    out, cursor = '', 0
    while (start := value.find('<', cursor)) >= 0:
        end = bl.find_matching(value, start, '<', '>')
        if end < 0:
            return value
        out += value[cursor:start+1] + ','.join(canonical_type(bl, a) for a in bl.split_top(value[start+1:end], ',')) + '>'
        cursor = end + 1
    value = out + value[cursor:]
    depth, boundary, qualifiers = 0, len(value), []
    for token in re.finditer(r'\w+|\S', value):
        word = token[0]
        if word in ('<', '(', '['):
            depth += 1
        elif word in ('>', ')', ']'):
            depth -= 1
        elif depth == 0 and word in ('*', '&'):
            boundary = token.start()
            break
        elif depth == 0 and word in ('const', 'volatile'):
            qualifiers.append((token.start(), token.end(), word))
    base, suffix = value[:boundary], value[boundary:]
    for start, end, _ in reversed(qualifiers):
        base = base[:start] + base[end:]
    base = re.sub(r'\s+', ' ', base).strip()
    base = {'unsigned': 'unsigned int', 'signed': 'int', 'signed int': 'int',
            'short int': 'short', 'long int': 'long', 'long long int': 'long long',
            'unsigned short int': 'unsigned short', 'unsigned long int': 'unsigned long',
            'unsigned long long int': 'unsigned long long'}.get(base, base)
    prefix = ' '.join(q for q in ('const', 'volatile') if any(item[2] == q for item in qualifiers))
    if parameter and not suffix:
        prefix = ''  # Top-level cv is not part of a by-value parameter type.
    if parameter and '*' in suffix and '&' not in suffix:
        suffix = re.sub(r'(?:\s*\b(?:const|volatile)\b)+\s*$', '', suffix)
    return re.sub(r'\s*([*&<>,:])\s*', r'\1', ((prefix + ' ') if prefix else '') + base + suffix)


def citation_files(root):
    return sorted(path for path in (root / 'Code').rglob('*') if path.is_file() and
                  path.suffix.lower() in ('.h', '.hpp', '.hh', '.hxx', '.cpp', '.cc', '.cxx',
                                          '.c', '.inc', '.inl', '.mm'))


def comments(raw):
    """Yield C/C++ comments while respecting quoted and raw string literals."""
    token = re.compile(r'(?:(?:u8|u|U|L)?R"([^ ()\\\t\r\n]{0,16})\()|["\']|/\*|//')
    cursor = 0
    while match := token.search(raw, cursor):
        start = match.start()
        spelling = match[0]
        if match[1] is not None:
            end = raw.find(')'+match[1]+'"', match.end())
            cursor = len(raw) if end < 0 else end+len(match[1])+2
        elif spelling in ('"', "'"):
            cursor = match.end()
            while cursor < len(raw):
                if raw[cursor] == '\\':
                    cursor += 2
                elif raw[cursor] == spelling:
                    cursor += 1
                    break
                else:
                    cursor += 1
        elif spelling == '/*':
            end = raw.find('*/', match.end())
            cursor = len(raw) if end < 0 else end+2
            yield raw[start:cursor]
        else:
            end = raw.find('\n', match.end())
            while end >= 0 and raw[end-1:end] == '\\':
                end = raw.find('\n', end+1)
            cursor = len(raw) if end < 0 else end+1
            yield raw[start:cursor]


class Correspondence:
    def __init__(self, ledger):
        self.sources = [{}, {}]
        self.source_chains = [{}, {}]
        self.source_text = {}
        self.source_definitions = {}
        self.tables = {}
        self.table_dependencies = {}
        self.callers = collections.defaultdict(set)
        self.caller_proofs = {}
        self.positions = collections.defaultdict(set)
        self.reverse_positions = collections.defaultdict(set)
        self.joint_citations = set()
        self.allow_callers = True
        self.forward, self.reverse = collections.defaultdict(set), collections.defaultdict(set)
        for row in ledger:
            if row.get('kind') in ('same', 'diff', 'minor') and row['server']:
                a, b = int(row['address'], 16), int(row['server'], 16)
                self.forward[a].add(b)
                self.reverse[b].add(a)

    def load_sources(self, root, bodies):
        import client_bodies
        bl = client_bodies.console.be.srv.bl
        definitions, raw_at = {}, {}
        def identity(file, symbol):
            if not file or not symbol or 'ConsoleClass' in symbol:
                return None
            if file not in definitions:
                path = root / file
                if not path.is_file():
                    return None
                raw_at[file] = path.read_text(errors='replace')
                self.source_text[file] = raw_at[file]
                definitions[file] = bl.parse_file(file, raw_at[file])[0]
            info = bl.parse_demangled(symbol)
            # The shared parser records const but not volatile/ref-qualified
            # methods. Abstain on those signatures rather than merging them
            # with an unqualified overload of the same tree function.
            if re.search(r'\bvolatile\b|&', info['cv']) or re.search(
                    r'\b' + re.escape(info['comps'][-1]) + r'\s*\([^;{}]*\)\s*(?:const\s*)?(?:volatile\b|&&?(?!\w))', raw_at[file]):
                return None
            # A short ledger name must select one definition in this exact
            # file. Overloads require the complete parameter and cv signature.
            matches = []
            for d in definitions[file]:
                qualified = '::'.join([*d['namespaces'], *d['comps']])
                if not (qualified == info['qual'] or qualified.endswith('::' + info['qual'])):
                    continue
                types = signature_types(bl, d['params'], True)
                if '(' in symbol and (types != signature_types(bl, info['params'], False) or d['const'] != info['const']):
                    continue
                key = (file, qualified, types, d['const'])
                self.source_definitions.setdefault(key, {})[d['line']] = d['qual']
                matches.append(key)
            return matches[0] if len(set(matches)) == 1 else None
        names_path = root / 'docs/tracks/client/names.csv'
        names = {}
        if names_path.exists():
            for row in rows(names_path):
                if row['image'] != 'BF2.exe':
                    continue
                address = int(row['address'], 16)
                if address in names:
                    raise ValueError('duplicate client names.csv address')
                names[address] = row
        with client_bodies.source_root(root):
            for row in bodies:
                if row['evidence'] == 'name-map' and names.get(int(row['address'], 16), {}).get('evidence') not in (
                        'citation', 'console', 'slots', 'string'):
                    continue
                if row['body'] and row['evidence'] not in ('server-twin', 'compiler-variant-twin', 'console-registration',
                                                          'server-symbol', 'ded-citation'):
                    key = identity(row['file'], row['symbol'])
                    if key:
                        self.sources[0][int(row['address'], 16)] = key
                        self.source_chains[0][int(row['address'], 16)] = row['evidence'] + ': ' + row['symbol']
            elf = {int(r['address'], 16): r for r in rows(root / 'docs/tracks/bf2/ledger.csv')}
            known = json.loads((root / 'out/name-map/class-evidence.json').read_text())['known']
            ambiguous = set()
            for pair in known:
                if pair['image'] != 'Bf2_w32ded.exe':
                    continue
                if pair['evidence'] in ('server-twin', 'compiler-variant-twin', 'pair'):
                    continue
                row = elf.get(pair['elf'])
                if row and row['status'] not in ('', 'todo', 'skip'):
                    key = identity(row['file'], row['symbol'])
                    if key:
                        address = pair['address']
                        prior = self.sources[1].get(address)
                        if address in ambiguous:
                            continue
                        if prior is not None and prior != key:
                            ambiguous.add(address)
                            del self.sources[1][address]
                            self.source_chains[1].pop(address, None)
                            continue
                        self.sources[1][pair['address']] = key
                        self.source_chains[1][pair['address']] = f"ELF {pair['elf']:#x} ({pair['evidence']}); {row['status']}: {row['symbol']}"
        # A dual-image comment is one assertion. It cannot independently seed
        # correspondence when the client's complete body proof has failed.
        citation_text = dict(self.source_text)
        # Declarations can supply citations for definitions in another file.
        # Examine the citation's file even when no saved .via happens to name it.
        # This index is refusal evidence only; incidental addresses never seed
        # a source identity or admit an unpaired body.
        for path in citation_files(root):
            file = path.relative_to(root).as_posix()
            if file not in citation_text:
                citation_text[file] = path.read_text(errors='replace')
        for pair in known:
            file = pair.get('via', '').partition(':')[0]
            path = root / file
            if file not in citation_text and path.is_file():
                citation_text[file] = path.read_text(errors='replace')
        for row in names.values():
            file = row.get('via', '').partition(':')[0]
            path = root / file
            if file not in citation_text and path.is_file():
                citation_text[file] = path.read_text(errors='replace')
        addresses_by_file = {}
        for file, raw in citation_text.items():
            # Comments in a provenance file are not independent assertions just
            # because their token spelling or position differs. FUN_ addresses
            # are citations too. Conservatively require a body proof for a pair
            # cited on both sides of the source/.via provenance bundle.
            addresses_by_file[file] = {int(s, 16) for comment in comments(raw) for s in
                re.findall(r'(?<![0-9a-fA-F])(?:0x|FUN_)?([0-9a-fA-F]{6,8})(?![0-9a-fA-F])', comment)}
        files_by_address = collections.defaultdict(set)
        for file, addresses in addresses_by_file.items():
            for address in addresses:
                files_by_address[address].add(file)
        via = [collections.defaultdict(set), collections.defaultdict(set)]
        for pair in known:
            side = {'BF2.exe': 0, 'Bf2_w32ded.exe': 1}.get(pair['image'])
            if side is not None:
                via[side][pair['address']].add(pair.get('via', '').partition(':')[0])
        for address, row in names.items():
            via[0][address].add(row.get('via', '').partition(':')[0])
        by_identity = collections.defaultdict(list)
        for b, key in self.sources[1].items():
            by_identity[key].append(b)
        for a, key in self.sources[0].items():
            for b in by_identity[key]:
                addresses = set().union(*(addresses_by_file.get(f, set()) for f in
                                          {key[0]} | via[0][a] | via[1][b] | files_by_address[a]))
                if a in addresses and b in addresses:
                    self.joint_citations.add((a, b))

    def alternative(self, a, b, excluded=(), include_callers=True):
        left, right = self.sources[0].get(a), self.sources[1].get(b)
        if left and left == right and (a, b) not in self.joint_citations:
            return 'b', repr(left) + '; client ' + self.source_chains[0].get(a, '') + '; dedicated ' + self.source_chains[1].get(b, '')
        if (a, b) in self.tables:
            return 'c', self.tables[a, b]
        witnesses = self.callers[a, b] - set(excluded)
        if (include_callers and self.allow_callers and self.positions[a] == {b} and
                self.reverse_positions[b] == {a} and len({x for x, _ in witnesses}) >= 2 and
                len({y for _, y in witnesses}) >= 2 and
                len({self.sources[0].get(x, (x,)) for x, _ in witnesses}) >= 2):
            return 'd', repr(sorted(witnesses))
        return None

    def corroborate(self, caller, pairs, proof):
        """One caller contributes once, even if it calls the target repeatedly."""
        for a, b in pairs:
            if (a, b) != caller:
                self.callers[a, b].add(caller)
                self.positions[a].add(b)
                self.reverse_positions[b].add(a)
        self.caller_proofs[caller] = tuple(proof)

    def seed(self, ops):
        """Use independently source-established caller pairs, never ledger alone.

        Aligned positions require complete caller proofs, operands included.
        Rule d is disabled during this bootstrap: two masked shapes and an
        imported ledger pairing cannot manufacture their own target identity.
        The ledger enumerates caller candidates only; target uniqueness comes
        entirely from the independently proved callers' aligned positions.
        """
        self.allow_callers = False
        try:
            self._seed(ops)
        finally:
            self.allow_callers = True

    def _seed(self, ops):
        import pe_flow
        import server_twins
        for a, bs in sorted(self.forward.items()):
            for b in sorted(bs):
                if not self.sources[0].get(a) or self.sources[0][a] != self.sources[1].get(b):
                    continue
                proof = ops.cache.get(('callee', 'flow', a, b))
                if not proof or proof[0] or ('callee-body', 'flow', a, b, 0) not in proof[1]:
                    continue
                try:
                    left, right = [flow.body(x, 32768) for flow, x in zip(ops.flows, (a, b))]
                    row = dict(address=hex(a), server=hex(b), size=str(left.size))
                    if server_twins.compare(row, *ops.images, {a: left.ranges}, {b: right.ranges},
                            {pc: v[0] for pc, v in left.instructions.items()},
                            {pc: v[0] for pc, v in right.instructions.items()}):
                        continue
                    if [[pc-a for pc in ts] for _, ts in left.tables] != [[pc-b for pc in ts] for _, ts in right.tables]:
                        continue
                    pairs = []
                    for l, r in zip(ops.items(left), ops.items(right)):
                        x, y = [pe_flow.relative(raw, pc) for pc, raw, _ in (l, r)]
                        if x is not None and y is not None and x not in left.instructions and y not in right.instructions:
                            pairs.append((x, y))
                    self.corroborate((a, b), pairs, proof[1])
                except ValueError:
                    continue

    def establish_tables(self, ops, records):
        """Only a completed caller proof establishes its referenced tables.

        A source identity alone cannot certify slots: otherwise a swapped table
        would manufacture counterpart evidence for the very swap under test.
        """
        for record in records:
            if not record['route']:
                continue
            for kind, route, x, y, _ in record['dependencies']:
                if kind != 'vtable-object':
                    continue
                sizes = [ops.vtable_extent(side, t) for side, t in enumerate((x, y))]
                if sizes[0] != sizes[1]:
                    continue
                for offset in range(0, sizes[0], 4):
                    targets = tuple(int.from_bytes(ops.read(side, t+offset, 4), 'little')
                                    for side, t in enumerate((x, y)))
                    self.tables[targets] = f'tables {x:#x}/{y:#x}; slot {offset//4}; proven caller {record["address"]}/{record["server"]} ({route})'
                    self.table_dependencies[targets] = tuple(tuple(e) for e in record['dependencies'])
