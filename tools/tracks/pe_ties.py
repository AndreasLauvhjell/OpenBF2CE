#!/usr/bin/env python3
"""Generate address-only source ties for every pe_ledger track.

Export each image with ExportPeEvidence.java in a private Ghidra project after
adding the existing supplements. --evidence contains the image folders named in
pe_ledger.IMAGES; --game-dir contains only the original 1.50 images. Audio retains
its existing image-specific rules and byte-for-byte table output. No debug body,
neighbour, relative address or cross-image resemblance establishes an identity.
"""
import argparse
import collections
import hashlib
from pathlib import Path
import re

import audio_ties
import pe_ledger as pl

# Full tables checked in the corresponding image; never transplant a twin's
# addresses or assume that a neighbouring run continues the same table.
TABLES = {
    'BF2VoipServer.dll': ((0x10022E00, 'CBF2VoipServerInstance', 'CVoipRouterInstance',
                           ('CBF2VoipServerInstance', 'CVoipRouterInstance'), 30),),
    'TextureAtlasBuilder.dll': (
        (0x1001B5B4, 'TextureAtlas', 'TextureAtlas', ('TextureAtlas',), 9),
        (0x1001B840, 'TextureAtlasConfiguration', 'TextureAtlasConfiguration',
         ('TextureAtlasConfiguration',), 17),
        (0x1001B888, 'TextureAtlasConfigurationD3D9', 'TextureAtlasConfiguration',
         ('TextureAtlasConfigurationD3D9', 'TextureAtlasConfiguration'), 17),
        (0x1001B938, 'TextureAtlasD3D9', 'TextureAtlas', ('TextureAtlasD3D9', 'TextureAtlas'), 9)),
}

# Direct call positions inspected in the original body, together with the
# source operation at that position. Each caller must itself be established in
# this image. These are not call-graph neighbourhood guesses.
CALLS = {
    'TextureAtlasBuilder.dll': (
        (0x100027B0, 0x100027CC, 0x10001EA0, 'Packer::Packer', 'Packer.cpp',
         'stack-local packer construction; one root word zeroed'),
        (0x100027B0, 0x10002B84, 0x10001EF0, 'Packer::init', 'Packer.cpp',
         'new 0x18-byte root; x/y zero, width/height arguments; ret 8'),
        (0x100027B0, 0x10002BD9, 0x10001FA0, 'Packer::insert', 'Packer.cpp',
         'rectangle placement; loads root and tail-jumps to recursive node insertion'),
        (0x100027B0, 0x10002C59, 0x10001F70, 'Packer::fits', 'Packer.cpp',
         'empty-page check; compares rectangle width/height against root +8/+12; ret 4'),
        (0x100027B0, 0x10002D2E, 0x10001F30, 'Packer::clear', 'Packer.cpp',
         'page completion; null branch still reaches root reset'),
        (0x100027B0, 0x10002DF9, 0x10001EB0, 'Packer::~Packer', 'Packer.cpp',
         'local teardown; null branch skips root reset'),
        (0x10001FA0, 0x10001FA6, 0x10001FB0, 'Node::insert', 'Packer.cpp',
         'root forwarding; recursive child 0 then 1; four 0x18-byte allocation branches; shorter-leftover split')),
    'Memory.dll': (
        (0x10003FBB, 0x10004027, 0x10001DF0, 'DllMain', 'Memory.cpp',
         'CRT DLL entry calls three-argument user entry; attach initializes pools/current-thread; detach shuts pools and conditionally dumps leaks'),),
}


def call_candidates(image, pe, result, candidates, by, functions):
    def established(a):
        if len({id(d) for d, _, _ in candidates.get(a, ())}) == 1:
            return True
        cited = [d for d in result['defs'] if pl.addresses(d['comment'], d['file'], {image: functions})[:1] == [(image, a)]]
        return len(cited) == 1
    for caller, site, callee, name, filename, detail in CALLS.get(image, ()):
        if not established(caller) and not (image == 'Memory.dll' and caller == 0x10003FBB
                and functions.get(caller, {}).get('name') == 'entry'):
            continue
        instruction = next((r['instruction'] for r in by.get(caller, ()) if int(r['address'], 16) == site), '')
        if instruction not in ('CALL 0x%x' % callee, 'JMP 0x%x' % callee):
            raise ValueError('checked call position changed: 0x%08X' % site)
        ds = [d for d in result['defs'] if '::'.join(d['comps']) == name
              and d['file'].endswith('/' + filename)]
        if len(ds) == 1:
            candidates[callee].append((ds[0], 'calls', 'caller 0x%08X; site 0x%08X; %s' % (caller, site, detail)))


def table_candidates(image, pe, result, candidates, by, functions):
    """Propagate only complete source tables with independent same-image anchors."""
    defs = result['defs']
    anchors = collections.defaultdict(set)
    for a, cs in candidates.items():
        for d, _, _ in cs:
            anchors[a].add(id(d))
    for d in defs:
        cited = pl.addresses(d['comment'], d['file'], {image: functions})
        if cited:
            anchors[cited[0][1]].add(id(d))
    for table, cls, base, chain, count in TABLES.get(image, ()):
        # Only declarations here: the parser's definition head can include a
        # preceding comment containing the word "virtual". Audio keeps its
        # original parser/rules to preserve that table's established output.
        slots = audio_ties.virtuals(dict(result, defs=[]), base)
        if cls == 'CBF2VoipServerInstance':
            inherited = {d['comps'][-1] for d in slots}
            slots += [d for d in audio_ties.virtuals(dict(result, defs=[]), cls) if d['comps'][-1] not in inherited
                      and not d['comps'][-1].startswith('~')]
        if len(slots) != count:
            raise ValueError('full source table count changed: ' + cls)
        entries = [pe.dword(table + 4 * i) for i in range(count)]
        if any(pe.section(a) != '.text' for a in entries):
            raise ValueError('full binary table count changed: ' + cls)
        mapped = []
        for declaration in slots:
            ds = []
            if not declaration['comps'][-1].startswith('~'):
                for owner in chain:
                    ds = [d for d in defs if d['comps'] == [owner, declaration['comps'][-1]]
                          and d['types'] == declaration['types'] and d['const'] == declaration['const']]
                    if ds:
                        break
            mapped.append(ds[0] if len(ds) == 1 else None)
        anchor_slots = [i for i, (a, d) in enumerate(zip(entries, mapped))
                        if d is not None and anchors[a] == {id(d)}]
        if not anchor_slots:
            continue
        for slot, (a, d) in enumerate(zip(entries, mapped)):
            if d is None or a not in by:
                continue
            cleanup = sum(28 if t == 'string' else 8 if t in ('double', 'long long', 'unsigned long long')
                          else 4 for t in d['types'])
            if re.search(r'\b(?:std::string|GroupIter)\s+\w+::', d.get('head', '')):
                cleanup += 4  # MSVC's hidden result pointer.
            returns = [r['instruction'] for r in by[a] if r['instruction'].startswith('RET')]
            expected = 'RET 0x%x' % cleanup if cleanup else 'RET'
            if not returns or any(r != expected for r in returns):
                continue  # Unknown return/parameter ABI never becomes a table tie.
            candidates[a].append((d, 'vtable', 'table 0x%08X; %s slot %d/%d; independent anchors %s; cleanup %d' % (
                table, cls, slot, count, ','.join(map(str, anchor_slots)), cleanup)))


def literal_values(body):
    """Match ordinary C++ narrow literals in Ghidra's escaped TSV representation."""
    values = []
    tokens = re.compile(r"""//[^\n]*|/\*[\s\S]*?\*/|'(?:\\.|[^'\\])*'|(?P<literal>(?<![\w])"(?:\\.|[^"\\])*")""")
    for match in tokens.finditer(body):
        token = match.group('literal')
        if token is None:
            continue
        # Only the standard escapes used by diagnostics; unknown escapes stay open.
        if re.search(r'\\(?![nrt\\"\'])', token):
            continue
        value = re.sub(r'\\([nrt\\"\'])', lambda m: {
            'n': '\n', 'r': '\r', 't': '\t', '\\': '\\', '"': '"', "'": "'"}[m[1]], token[1:-1])
        if len(value) >= 6:
            values.append(value.replace('\\', '\\\\').replace('\t', '\\t')
                          .replace('\r', '\\r').replace('\n', '\\n'))
    return values


def unique_candidates(image, pe, instructions, strings, result, functions):
    """Require uniqueness over all source definitions and all exported bodies."""
    candidates = collections.defaultdict(list)
    refs = collections.defaultdict(set)
    bodies = collections.defaultdict(list)
    for r in instructions:
        entry = int(r['entry'], 16)
        bodies[entry].append(r)
        for target in re.findall(r'(?:DATA|READ|PARAM):([0-9a-fA-F]{8})(?:;|$)', r['references']):
            refs[int(target, 16)].add(entry)
    source = collections.defaultdict(set)
    binary = collections.defaultdict(set)
    defs = result['defs']
    for i, d in enumerate(defs):
        for value in literal_values(d['body']):
            source[value].add(i)
    for r in strings:
        binary[r['value']].update(refs[int(r['address'], 16)])
    for r in strings:
        value = r['value']
        if len(source[value]) == len(binary[value]) == 1:
            a = next(iter(binary[value]))
            candidates[a].append((defs[next(iter(source[value]))], 'string',
                'literal %s; 1 referencing function; 1 source definition' % r['address']))

    # Full ordered IAT-call sequences, independently unique in this image and source.
    # A register-loaded IAT pointer makes that body's sequence incomplete: exclude it.
    names = {a: n.split('!')[-1] for a, n in pe.imports.items()
             if re.fullmatch(r'[A-Za-z_]\w*', n.split('!')[-1])}
    sequences = collections.defaultdict(set)
    for a, rows in bodies.items():
        sequence, incomplete = [], False
        for r in rows:
            text = r['instruction']
            m = re.fullmatch(r'CALL dword ptr \[(0x[0-9a-f]+)\]', text)
            if m and int(m[1], 16) in names:
                sequence.append(names[int(m[1], 16)])
            if text.startswith('MOV ') and any(int(t, 16) in names for t in
                    re.findall(r'\[(0x[0-9a-f]+)\]', text)):
                incomplete = True
        if len(set(sequence)) >= 2 and not incomplete:
            sequences[tuple(sequence)].add(a)
    source_sequences = collections.defaultdict(list)
    imported = set(names.values())
    for d in defs:
        sequence = tuple(c for c in pl.mc.calls(d['code']) if c in imported)
        if sequence:
            source_sequences[sequence].append(d)
    for sequence, entries in sequences.items():
        if len(entries) == len(source_sequences[sequence]) == 1:
            a = next(iter(entries))
            slots = {n: slot for slot, n in names.items()}
            candidates[a].append((source_sequences[sequence][0], 'imports',
                'IAT slots ' + '>'.join('0x%08X' % slots[n] for n in sequence) +
                '; unique complete ordered sequence in image and source'))
    return candidates, bodies


def finish(image, candidates, functions):
    """One definition per original body and one body per definition, per image."""
    owners = collections.defaultdict(set)
    for a, cs in candidates.items():
        if a in functions and not functions[a]['thunk']:
            for d, _, _ in cs:
                owners[id(d)].add(a)
    ties, ambiguous = [], []
    for a, cs in sorted(candidates.items()):
        if a not in functions or functions[a]['thunk'] or not cs:
            continue
        if len({id(d) for d, _, _ in cs}) != 1 or any(len(owners[id(d)]) != 1 for d, _, _ in cs):
            for d, _, _ in cs:
                item = dict(address='0x%08X' % a, symbol=pl.signature(d), file=d['file'],
                            line=d['line'], reason='multiple function/definition candidates')
                if item not in ambiguous:
                    ambiguous.append(item)
            continue
        d, kind, detail = min(cs, key=lambda c: (('string', 'imports', 'constants', 'calls', 'vtable', 'export').index(c[1]), c[2]))
        ties.append(dict(image=image, address='0x%08X' % a, symbol=pl.signature(d),
                         file=d['file'], evidence=kind, detail=detail))
    return ties, ambiguous


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('key', choices=(*pl.IMAGES, 'all'))
    ap.add_argument('--evidence', type=Path, required=True)
    ap.add_argument('--game-dir', type=Path, required=True)
    ap.add_argument('--output-root', type=Path, default=Path('docs/tracks'))
    args = ap.parse_args()
    for key in pl.IMAGES if args.key == 'all' else (args.key,):
        output = args.output_root / key
        funcs, _, _ = pl.load_inputs(key, args.evidence, output)
        result = pl.mc.analyse_ex(pl.collect_source(key)[0])
        ties, ambiguous = [], []
        for image, sub in pl.IMAGES[key]:
            folder = args.evidence / sub
            pe = pl.Image(args.game_dir / image)
            metadata = pl.read_csv(folder / 'image.tsv', '\t')
            if metadata != [dict(image=image, language='x86:LE:32:default',
                                 sha256=hashlib.sha256(pe.data).hexdigest())]:
                raise ValueError('evidence image/architecture/fingerprint mismatch: ' + image)
            instructions = pl.read_csv(folder / 'instructions.tsv', '\t')
            strings = pl.read_csv(folder / 'strings.tsv', '\t')
            if key == 'audio':
                if hashlib.sha256(pe.data).hexdigest() != audio_ties.SHA256:
                    raise ValueError('expected original 1.50 BF2Audio.dll')
                # Preserve the original audio source universe and rules exactly.
                audio_result = pl.mc.analyse_ex(pl.mc.files_under(pl.PATHS[key]))
                ts, amb = audio_ties.candidate_ties(pe, instructions, strings, audio_result, funcs[image])
            else:
                cs, bodies = unique_candidates(image, pe, instructions, strings, result, funcs[image])
                table_candidates(image, pe, result, cs, bodies, funcs[image])
                call_candidates(image, pe, result, cs, bodies, funcs[image])
                ts, amb = finish(image, cs, funcs[image])
            ties.extend(ts)
            ambiguous.extend(amb)
        pl.write_csv(output / 'ties.csv', pl.TIE_COLS, ties)
        pl.write_csv(output / 'ambiguous.csv', ('address', 'symbol', 'file', 'line', 'reason'), ambiguous)
        print(key, dict(sorted(collections.Counter(r['evidence'] for r in ties).items())),
              'ambiguous candidates:', len(ambiguous))


if __name__ == '__main__':
    main()
