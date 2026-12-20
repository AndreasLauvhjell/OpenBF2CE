#!/usr/bin/env python3
"""[CHOSEN, not recovered] Describe observed twin comparisons using local objdump.

Diagnostic alignment is never an admission rule. Register/instruction differences
are not a proof of semantic difference or of a client/dedicated source switch.
"""
import argparse
import collections
import difflib
import hashlib
import json
import re
from pathlib import Path

import client_classify
import compiler_variants
import pe_flow
import server_twins
from callee_correspondence import Correspondence
from input_paths import input_path
from pe_ledger import Image
import twin_operands
import twin_roots
import twin_proof_report as report

ROOT = Path(__file__).resolve().parents[2]


def changed_classes(left, right):
    """Describe token edits; preserve all non-equivalent edits in the witness."""
    kinds, edits = set(), []
    for tag, a, b, x, y in difflib.SequenceMatcher(None, left, right, autojunk=False).get_opcodes():
        if tag == 'equal':
            continue
        ls, rs = left[a:b], right[x:y]
        edits.append(dict(client_index=a, dedicated_index=x, client=ls, dedicated=rs))
        if len(ls) != len(rs):
            kinds.add('extra-or-missing-instructions')
        for l, r in zip(ls, rs):
            if isinstance(l, tuple) or isinstance(r, tuple):
                calls = [isinstance(t,tuple) and len(t)==3 and t[1] in ('direct','import') for t in (l,r)]
                if any(calls):
                    if all(calls) and l[0:2]==r[0:2] and (l[1]=='import' or all(
                            isinstance(t[2],str) and t[2].startswith('ledger-pair:') for t in (l,r))):
                        kinds.add('call-target')
                    else:
                        kinds.add('call-counterpart-unproved')
                else:
                    kinds.add('branch-destination')
                continue
            fields = lambda s: re.sub(r'(\[e[a-z]{2}) [+-] 0x[0-9a-f]+(\])', r'\1 FIELD\2', s)
            constants = lambda s: re.sub(r'\b0x[0-9a-f]+\b', 'CONSTANT', s)
            if fields(l) == fields(r) and l != r:
                kinds.add('field-offset')
            elif constants(l) == constants(r) and l != r:
                kinds.add('constant')
            else:
                kinds.add('instruction-or-register')
    return sorted(kinds), edits


def context(root, game):
    export = root / 'out/name-map/exports'
    images, paths, ranges, instructions = [], [], [], []
    for name, sub in (('BF2.exe', 'BF2exe'), ('Bf2_w32ded.exe', 'Bf2_w32ded')):
        path = game / name
        client_classify.verify_image(path, export / sub, name)
        paths.append(path)
        image = Image(path)
        image.relocations.sort()
        images.append(image)
        ranges.append({a: sorted(rs) for a,rs in client_classify.body_ranges(export/sub/'effects-ranges.tsv').items()})
        instructions.append(server_twins.disassembly(path))
    ranges[0] = server_twins.supplement_client_ranges(images[0], ranges[0])
    ranges[1] = server_twins.supplement_dedicated_ranges(images[1], ranges[1])
    cleanups = __import__('twin_routes').delete_cleanup_facts(game, images)
    flows = [pe_flow.Flow(path, pe, rs, ins, cleanup_facts=facts) for path,pe,rs,ins,facts in
             zip(paths,images,ranges,instructions,cleanups)]
    return images, flows


def generate(root, game):
    images, flows = context(root, game)
    directory = root / 'docs/tracks/client'
    live = report.read(directory / 'twin-routes.csv')
    ledger = report.read(directory / 'ledger.csv')
    source = report.read(directory / 'bodies.csv')
    co = Correspondence(ledger)
    co.load_sources(root, source)
    witness_path = directory / 'callee-caller-witnesses.csv'
    if witness_path.exists():
        for row in report.read(witness_path):
            # Saved completed caller certificates are diagnostic input only;
            # this report never feeds them back into the admission verifier.
            co.corroborate((int(row['address'], 16), int(row['server'], 16)),
                           json.loads(row['pairs']), ())
    locate, imported, _ = twin_roots.locators(root)
    security = compiler_variants.protection(images[1])
    result = []
    for row in live:
        if row['route'] or report.classification(row['reason']) != 'observed difference':
            continue
        a,b = int(row['address'],16),int(row['server'],16)
        file,symbol,basis = locate(a,b)
        if row['reason'].startswith('writable global mapping conflict'):
            kinds, edits = ['global-mapping-conflict'], [dict(reason=row['reason'])]
        elif row['reason'] == 'different read-only object bytes':
            kinds, edits = ['read-only-data'], [dict(reason=row['reason'])]
        else:
            bodies = [flow.body(entry,int(row['size'])) for flow,entry in zip(flows,(a,b))]
            normalized = [compiler_variants.normalized(pe,body,security if side else None,flow.return_cleanup)[0]
                          for side,(pe,body,flow) in enumerate(zip(images,bodies,flows))]
            def identity(side,t):
                if not isinstance(t,tuple) or t[1]!='direct':
                    return t
                # This label only prevents relocation of an already-unique
                # ledger pair from becoming a spurious diagnostic edit.
                # It is explicitly not counterpart evidence.
                target=t[2]
                if side==0 and len(co.forward[target])==1:
                    peer=next(iter(co.forward[target]))
                    if co.reverse[peer]=={target}:
                        return t[:2]+('ledger-pair:'+hex(peer),)
                if side==1 and len(co.reverse[target])==1:
                    peer=next(iter(co.reverse[target]))
                    if co.forward[peer]=={target}:
                        return t[:2]+('ledger-pair:'+hex(target),)
                return t[:2]+(('client:' if side==0 else 'dedicated:')+hex(target),)
            normalized = [[identity(side,t) for t in ts] for side,ts in enumerate(normalized)]
            kinds, edits = changed_classes(*normalized)
            if not kinds:
                kinds=['operand-proof-only']
                edits=[dict(reason=row['reason'])]
        result.append(dict(address=row['address'],server=row['server'],cause=row['reason'],
            classes=';'.join(kinds),file=file,symbol=symbol,locator_basis=basis,
            edits=json.dumps(edits,separators=(',',':'))))
    outputs={'twin-body-differences.csv': twin_roots.csv_text(result,
        ('address','server','cause','classes','file','symbol','locator_basis','edits'))}
    sites=report.read(directory/'callee-correspondence.csv')
    missing={(int(r['client_target'],16),int(r['dedicated_target'],16)) for r in sites if r['evidence']=='unproven'}
    drows=[]
    for a,b in sorted(missing):
        witnesses=co.callers[a,b]-{(a,b)}
        unique=co.forward[a]=={b} and co.reverse[b]=={a}
        positions=co.positions[a]=={b} and co.reverse_positions[b]=={a}
        drows.append(dict(address=f'0x{a:08X}',server=f'0x{b:08X}',unique_ledger=int(unique),
            unique_positions=int(positions),
            independent_callers=len(witnesses),
            missing_second=int(positions and len(witnesses)==1),
            witnesses=';'.join(f'0x{x:08X}/0x{y:08X}' for x,y in sorted(witnesses))))
    outputs['twin-corroboration-gaps.csv']=twin_roots.csv_text(drows,
        ('address','server','unique_ledger','unique_positions','independent_callers','missing_second','witnesses'))
    counts=collections.Counter(kind for r in result for kind in r['classes'].split(';'))
    lines=['# Observed twin differences','',
        'Generated by `python3 tools/tracks/twin_differences.py` using local `objdump` on the hash-checked '
        'original PE images. No admission rule changes. The diagnostic alignment never certifies equivalence.', '',
        f'{len(result)} scoped rows retain the existing observed-difference status. '
        'Classes overlap: a function can have a changed field, constant and instruction count. '
        'The two global conflicts are identity conflicts, not demonstrated instruction differences. '
        'Read-only data differences are reported separately. Register/encoding differences may be compiler '
        'differences; neither they nor extra instructions alone prove a different source-level operation. '
        '`call-target` requires different exact import names or different unique ledger-pair labels; '
        '`call-counterpart-unproved` retains call edits without such independent target identification. '
        'An edited call block is not automatically a call to a different source function.', '',
        '| Difference class | Rows |','| --- | ---: |']
    lines += [f'| {kind} | {count} |' for kind,count in sorted(counts.items())]
    for kind in sorted(counts):
        examples=[r for r in result if kind in r['classes'].split(';')][:10]
        lines += ['', '## '+kind, '', 'Ten examples, or all rows when fewer than ten exist.', '',
                  '| Client | Dedicated | Source locator | Symbol |','| --- | --- | --- | --- |']
        lines += [f'| {r["address"]} | {r["server"]} | {r["file"]} | {r["symbol"].replace("|", "&#124;")} |' for r in examples]
    lines += ['', '## Source work by file', '',
              'Every row and exact token edit is in [twin-body-differences.csv](twin-body-differences.csv). '
              'This is the ordinary source-establishment work list, including already tied rows in the frozen scope. '
              'Source locators inherited only from a dedicated peer are labelled as candidates.', '',
              '| Source locator | Rows |','| --- | ---: |']
    lines += [f'| {file or "not attributed"} | {count} |' for file,count in sorted(
        collections.Counter(r['file'] for r in result).items(),key=lambda v:(-v[1],v[0]))]
    lines += ['', '## Independent caller proof gaps', '',
        f'{len(missing)} distinct unproven target pairs; '
        f'{sum(r["missing_second"] for r in drows)} have uniquely aligned positions and exactly one '
        'source-established caller with a completed body and operand proof. They need a second independent caller. '
        f'{sum(not r["independent_callers"] for r in drows)} have no recorded completed caller proof; '
        f'{sum(not r["unique_positions"] for r in drows)} lack a unique mapping from completed caller positions. '
        'Ledger uniqueness is retained as diagnostic context only and does not establish rule d. '
        'Repeated calls and the target itself never count as a second caller. '
        '[Every target and witness](twin-corroboration-gaps.csv) is retained.', '',
        'Image SHA-256: '+', '.join(hashlib.sha256(pe.data).hexdigest() for pe in images)+'.','']
    outputs['twin-body-differences.md']='\n'.join(lines)
    return outputs


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=ROOT)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    outputs=generate(args.root,input_path(None,'BF2_RETAIL_GAME_DIR'))
    valid=True
    for name,text in outputs.items():
        path=args.root/'docs/tracks/client'/name
        if args.check:
            if not path.exists() or path.read_text()!=text:
                print('stale: '+str(path));valid=False
        else:path.write_text(text)
    return 0 if valid else 1


if __name__=='__main__':
    raise SystemExit(main())
