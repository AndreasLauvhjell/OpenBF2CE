#!/usr/bin/env python3
"""[CHOSEN, not recovered] Inventory console proof gaps without admitting rows."""
import argparse
import collections
import csv
import json
import re
from pathlib import Path

import console_bindings as c
import console_registration as registration
import twin_roots
import twin_proof_report as report

ROOT = Path(__file__).resolve().parents[2]


def source_options(name, sites, raw_sources):
    obj, member = name.split('.',1)
    found = [dict(file=s['file'],line=s['line'],macro=s['macro'],args=s['args']) for s in sites
             if s['prefix'].lower() == obj.lower() and s['name'] == member]
    if found:
        return found
    active_classes = {'Player': ('Code/BF2/Scene/Object/ObjectManagerConsole.cpp', 'ConsoleClassPlayerActive'),
        'Object': ('Code/BF2/Scene/Object/ToolObject/ModuleToolObject.cpp', 'ConsoleClassObjectActive'),
        'ObjectTemplate': ('Code/BF2/Scene/Object/ToolObject/ModuleToolObject.cpp', 'ConsoleClassObjectTemplateActive')}
    if member == 'active' and obj in active_classes:
        file, cls = active_classes[obj]
        raw = raw_sources.get(file, '')
        match = re.search(r'\bclass\s+'+cls+r'\b',raw)
        if match:
            return [dict(file=file,line=raw[:match.start()].count('\n')+1,macro='class:'+cls,args=[])]
    # This is a source locator only, not a macro expansion or registration tie.
    # The source parser deliberately abstains on these custom class generators.
    for file,raw in sorted(raw_sources.items()):
        if file not in ('Code/BF2/IO/Module.cpp','Code/BF2/Scene/Object/ToolObject/ModuleToolObject.cpp',
                        'Code/BF2/Scene/Object/ObjectManagerConsole.cpp'):
            continue
        for n,line in enumerate(raw.splitlines(),1):
            if (re.search(r'\b'+re.escape(member)+r'\b',line) and
                    (re.search(r'\b(?:SETTINGS_GET_BINDING|BF2_IO_CONSOLE_REFLECTION_ROW_\d|BF2_TOOL_ACTIVE_BINDING)\s*\(',line)
                     or ('m_functionName' in line and '"'+member+'"' in line))):
                found.append(dict(file=file,line=n,macro='custom source registration locator',args=[line.strip()]))
    return found


def obligation(row, method, options):
    if row['accepted'] == '1':
        return 'proved; independent judgment pending'
    if not options:
        return 'source registration not located: ordinary reconstruction/identity gap'
    if row['cause'] == 'no exact macro invocation':
        return 'exact expansion/metadata and complete instructions for the located explicit class or custom generator'
    if 'list/module' in row['cause']:
        return 'unique binary list/module chain agreeing with source for every folded owner'
    if 'source setter' in row['cause']:
        return 'independent getter/setter operation identities or inlined client field/type contracts'
    if 'source operation' in row['cause']:
        return 'independent exact operation identity; inlined wrappers need their own instruction/source proof'
    if any(s['macro'] in ('CONSOLE_STATE','CONSOLE_LIST') for s in options):
        return 'hash-bound local generator plus complete constructor and named accessor/target identities'
    if method == 'setArgFromString':
        return 'complete typed stream conversion, persistent static initialization/guard, ownership and destructor/atexit path'
    if method == 'executeObjectMethod':
        return 'complete argc arms, default arguments, typed operation/receiver or field identity, result publication and temporary lifetimes'
    if method == 'getReturnValueAsString':
        return 'complete typed formatting/stream operator identity, return flag, empty arm and temporary lifetimes'
    if method == 'ConsoleClass':
        return 'complete arity/result initialization and conversion-index constructor form'
    return 'complete '+method+' instructions and source contract for every folded owner'


def generate(root, bindings, sites, raw_sources):
    directory=root/'docs/tracks/client'
    before={r['address']:r for r in report.read(root/'tools/tracks/fixtures/console-registration-baseline.csv')}
    current=report.read(directory/'console-registration.csv')
    if set(before)!={r['address'] for r in current}:
        raise ValueError('console refusal population changed')
    owners=collections.defaultdict(list)
    for row in bindings:
        if row['image']!=c.CLIENT:
            continue
        owners[row['constructor']].append((row,'ConsoleClass'))
        for address,method in zip(row['slots'].split(';'),c.SLOTS):
            owners[address].append((row,method))
    details=[]
    forms=collections.defaultdict(set)
    for row in current:
        if before[row['address']]['accepted']=='1':
            continue
        for binding,method in owners[row['address']]:
            options=source_options(binding['console_name'],sites,raw_sources)
            if before[row['address']]['cause']=='generated handler needs an instruction proof for this macro/type':
                for option in options:
                    forms[option['macro'],binding['return_type'],tuple(binding['argument_types'])].add(row['address'])
            options.sort(key=lambda s:(s['file'],s['line'],s['macro'],repr(s['args'])))
            record={k:binding[k] for k in ('console_name','initializer','instance','constructor','vtable',
                    'type','min_args','max_args','dynamic','access','category','return_type','argument_types')}
            missing=obligation(row,method,options)
            details.append(dict(address=row['address'],kind=row['kind'],owner=binding['console_name']+'::'+method,
                prior_cause=before[row['address']]['cause'],accepted=row['accepted'],cause=row['cause'],
                record=json.dumps(record,sort_keys=True,separators=(',',':')),
                source=json.dumps(options,sort_keys=True,separators=(',',':')),missing_proof=missing))
    details.sort(key=lambda r:(r['address'],r['owner'],r['record'],r['source']))
    outputs={'console-registration-gaps.csv':twin_roots.csv_text(details,
        ('address','kind','owner','prior_cause','accepted','cause','record','source','missing_proof'))}
    lines=['# Console registration proof gaps','',
        'Generated by `python3 tools/tracks/console_registration_report.py`. Diagnostics do not admit source ties. '
        'The frozen baseline retains 145 rows, six accepted and 139 refused. '
        'A folded hook appears under every owner and must satisfy every owner before its one function row can pass.', '',
        f'Current: {sum(r["accepted"]=="1" for r in current)} accepted; '
        f'{sum(r["accepted"]=="0" for r in current)} refused. '
        '[Every registration record and source locator](console-registration-gaps.csv) is retained. '
        'Source candidates are not proof of behavior, ownership or exact macro expansion.', '',
        '## Previously unsupported generated forms','',
        'Counts are distinct function rows per macro/type combination. They overlap for folded owners. '
        'The broad folded getObjectRange hook alone contributes many additional combinations.', '',
        '| Macro form | Return type | Argument types | Rows |', '| --- | --- | --- | ---: |']
    for (macro,ret,args),addresses in sorted(forms.items()):
        lines.append(f'| {macro} | {ret} | {", ".join(args) or "none"} | {len(addresses)} |')
    lines += ['', '## Missing exact macro invocations','',
        'These are baseline rows without an exact invocation in the registration decoder. '
        'An explicit class or a custom macro in source is a decoder proof gap, not missing reconstructed source. '
        'Multiple locators are retained rather than chosen by proximity.', '',
        '| Address | Registration / hook | Current source |', '| --- | --- | --- |']
    for row in current:
        if before[row['address']]['cause']!='no exact macro invocation':continue
        selected=[r for r in details if r['address']==row['address']]
        locators=sorted({f'{s["file"]}:{s["line"]} ({s["macro"]})' for r in selected for s in json.loads(r['source'])})
        lines.append(f'| {row["address"]} | {row["owners"]} | '+('; '.join(locators) or 'not located: ordinary reconstruction gap')+' |')
    lines += ['', '## Current refusal obligations','', '| Cause | Function rows |', '| --- | ---: |']
    lines += [f'| {cause} | {count} |' for cause,count in sorted(collections.Counter(r['cause'] for r in current if r['accepted']=='0').items())]
    lines += ['', '## Complete proofs still needed', '',
              'Counts are distinct function rows; folded rows can have several different obligations.', '',
              '| Missing proof | Rows |','| --- | ---: |']
    missing = collections.defaultdict(set)
    for row in details:
        if row['accepted']=='0':missing[row['missing_proof']].add(row['address'])
    lines += [f'| {why} | {len(addresses)} |' for why,addresses in sorted(missing.items())]
    lines += ['', 'The nine accessor-expression rows require independently identified getter/setter operations '
        'and, for inlined field accesses, the exact client field/type contract. A function-shaped accessor '
        'is not the direct static field form. The six list/module rows need a unique binary list-to-module '
        'chain agreeing with the source list; folded bodies require that chain for all owners. '
        'The zero-argument string row originally lacking its operation identity needs the exact independently '
        'source-established operation, including its return type. The current rows above retain its disposition.', '',
        'Constructor templates are hand-written transcriptions of image instructions, checked against the '
        'hash-bound macro\'s completed initialization contract. They are not compiler output from that macro. '
        'The source and image do not always perform initialization in the same order.', '',
        '| Macro family | Image order relative to source HEAD/TAIL | Equivalence boundary |',
        '| --- | --- | --- |',
        '| `BF2_CONSOLE_PROPERTY_STATIC` (bool/int) | Image appends after common metadata, before argument type +0x50 and conversion index +0x78; source sets both before appending. | The checked list helper stores the binding pointer without reading its argument fields. |',
        '| Zero-argument static active/value methods, including RET/DISCARD | Both append after common metadata; string result construction precedes publication in both. There are no argument type/index stores. | Same completed metadata/result state. |',
        '| One optional argument (`0_1`, active/value, RET/DISCARD) | Image appends before the one type/index pair; source appends after it. | The list helper does not inspect the fields, and the conversion helper reads the type string without consulting the list. |',
        '| Required one/two/three arguments (`1`, `1_2`, `2`, `3`, supported RET/DISCARD/ACTIVE forms) | Image appends before all argument type/index stores; source fills every type, computes indices in argument order, then appends. | The list helper does not inspect argument fields; each index calculation is the checked string-type comparison, with no console dispatch. |',
        '| Zero-argument string command | Both construct the string result and common metadata before the final append; no argument conversion loop. | Same completed result/metadata state. |', '',
        'These comparisons establish completed CRT initialization before module registration consumes the list. '
        'The append helper is checked as pointer insertion, not execution of the binding; conversion_index '
        'is checked independently. No console callback can observe the intervening argument stores in that '
        'sequence. The templates do not claim identical allocation ordering or equivalent partial publication '
        'under a throwing allocator during failed static initialization. The constructor hold-out judgments '
        'remain pending.', '',
        'Constructor extensions compare every instruction, source metadata, type strings, result initialization, '
        'the attested list insertion, conversion-index helper and the vtable operation identity. '
        'They do not establish executor, converter or formatter hooks. Unsupported result initialization, '
        'arity combinations, custom generators and missing independent operation identities continue to refuse. '
        'Negative controls change module, argument type, kind, operation target, stored field/list target '
        'and one folded owner. Hold-out rows and judgments are retained. A revoked proof updates its '
        'accepted/cause fields and clears its proof without assigning a judgment; new admissions '
        'are appended with judgment `pending`.', '']
    outputs['console-registration-gaps.md']='\n'.join(lines)
    return outputs


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=ROOT)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    root=args.root
    game=c.input_path(None,'BF2_RETAIL_GAME_DIR')
    from client_classify import verify_image
    verify_image(game/c.CLIENT,root/'out/name-map/exports/BF2exe',c.CLIENT)
    bindings,_,_=c.decode(c.CLIENT,game/c.CLIENT,root/'out/name-map/exports/BF2exe')
    sites=c.source_sites(root)
    paths={s['file'] for s in sites}
    raw={p:(root/p).read_text() for p in paths}
    valid=True
    for name,text in generate(root,bindings,sites,raw).items():
        path=root/'docs/tracks/client'/name
        if args.check:
            if not path.exists() or path.read_text()!=text:
                print('stale: '+str(path));valid=False
        else:path.write_text(text)
    return 0 if valid else 1


if __name__=='__main__':
    raise SystemExit(main())
