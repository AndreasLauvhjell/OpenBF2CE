"""[CHOSEN, not recovered] Exact console registration and generated-body proofs.

This route is deliberately independent of console-source's locator rule. An
unrecognised instruction, accessor, conversion or return shape is missing proof.
Registration names retain the static prefix's case; dynamic prefixes change
only their first character, as the original defaults constructor does.
"""
import collections
import csv
import io
import hashlib
import json
import re
from pathlib import Path

import console_bindings as c
import client_console_links as links

FIELDS = ('address', 'kind', 'accepted', 'cause', 'owners', 'file', 'symbol', 'proof')
# Instruction templates model this written generator, including its argument
# storage helpers. A changed generator needs a new source/instruction proof;
# a familiar macro name alone must never reuse an old template.
GENERATOR_SHA256 = '197f3eea7f54d0814f8cb66c227510e5e33e429ddda3ea16948df139ce65314d'
# Each family uses HEAD/TAIL from the hash-bound generator. Constructor proofs
# cover only the constructor, not any of its independently inventoried hooks.
CONSTRUCTOR_MACROS = frozenset((
    'BF2_CONSOLE_METHOD_0_STATIC_ACTIVE', 'BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE',
    'BF2_CONSOLE_METHOD_0_DISCARD_STATIC_ACTIVE', 'BF2_CONSOLE_METHOD_0_1_RET_STATIC_ACTIVE',
    'BF2_CONSOLE_METHOD_0_1_RET_STATIC_VALUE', 'BF2_CONSOLE_METHOD_0_1_STATIC_VALUE',
    'BF2_CONSOLE_METHOD_0_1_DISCARD_STATIC_ACTIVE', 'BF2_CONSOLE_METHOD_1_STATIC_ACTIVE',
    'BF2_CONSOLE_METHOD_1_RET_STATIC_ACTIVE', 'BF2_CONSOLE_METHOD_1_2_STATIC_ACTIVE',
    'BF2_CONSOLE_METHOD_2', 'BF2_CONSOLE_METHOD_2_DISCARD_STATIC_ACTIVE',
    'BF2_CONSOLE_METHOD_2_RET', 'BF2_CONSOLE_METHOD_3_RET_ACTIVE'))


def generator_matches(raw, site):
    if hashlib.sha256(raw.encode()).hexdigest() != GENERATOR_SHA256:
        return False
    common = c.macro_definitions(raw)
    if site['macro'] not in common or any(site['definitions'].get(name) != definition
                                         for name, definition in common.items()):
        return False
    expanded = c.be.expand_binding(site['macro'] + '(' + ','.join(site['args']) + ')', common)
    code, _ = c.be.srv.bl.blank_code(expanded)
    return not (set(re.findall(r'\b\w+\b', code)) & (site['definitions'].keys() - common.keys()))


def namespace_at(raw, line):
    code, _ = c.be.srv.bl.blank_code(''.join(raw.splitlines(keepends=True)[:line-1]))
    lines, continued = [], False
    for text in code.splitlines(keepends=True):
        if continued or text.lstrip().startswith('#'):
            continued = text.rstrip().endswith('\\')
        else:
            lines.append(text)
    scopes = []
    for token in re.finditer(r'\bnamespace\s*([\w:]+)?\s*\{|[{}]', ''.join(lines)):
        if token[0].startswith('namespace'):
            scopes.append(tuple(token[1].split('::')) if token[1] else ())
        elif token[0] == '{':
            scopes.append(())
        elif scopes:
            scopes.pop()
        else:
            return None
    return tuple(name for scope in scopes for name in scope)


def input_digest(root):
    digest = hashlib.sha256()
    for name in ('console_registration.py', 'console_bindings.py', 'client_console_links.py',
                 'bf2_console_links.py', 'bf2_evidence.py', 'callee_correspondence.py'):
        digest.update((root / 'tools/tracks' / name).read_bytes())
    paths = [root / 'tools/tracks/fixtures/console-registration-scope.csv',
             root / 'out/name-map/class-evidence.json', root / 'docs/tracks/bf2/ledger.csv']
    paths += [root / 'out/name-map/exports/BF2exe' / name for name in
              ('image.tsv', 'effects-ranges.tsv', 'console-instructions.tsv')]
    paths += sorted(p for p in (root / 'Code/BF2').rglob('*') if p.suffix in ('.cpp', '.h', '.inl') and
                    'External' not in p.parts)
    for path in paths:
        digest.update(str(path.relative_to(root)).encode())
        digest.update(path.read_bytes())
    with (root / 'docs/tracks/client/bodies.csv').open(newline='') as stream:
        identities = [r for r in csv.DictReader(stream) if r['body'] and
                      r['evidence'] not in ('server-twin', 'compiler-variant-twin', 'console-registration')]
    digest.update(json.dumps(identities, sort_keys=True).encode())
    return digest.hexdigest()


def saved(root):
    directory = root / 'docs/tracks/client'
    try:
        recorded = json.loads((directory / 'console-registration-inputs.json').read_text())
        if recorded['comparison_sha256'] != input_digest(root):
            return {}
        with (directory / 'console-registration.csv').open(newline='') as stream:
            return {r['address']: r for r in csv.DictReader(stream) if r['accepted'] == '1'}
    except (OSError, ValueError, KeyError):
        return {}


def registered_name(site):
    prefix = site.get('declared_prefix', site['prefix'])
    if site.get('dynamic') == '1':
        prefix = prefix[:1].lower() + prefix[1:]
    return prefix + '.' + site['name']


def source_record(site):
    expanded = c.be.expand_binding(site['macro'] + '(' + ','.join(site['args']) + ')', site['definitions'])
    body = c.be.binding_body(expanded)
    if body is None:
        raise ValueError('source macro expansion is unproved')
    ret = re.search(r'\bm_returnType\s*=\s*\(*\s*"([^"\n]+)"', expanded)
    if ret is None:
        raise ValueError('source return type is unproved')
    args = []
    for n in range(int(site['shape'][2])):
        match = re.search(r'\bm_argTypes\s*\[\s*' + str(n) + r'\s*\]\s*=\s*\(*\s*"([^"\n]+)"', expanded)
        if match is None:
            raise ValueError('source argument type is unproved')
        args.append(match[1])
    return dict(name=registered_name(site), type=site['shape'][0], min_args=site['shape'][1],
                max_args=site['shape'][2], dynamic=site['dynamic'], access=site.get('access'),
                category=site.get('category'), argument_types=tuple(args), return_type=ret[1])


def metadata(row, site, ownership):
    expected = source_record(site)
    if row['console_name'] != expected['name']:
        raise ValueError('registered object/member spelling differs')
    for key in ('type', 'min_args', 'max_args', 'dynamic', 'access', 'category', 'return_type'):
        if expected[key] is None or str(row.get(key)) != str(expected[key]):
            raise ValueError('registration ' + key + ' differs or is unproved')
    if tuple(row.get('argument_types', ())) != expected['argument_types']:
        raise ValueError('registration argument types differ or are unproved')
    modules = {m[0] for m in row.get('modules', ())}
    source_modules = {m[0] for m in ownership.get(site.get('list_tag'), ())}
    if len(row.get('lists', ())) != 1 or len(modules) != 1 or not modules <= source_modules:
        raise ValueError('registration list/module differs or is unproved')
    if not row.get('initializer') or not row.get('instance') or not row.get('vtable'):
        raise ValueError('CRT/instance/vtable chain is unproved')
    return expected


def tokens(insns):
    labels = {i.address: n for n, i in enumerate(insns)}
    return canonical([(i.mnemonic, tuple('label:' + str(labels[c.number(op)])
                              if i.mnemonic.startswith('J') and c.number(op) in labels else op
                              for op in i.ops)) for i in insns])


def canonical(items):
    return [(mn, tuple(re.sub(r'0x[\da-f]+', lambda m: hex(int(m[0], 16)), op) for op in ops))
            for mn, ops in items]


def scalar_property(insns, field, typ):
    """Complete client scalar static-property executor, including refusal paths.

    BF2.exe 0x0050AC6D / 0x0050AD61 / 0x0050AE55: argc zero reads the
    named global, publishes +A4 and sets +A0; argc one dereferences argument
    zero, clears +A0 and writes the same global; all other counts do nothing.
    No instruction or call is omitted from this comparison.
    """
    width, acc, value = ('byte', 'AL', 'CL') if typ == 'bool' else ('dword', 'EAX', 'ECX')
    expected = [
        ('MOV', ('EAX', 'dword ptr [ECX + 0x20]')), ('TEST', ('EAX', 'EAX')),
        ('JNZ', ('label:8',)), ('LEA', ('EAX', '[ECX + 0xa4]')),
        ('MOV', ('byte ptr [ECX + 0xa0]', '0x1')),
        ('MOV', (value, f'{width} ptr [0x{field:08x}]')),
        ('MOV', (f'{width} ptr [EAX]', value)), ('RET', ()),
    ]
    expected += [('CMP', ('EAX', '0x1')), ('JNZ', ('label:14',)),
        ('MOV', ('EAX', 'dword ptr [ECX + 0x24]')), ('MOV', (acc, f'{width} ptr [EAX]')),
        ('MOV', ('byte ptr [ECX + 0xa0]', '0x0')),
        ('MOV', (f'[0x{field:08x}]', acc)), ('XOR', ('EAX', 'EAX')), ('RET', ())]
    if tokens(insns) != canonical(expected):
        raise ValueError('generated executor instructions differ or are unsupported')


def method_target_identity(row, site, funcs, correspondence):
    """Check the operation named by this class against an independent source tie.

    The constructor itself does not execute the operation. Its emitted vtable
    must nevertheless belong to the class naming that operation; a registration
    name is not permission to substitute an unrelated generated class.
    """
    if correspondence is None:
        raise ValueError('source operation counterpart is unproved')
    expression = site['args'][1].strip()
    receiver = site.get('method_receiver_contract')
    if receiver and expression.startswith(receiver[0] + '.'):
        leaf = expression[len(receiver[0])+1:]
        if not re.fullmatch(r'\w+', leaf):
            raise ValueError('source operation expression needs an identity proof')
        expected = receiver[1] + '::' + leaf
    elif re.fullmatch(r'(?:::)?\w+(?:::\w+)*', expression):
        expected = expression.lstrip(':')
    else:
        raise ValueError('source operation expression needs an identity proof')
    executor = funcs[int(row['slots'].split(';')[23], 16)]
    identities = {correspondence.sources[0][target] for i in executor if i.mnemonic == 'CALL'
                  and (target := c.number(i.ops[0])) in correspondence.sources[0]}
    matches = {key for key in identities if key[1] == expected or
               (key[0] == site['file'] and key[1].endswith('::' + expected))}
    if len(matches) != 1:
        raise ValueError('source operation counterpart is unproved or differs')
    return next(iter(matches))


def method_constructor(row, site, funcs, pe, correspondence):
    """Check supported whole method constructors, including result members.

    The instruction forms include BF2.exe 0x00717D92 (scalar), 0x00718324
    (string) and 0x007170F9 (one optional argument). Type literals must name
    the exact registered source types. The complete list helper is attested
    by binary_ownership; conversion_index is independently instruction-checked.
    """
    if site['macro'] not in CONSTRUCTOR_MACROS:
        raise ValueError('generated handler needs an instruction proof for this macro/type')
    identity = method_target_identity(row, site, funcs, correspondence)
    if row['max_args'] > 3 or row['dynamic'] != 0:
        raise ValueError('generated method constructor arity/dynamic form needs an instruction proof')
    typ = row['return_type']
    if typ not in ('void', 'bool', 'int', 'std::string'):
        raise ValueError('generated method constructor result initialization needs an instruction proof: ' + typ)
    body = funcs[int(row['constructor'], 16)]
    lists = row.get('lists', ())
    calls = [i for i in body if i.mnemonic == 'CALL']
    insertion = [i for i in calls if any(i.address == pc for _, pc in lists)]
    if len(lists) != 1 or len(insertion) != 1 or c.number(insertion[0].ops[0]) is None:
        raise ValueError('generated constructor list insertion is unproved')
    helper = c.number(insertion[0].ops[0])
    if links.list_helpers(pe, {helper: funcs.get(helper, ())}).get(helper) != next(iter(lists))[0]:
        raise ValueError('generated constructor list target differs or is unproved')
    name, table, ret = row['member_address'], int(row['vtable'], 16), row['return_type_address']
    if pe.cstr(name) != row['console_name'].split('.', 1)[1] or pe.cstr(ret) != typ:
        raise ValueError('generated constructor name/type literal differs')
    string_member = typ == 'std::string' and '_DISCARD_' not in site['macro']
    expected = [('MOV', ('EAX', '[0x009a742c]')), ('PUSH', ('ESI',)), ('MOV', ('ESI', 'ECX'))]
    if row['min_args'] or row['max_args'] > 1:
        if string_member:
            raise ValueError('generated method constructor string/arity combination needs an instruction proof')
        count = row['max_args']
        expected += [('XOR', ('ECX', 'ECX')), ('MOV', ('dword ptr [ESI + 0x8]', 'EAX')),
            ('MOV', ('dword ptr [ESI + 0xc]', hex(name))), ('MOV', ('dword ptr [ESI]', hex(table))),
            ('MOV', ('byte ptr [ESI + 0xa1]', 'CL')), ('MOV', ('dword ptr [ESI + 0x4]', 'ECX')),
            ('MOV', ('EAX', '[0x009a7434]'))]
        if count > 1:
            expected += [('PUSH', ('EDI',))]
        expected += [('MOV', ('dword ptr [ESI + 0x10]', 'EAX')), ('MOV', ('AL', '[0x009a7438]'))]
        if count > 1:
            expected += [('PUSH', (hex(count),)), ('MOV', ('byte ptr [ESI + 0x14]', 'AL')), ('POP', ('EAX',))]
        else:
            expected += [('MOV', ('byte ptr [ESI + 0x14]', 'AL')), ('XOR', ('EAX', 'EAX')), ('INC', ('EAX',))]
        expected += [('PUSH', ('ESI',)), ('MOV', ('dword ptr [ESI + 0x18]', 'EAX' if row['min_args'] == count else 'ECX')),
            ('MOV', ('dword ptr [ESI + 0x1c]', 'EAX')), ('MOV', ('dword ptr [ESI + 0x4c]', hex(ret))),
            ('MOV', ('byte ptr [ESI + 0xa0]', 'CL')), ('CALL', (hex(helper),))]
        addresses = tuple(row['argument_type_addresses'])
        if len(addresses) != count or tuple(pe.cstr(a) for a in addresses) != tuple(row['argument_types']):
            raise ValueError('generated constructor argument type literal differs or is unproved')
        if count == 1:
            arg = addresses[0]
            expected += [('SUB', ('ESP', '0x1c')), ('MOV', ('EAX', hex(arg))), ('MOV', ('ECX', 'ESP')),
                ('PUSH', ('EAX',)), ('MOV', ('dword ptr [ESI + 0x50]', 'EAX')),
                ('CALL', ('dword ptr [0x0087f46c]',)), ('MOV', ('ECX', 'ESI')),
                ('CALL', ('0x40fe9c',)), ('MOV', ('dword ptr [ESI + 0x78]', 'EAX'))]
        elif count == 2 and addresses[0] == addresses[1]:
            expected += [('SUB', ('ESP', '0x1c')), ('MOV', ('EDI', hex(addresses[0]))), ('MOV', ('ECX', 'ESP')),
                ('PUSH', ('EDI',)), ('MOV', ('dword ptr [ESI + 0x50]', 'EDI')),
                ('MOV', ('dword ptr [ESI + 0x54]', 'EDI')), ('CALL', ('dword ptr [0x0087f46c]',)),
                ('MOV', ('ECX', 'ESI')), ('CALL', ('0x40fe9c',)), ('SUB', ('ESP', '0x1c')),
                ('MOV', ('ECX', 'ESP')), ('PUSH', ('EDI',)), ('MOV', ('dword ptr [ESI + 0x78]', 'EAX')),
                ('CALL', ('dword ptr [0x0087f46c]',)), ('MOV', ('ECX', 'ESI')), ('CALL', ('0x40fe9c',)),
                ('MOV', ('dword ptr [ESI + 0x7c]', 'EAX')), ('POP', ('EDI',))]
        elif count == 3 and addresses[1] == addresses[2]:
            expected += [('SUB', ('ESP', '0x1c')), ('MOV', ('EAX', hex(addresses[0]))),
                ('MOV', ('EDI', hex(addresses[1]))), ('MOV', ('ECX', 'ESP')), ('PUSH', ('EAX',)),
                ('MOV', ('dword ptr [ESI + 0x50]', 'EAX')), ('MOV', ('dword ptr [ESI + 0x54]', 'EDI')),
                ('MOV', ('dword ptr [ESI + 0x58]', 'EDI')), ('CALL', ('dword ptr [0x0087f46c]',)),
                ('MOV', ('ECX', 'ESI')), ('CALL', ('0x40fe9c',))]
            for offset in ('0x78', '0x7c'):
                expected += [('SUB', ('ESP', '0x1c')), ('MOV', ('ECX', 'ESP')), ('PUSH', ('EDI',)),
                    ('MOV', ('dword ptr [ESI + '+offset+']', 'EAX')), ('CALL', ('dword ptr [0x0087f46c]',)),
                    ('MOV', ('ECX', 'ESI')), ('CALL', ('0x40fe9c',))]
            expected += [('MOV', ('dword ptr [ESI + 0x80]', 'EAX')), ('POP', ('EDI',))]
        else:
            raise ValueError('generated method constructor argument combination needs an instruction proof')
        conversion_index(funcs, pe)
        expected += [('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('RET', ())]
        if tokens(body) != canonical(expected):
            raise ValueError('generated method constructor instructions differ or are unsupported')
        return 'complete method constructor with typed conversion indices; vtable operation source identity ' + repr(identity)
    if string_member:
        expected += [('LEA', ('ECX', '[ESI + 0xa4]'))]
    expected += [('MOV', ('dword ptr [ESI + 0x8]', 'EAX'))]
    if not string_member:
        expected += [('XOR', ('EAX', 'EAX'))]
    expected += [('MOV', ('dword ptr [ESI + 0xc]', hex(name))),
                 ('MOV', ('dword ptr [ESI]', hex(table)))]
    if string_member:
        expected += [('CALL', ('dword ptr [0x0087f31c]',)), ('XOR', ('EAX', 'EAX'))]
    expected += [('MOV', ('byte ptr [ESI + 0xa1]', 'AL')), ('MOV', ('dword ptr [ESI + 0x4]', 'EAX')),
        ('MOV', ('ECX', 'dword ptr [0x009a7434]')), ('MOV', ('dword ptr [ESI + 0x10]', 'ECX')),
        ('MOV', ('CL', 'byte ptr [0x009a7438]')), ('PUSH', ('ESI',)),
        ('MOV', ('byte ptr [ESI + 0x14]', 'CL')), ('MOV', ('dword ptr [ESI + 0x18]', 'EAX')),
        ('MOV', ('dword ptr [ESI + 0x1c]', '0x1' if row['max_args'] else 'EAX')),
        ('MOV', ('dword ptr [ESI + 0x4c]', hex(ret))), ('MOV', ('byte ptr [ESI + 0xa0]', 'AL')),
        ('CALL', (hex(helper),))]
    if row['max_args']:
        arguments = [c.number(i.ops[1]) for i in body if i.mnemonic == 'MOV' and i.ops[0] == 'EAX'
                     and c.number(i.ops[1]) is not None]
        if len(arguments) != 1 or tuple(row['argument_types']) != (pe.cstr(arguments[0]),):
            raise ValueError('generated constructor argument type literal differs or is unproved')
        expected += [('SUB', ('ESP', '0x1c')), ('MOV', ('EAX', hex(arguments[0]))), ('MOV', ('ECX', 'ESP')),
            ('PUSH', ('EAX',)), ('MOV', ('dword ptr [ESI + 0x50]', 'EAX')),
            ('CALL', ('dword ptr [0x0087f46c]',)), ('MOV', ('ECX', 'ESI')),
            ('CALL', ('0x40fe9c',)), ('MOV', ('dword ptr [ESI + 0x78]', 'EAX'))]
        conversion_index(funcs, pe)
    expected += [('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('RET', ())]
    if tokens(body) != canonical(expected):
        raise ValueError('generated method constructor instructions differ or are unsupported')
    return ('complete method constructor; result initialization, metadata, type literals, list insertion and conversion indices; '
            'vtable operation source identity ' + repr(identity))


def field_identity(site):
    if site['macro'] != 'BF2_CONSOLE_PROPERTY_STATIC' or site['args'][1] not in ('bool', 'int'):
        raise ValueError('generated handler needs an instruction proof for this macro/type')
    name = site['args'][2].strip()
    setter = re.fullmatch(r'\[\]\(\s*(bool|int)\s+(\w+)\s*\)\s*\{\s*([\w:]+)\s*=\s*(\w+)\s*;\s*\}', site['args'][3])
    if setter is None:
        raise ValueError('source setter/accessor field identity is unproved for this expression')
    if setter[1] != site['args'][1] or setter[2] != setter[4] or setter[3] != name:
        raise ValueError('source setter type/field differs or is unproved')
    # Source definition's explicit PE/ELF addresses, in declaration order:
    # Game/Objects/Game/SoldierTemplate.cpp. These are data identities, not a
    # console-name guess or an offset inferred from the handler being proved.
    fields = {'SoldierTemplate::m_drawSkeleton': (0x9f4a04, 'bool'),
              'SoldierTemplate::m_drawCollision': (0x9f4a05, 'bool'),
              'SoldierTemplate::m_debugCharacterMode': (0x9f4a08, 'int')}
    if name not in fields or fields[name][1] != site['args'][1]:
        raise ValueError('named static field has no independent client address')
    return fields[name][0]


def conversion_index(funcs, pe):
    """Prove the macro's string-type test and its 0/-1 conversion index."""
    if pe.cstr(0x881158) != 'std::string':
        raise ValueError('conversion-index string differs')
    expected = [('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP')), ('PUSH', ('ESI',)),
        ('LEA', ('EAX', '[EBP + 0x8]')), ('PUSH', ('0x881158',)), ('PUSH', ('EAX',)),
        ('CALL', ('dword ptr [0x0087f338]',)), ('TEST', ('AL', 'AL')), ('POP', ('ECX',)),
        ('POP', ('ECX',)), ('JZ', ('label:13',)), ('XOR', ('ESI', 'ESI')),
        ('JMP', ('label:14',)), ('OR', ('ESI', '0xffffffff')),
        ('LEA', ('ECX', '[EBP + 0x8]')), ('CALL', ('dword ptr [0x0087f228]',)),
        ('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('POP', ('EBP',)), ('RET', ('0x1c',))]
    if tokens(funcs.get(0x40fe9c, ())) != canonical(expected):
        raise ValueError('conversion-index instructions differ or are unsupported')


def scalar_constructor(row, funcs, pe):
    """Complete one-argument static-property constructor and list insertion.

    The scalar result is uninitialised, matching the macro's scalar member.
    Type-name string construction and conversion-index computation are retained.
    """
    append = [a for a, _ in row.get('lists', ())]
    calls = [c.number(i.ops[0]) for i in funcs[int(row['constructor'], 16)] if i.mnemonic == 'CALL']
    if len(append) != 1 or len(calls) != 3:
        raise ValueError('generated constructor registration calls differ')
    helper = calls[0]
    # binary_ownership has already checked this exact helper's incoming-this
    # argument and list head; a different call must not reuse its list evidence.
    call_sites = {i.address for i in funcs[int(row['constructor'], 16)]
                  if i.mnemonic == 'CALL' and c.number(i.ops[0]) == helper}
    if call_sites != {pc for _, pc in row['lists']}:
        raise ValueError('unproved list helper')
    name, table = row['member_address'], int(row['vtable'], 16)
    typ = row['return_type_address']
    expected = [
        ('MOV', ('EAX', '[0x009a742c]')), ('PUSH', ('ESI',)), ('MOV', ('ESI', 'ECX')),
        ('MOV', ('dword ptr [ESI + 0x8]', 'EAX')), ('XOR', ('ECX', 'ECX')), ('XOR', ('EAX', 'EAX')),
        ('INC', ('EAX',)), ('MOV', ('dword ptr [ESI + 0xc]', f'0x{name:08x}')),
        ('MOV', ('dword ptr [ESI]', f'0x{table:08x}')), ('MOV', ('byte ptr [ESI + 0xa1]', 'CL')),
        ('MOV', ('dword ptr [ESI + 0x4]', 'EAX')), ('MOV', ('EDX', 'dword ptr [0x009a7434]')),
        ('PUSH', ('EDI',)), ('MOV', ('dword ptr [ESI + 0x10]', 'EDX')),
        ('MOV', ('DL', 'byte ptr [0x009a7438]')), ('MOV', ('EDI', f'0x{typ:08x}')),
        ('PUSH', ('ESI',)), ('MOV', ('byte ptr [ESI + 0x14]', 'DL')),
        ('MOV', ('dword ptr [ESI + 0x18]', 'ECX')), ('MOV', ('dword ptr [ESI + 0x1c]', 'EAX')),
        ('MOV', ('dword ptr [ESI + 0x4c]', 'EDI')), ('MOV', ('byte ptr [ESI + 0xa0]', 'CL')),
        ('CALL', (f'0x{helper:08x}',)), ('SUB', ('ESP', '0x1c')), ('MOV', ('ECX', 'ESP')),
        ('PUSH', ('EDI',)), ('MOV', ('dword ptr [ESI + 0x50]', 'EDI')),
        ('CALL', ('dword ptr [0x0087f46c]',)), ('MOV', ('ECX', 'ESI')),
        ('CALL', ('0x0040fe9c',)), ('MOV', ('dword ptr [ESI + 0x78]', 'EAX')),
        ('POP', ('EDI',)), ('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('RET', ())]
    if tokens(funcs[int(row['constructor'], 16)]) != canonical(expected):
        raise ValueError('generated constructor instructions differ or are unsupported')
    conversion_index(funcs, pe)


def scalar_converter(row, typ, funcs, pe):
    address = int(row['slots'].split(';')[25], 16)
    insns = funcs[address]
    storage = [c.number(i.ops[1]) for i in insns if i.mnemonic == 'MOV' and i.ops[0] == 'ESI']
    if len(storage) != 1 or storage[0] is None:
        raise ValueError('conversion static storage is unproved')
    storage = storage[0]
    width = 1 if typ == 'bool' else 4
    off = pe.off(storage)
    initial = pe.data[off:off+width] if off is not None else None
    if off is None:
        for name, start, size, _, raw_size in pe.sections:
            if name == '.data' and start + raw_size <= storage and storage + width <= start + size:
                initial = b'\0' * width  # The PE loader's attested zero-fill.
    if pe.section(storage) != '.data' or initial != b'\0' * width:
        raise ValueError('conversion static initial value differs or is unproved')
    users = {f for f, body in funcs.items() for i in body for op in i.ops
             if re.search(r'\b0x0*' + f'{storage:x}' + r'\b', op)}
    if users != {address}:
        raise ValueError('conversion static has another instruction owner')
    expected = [('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP')), ('SUB', ('ESP', '0x84')),
        ('CMP', ('dword ptr [EBP + 0x8]', '0x1')), ('PUSH', ('EDI',)), ('MOV', ('EDI', 'ECX')),
        ('JNZ', ('label:21',)), ('PUSH', ('ESI',)), ('PUSH', ('0x1',)), ('PUSH', ('0x1',)),
        ('PUSH', ('dword ptr [EBP + 0xc]',)), ('LEA', ('ECX', '[EBP + 0xffffff7c]')),
        ('CALL', ('dword ptr [0x0087f354]',)), ('MOV', ('ESI', hex(storage))), ('PUSH', ('ESI',)),
        ('LEA', ('ECX', '[EBP + 0xffffff7c]')),
        ('CALL', ('dword ptr [0x0087f35c]' if typ == 'bool' else 'dword ptr [0x0087f350]',)),
        ('LEA', ('ECX', '[EBP + 0xffffff7c]')), ('MOV', ('dword ptr [EDI + 0x24]', 'ESI')),
        ('CALL', ('dword ptr [0x0087f34c]',)), ('POP', ('ESI',)), ('POP', ('EDI',)), ('LEAVE', ()), ('RET', ('0x8',))]
    if tokens(insns) != canonical(expected):
        raise ValueError('generated argument conversion instructions differ or are unsupported')


def scalar_formatter(row, typ, funcs):
    insns = funcs[int(row['slots'].split(';')[24], 16)]
    expected = [('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP')), ('SUB', ('ESP', '0x80')),
        ('PUSH', ('ESI',)), ('MOV', ('ESI', 'ECX')), ('CMP', ('byte ptr [ESI + 0xa0]', '0x0')),
        ('JZ', ('empty',)), ('PUSH', ('0x1',)), ('PUSH', ('0x2',)),
        ('LEA', ('ECX', '[EBP + -0x80]')), ('CALL', ('dword ptr [0x0087f348]',))]
    if typ == 'bool':
        expected += [('MOV', ('AL', 'byte ptr [ESI + 0xa4]')),
            ('LEA', ('ECX', '[EBP + -0x80]')), ('PUSH', ('EAX',)),
            ('CALL', ('dword ptr [0x0087f360]',))]
    else:
        expected += [('PUSH', ('dword ptr [ESI + 0xa4]',)),
            ('LEA', ('ECX', '[EBP + -0x80]')), ('CALL', ('dword ptr [0x0087f344]',))]
    expected += [('PUSH', ('dword ptr [EBP + 0x8]',)), ('LEA', ('ECX', '[EBP + -0x80]')),
        ('CALL', ('dword ptr [0x0087f340]',)), ('LEA', ('ECX', '[EBP + -0x80]')),
        ('CALL', ('dword ptr [0x0087f33c]',)), ('JMP', ('end',))]
    empty = len(expected)
    expected += [('MOV', ('ECX', 'dword ptr [EBP + 0x8]')), ('CALL', ('dword ptr [0x0087f31c]',))]
    end = len(expected)
    expected += [('MOV', ('EAX', 'dword ptr [EBP + 0x8]')), ('POP', ('ESI',)), ('LEAVE', ()), ('RET', ('0x4',))]
    expected = [(mn, tuple('label:' + str(empty if op == 'empty' else end) if op in ('empty', 'end') else op for op in ops))
                for mn, ops in expected]
    if tokens(insns) != canonical(expected):
        raise ValueError('generated return formatting instructions differ or are unsupported')


def string_command(row, site, method, funcs, correspondence):
    if (site['macro'] != 'BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE' or site['args'][2:4] != ['std::string', 'true']
            or not re.fullmatch(r'(?:::)?\w+(?:::\w+)*', site['args'][1])):
        raise ValueError('generated handler needs an instruction proof for this macro/type')
    insns = funcs[int(row['slots'].split(';')[23], 16)]
    direct = [c.number(i.ops[0]) for i in insns if i.mnemonic == 'CALL' and c.number(i.ops[0]) is not None]
    if len(direct) != 1 or correspondence is None:
        raise ValueError('source operation counterpart is unproved')
    target = direct[0]
    identity = correspondence.sources[0].get(target)
    source_target = site['args'][1].lstrip(':')
    if (identity is None or identity[2] or
            not (identity[1] == source_target or (identity[0] == site['file'] and identity[1].endswith('::' + source_target)))):
        raise ValueError('source operation counterpart is unproved or differs')
    definitions = correspondence.source_definitions.get(identity, {})
    raw_lines = correspondence.source_text.get(identity[0], '').splitlines(keepends=True)
    if not definitions:
        raise ValueError('source operation return type is unproved')
    for line, qual in definitions.items():
        header = ''.join(raw_lines[line-1:]).split('{', 1)[0].strip()
        if not re.fullmatch(r'(?:static\s+|inline\s+)*std::string\s+' + re.escape(qual) + r'\s*\(\s*(?:void)?\s*\)', header):
            raise ValueError('source operation return type differs or is unproved')
    expected = [('PUSH', ('EBP',)), ('MOV', ('EBP', 'ESP')), ('SUB', ('ESP', '0x1c')),
        ('CMP', ('dword ptr [ECX + 0x20]', '0x0')), ('JNZ', ('label:19',)), ('PUSH', ('ESI',)),
        ('MOV', ('byte ptr [ECX + 0xa0]', '0x1')), ('LEA', ('ESI', '[ECX + 0xa4]')),
        ('LEA', ('ECX', '[EBP + -0x1c]')), ('CALL', (f'0x{target:08x}',)), ('PUSH', ('EAX',)),
        ('MOV', ('ECX', 'ESI')), ('CALL', ('dword ptr [0x0087f318]',)),
        ('LEA', ('ECX', '[EBP + -0x1c]')), ('CALL', ('dword ptr [0x0087f228]',)),
        ('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('LEAVE', ()), ('RET', ()),
        ('XOR', ('EAX', 'EAX')), ('LEAVE', ()), ('RET', ())]
    if tokens(insns) != canonical(expected):
        raise ValueError('generated string executor instructions differ or are unsupported')
    if method == 'ConsoleClass':
        calls = [i for i in funcs[int(row['constructor'], 16)] if i.mnemonic == 'CALL']
        helper = c.number(calls[-1].ops[0]) if len(calls) == 2 else None
        if helper is None or {calls[-1].address} != {pc for _, pc in row['lists']}:
            raise ValueError('generated constructor list insertion is unproved')
        name, table, typ = row['member_address'], int(row['vtable'], 16), row['return_type_address']
        expected = [('MOV', ('EAX', '[0x009a742c]')), ('PUSH', ('ESI',)), ('MOV', ('ESI', 'ECX')),
            ('LEA', ('ECX', '[ESI + 0xa4]')), ('MOV', ('dword ptr [ESI + 0x8]', 'EAX')),
            ('MOV', ('dword ptr [ESI + 0xc]', f'0x{name:08x}')), ('MOV', ('dword ptr [ESI]', f'0x{table:08x}')),
            ('CALL', ('dword ptr [0x0087f31c]',)), ('XOR', ('EAX', 'EAX')),
            ('MOV', ('byte ptr [ESI + 0xa1]', 'AL')), ('MOV', ('dword ptr [ESI + 0x4]', 'EAX')),
            ('MOV', ('ECX', 'dword ptr [0x009a7434]')), ('MOV', ('dword ptr [ESI + 0x10]', 'ECX')),
            ('MOV', ('CL', 'byte ptr [0x009a7438]')), ('PUSH', ('ESI',)), ('MOV', ('byte ptr [ESI + 0x14]', 'CL')),
            ('MOV', ('dword ptr [ESI + 0x18]', 'EAX')), ('MOV', ('dword ptr [ESI + 0x1c]', 'EAX')),
            ('MOV', ('dword ptr [ESI + 0x4c]', f'0x{typ:08x}')), ('MOV', ('byte ptr [ESI + 0xa0]', 'AL')),
            ('CALL', (f'0x{helper:08x}',)), ('MOV', ('EAX', 'ESI')), ('POP', ('ESI',)), ('RET', ())]
        if tokens(funcs[int(row['constructor'], 16)]) != canonical(expected):
            raise ValueError('generated string constructor instructions differ or are unsupported')
    elif method != 'executeObjectMethod':
        raise ValueError('generated ' + method + ' needs a complete instruction proof')
    return f'complete argc-zero string executor; target {target:#x} source identity (b) {identity!r}'


def prove_owner(row, site, method, funcs, ownership, pe, correspondence=None):
    metadata(row, site, ownership)
    constructor = method == 'ConsoleClass' and site['macro'] in CONSTRUCTOR_MACROS
    integer_argument = (method == 'setArgFromString' and site['macro'] == 'BF2_CONSOLE_METHOD_0_1_STATIC_VALUE'
                        and tuple(row['argument_types']) == ('int',))
    if not constructor and not integer_argument and site['macro'] not in ('BF2_CONSOLE_PROPERTY_STATIC', 'BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE'):
        raise ValueError('generated handler needs an instruction proof for this macro/type')
    if not site.get('generator_proven'):
        raise ValueError('source console generator is outside the instruction-template contract')
    chain = f"CRT {row['initializer']} -> instance {row['instance']} -> vtable {row['vtable']}; " + links.ownership_text(row)
    if constructor:
        return chain + '; ' + method_constructor(row, site, funcs, pe, correspondence)
    if integer_argument:
        identity = method_target_identity(row, site, funcs, correspondence)
        scalar_converter(row, 'int', funcs, pe)
        return chain + '; complete one-int argument converter; vtable operation source identity ' + repr(identity)
    if site['macro'] == 'BF2_CONSOLE_METHOD_0_RET_STATIC_ACTIVE':
        return chain + '; ' + string_command(row, site, method, funcs, correspondence)
    field = field_identity(site)
    if (site['args'][2], site['args'][1]) not in site.get('field_contracts', ()):
        raise ValueError('current source field type/address contract is unproved')
    slots = row['slots'].split(';')
    scalar_property(funcs[int(slots[23], 16)], field, site['args'][1])
    scalar_converter(row, site['args'][1], funcs, pe)
    scalar_formatter(row, site['args'][1], funcs)
    # This first supported family proves the complete scalar executor. Other
    # hooks and constructors retain their own obligations; metadata alone
    # never establishes their conversion, lifetime or formatting code.
    if method == 'ConsoleClass':
        scalar_constructor(row, funcs, pe)
    elif method not in ('executeObjectMethod', 'setArgFromString'):
        raise ValueError('generated ' + method + ' needs a complete instruction proof')
    return chain + f'; named field {site["args"][2]}={field:#x}; complete scalar executor, argument conversion and return formatting'


def folded(owners, prove):
    proofs = [prove(row, method) for row, method in owners]
    if not proofs:
        raise ValueError('no registration owner')
    return proofs


def generate(root, bindings, funcs, sites, ownership, pe, correspondence=None):
    scope = list(csv.DictReader((root / 'tools/tracks/fixtures/console-registration-scope.csv').open()))
    if collections.Counter(r['kind'] for r in scope) != {'constructor': 62, 'hook': 83}:
        raise ValueError('console registration scope changed')
    index, owners, registrations = collections.defaultdict(list), collections.defaultdict(list), collections.defaultdict(list)
    for site in sites:
        if site.get('definitions') and site.get('dynamic') is not None:
            index[registered_name(site)].append(site)
    for row in bindings:
        if row['image'] != c.CLIENT:
            continue
        registrations[row['console_name']].append(row)
        owners[row['constructor']].append((row, 'ConsoleClass'))
        for address, method in zip(row['slots'].split(';'), c.SLOTS):
            owners[address].append((row, method))
    result = []
    for item in scope:
        used, proofs, cause = [], [], ''
        def prove(row, method):
            candidates = index[row['console_name']]
            passing, errors = [], []
            for site in candidates:
                try:
                    proof = prove_owner(row, site, method, funcs, ownership, pe, correspondence)
                    passing.append((site, proof))
                except ValueError as error:
                    errors.append(str(error))
            if len(passing) != 1:
                raise ValueError('ambiguous exact macro invocation' if len(passing) > 1 else
                                 '; '.join(sorted(set(errors))) if errors else 'no exact macro invocation')
            site = passing[0][0]
            peers = []
            for peer in registrations[row['console_name']]:
                try:
                    metadata(peer, site, ownership)
                    peers.append(peer)
                except ValueError:
                    pass
            if len(peers) != 1:
                raise ValueError('registration/source invocation multiplicity differs or is unproved')
            used.append(passing[0][0])
            return passing[0][1]
        try:
            proofs = folded(owners[item['address']], prove)
        except ValueError as error:
            cause = str(error)
        result.append(dict(item, accepted='1' if not cause else '0', cause=cause,
            owners=';'.join(sorted({r['console_name'] + '::' + m for r, m in owners[item['address']]})),
            file=';'.join(sorted({s['file'] for s in used})) if not cause else '',
            symbol=';'.join(sorted({r['console_name'] + '::' + m for r, m in owners[item['address']]})) if not cause else '',
            proof='; '.join(proofs) if not cause else ''))
    return result


def csv_text(rows, fields=FIELDS):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fields, lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue()


def holdout_rows(prior, results):
    """Retain judgments while recording revoked proofs and new admissions."""
    accepted = {r['address']: r for r in results if r['accepted'] == '1'}
    current = {r['address']: r for r in results}
    if len({r['address'] for r in prior}) != len(prior):
        raise ValueError('duplicate console hold-out row')
    retained = []
    for row in prior:
        result = current.get(row['address'])
        if result is None:
            raise ValueError('previous console hold-out disappeared: ' + row['address'])
        if result['accepted'] != '1':
            retained.append(dict(row, accepted='0', cause=result.get('cause', 'proof revoked'), proof=''))
        elif row.get('accepted') == '0':
            retained.append(dict(result, judgment=row['judgment']))
        else:
            retained.append(row)
    known = {r['address'] for r in prior}
    return retained + [dict(r, judgment='pending') for r in results
                    if r['accepted'] == '1' and r['address'] not in known]


def complete_ownership(bindings, funcs, sites, ownership, raw_sources):
    """Resolve wrapper list tags and explicitly attested empty-list modules.

    Empty getClassList bodies have no registry literals to distinguish them.
    An explicit source citation naming Class::init and its PE address supplies
    that identity; the complete five-instruction body must register exactly
    the constructor's list and return true. No neighbouring table is used.
    """
    citations = collections.defaultdict(set)
    for raw in raw_sources.values():
        for m in re.finditer(r'\b(\w+)::init\s+(0x[\da-fA-F]{6,8})\b', raw):
            citations[int(m[2], 16)].add(m[1])
    registered = collections.defaultdict(set)
    for entry, names in citations.items():
        if len(names) != 1:
            continue
        body = funcs.get(entry, ())
        if len(body) != 5:
            continue
        target_list = c.number(body[1].ops[0]) if body[1].mnemonic == 'PUSH' else None
        expected = [('MOV', ('ECX', 'dword ptr [0x00978da0]')), ('PUSH', (hex(target_list or 0),)),
                    ('CALL', ('0x004c4030',)), ('MOV', ('AL', '0x1')), ('RET', ())]
        if tokens(body) == canonical(expected) and target_list is not None:
            registered[target_list].add((next(iter(names)), entry, body[2].address))
    for row in bindings:
        if row['image'] == c.CLIENT and len(row.get('lists', ())) == 1:
            target_list = next(iter(row['lists']))[0]
            row.setdefault('modules', set()).update(registered[target_list])
    for site in sites:
        if not site.get('definitions'):
            continue
        expanded = c.be.expand_binding(site['macro'] + '(' + ','.join(site['args']) + ')', site['definitions'])
        tags = {links.lists.literal_tag(m[1], raw_sources.get(site['file'], ''))
                for m in re.finditer(r'consoleBindingList\(\s*([^()]*)\)', expanded)}
        site['list_tag'] = next(iter(tags)) if len(tags) == 1 and None not in tags else None
        definition = raw_sources.get('Code/BF2/Game/Objects/Game/SoldierTemplate.cpp', '')
        header = raw_sources.get('Code/BF2/Game/Objects/Game/SoldierTemplate.h', '')
        fields = set()
        invocation_source = raw_sources.get(site['file'], '')
        if (site['macro'] == 'BF2_CONSOLE_PROPERTY_STATIC' and len(site['args']) >= 3 and
                site['args'][2] in ('SoldierTemplate::m_drawSkeleton', 'SoldierTemplate::m_drawCollision', 'SoldierTemplate::m_debugCharacterMode') and
                'ELF .bss 0x08AADA00/01/04; BF2.exe 0x009F4A04/05/08.' in definition and
                namespace_at(invocation_source, site['line']) == ('dice', 'hfe', 'world') and
                not re.search(r'\b(?:class|struct|namespace)\s+SoldierTemplate\b|\b(?:using|typedef)\b[^;]*\bSoldierTemplate\b', invocation_source)):
            for member, typ in (('m_drawSkeleton', 'bool'), ('m_drawCollision', 'bool'), ('m_debugCharacterMode', 'int')):
                if re.search(r'\b' + typ + r'\s+SoldierTemplate::' + member + r'\s*;', definition) and re.search(r'\bstatic\s+' + typ + r'\s+' + member + r'\s*;', header):
                    fields.add(('SoldierTemplate::' + member, typ))
        site['field_contracts'] = fields
        # The name/type of this TU-owned receiver is source-established. No
        # client address is inferred from a console executor. Constructor
        # proofs use this only to select the qualified operation identity.
        adm = 'Code/BF2/Scene/Object/ToolObject/ObjectTemplateAdm.cpp'
        decl = raw_sources.get(adm, '')
        invocation_source = raw_sources.get(site['file'], '')
        if (site['file'] == 'Code/BF2/Scene/Object/ToolObject/ModuleToolObject.cpp' and
                re.search(r'^ObjectTemplateAdm objectTemplateAdm\s*;', decl, re.M) and
                namespace_at(decl, decl[:decl.index('ObjectTemplateAdm objectTemplateAdm')].count('\n')+1) == ('dice','hfe','tool') and
                namespace_at(invocation_source, site['line']) == ('dice','hfe','tool') and
                not re.search(r'\b(?:class|struct|namespace|using|typedef)\s+(?:ObjectTemplateAdm|objectTemplateAdm)\b|\b\w+\s+objectTemplateAdm\s*[;=]', invocation_source)):
            site['method_receiver_contract'] = ('objectTemplateAdm', 'dice::hfe::tool::ObjectTemplateAdm')


def verify(root, correspondence=None):
    game = c.input_path(None, 'BF2_RETAIL_GAME_DIR')
    export = root / 'out/name-map/exports/BF2exe'
    from client_classify import verify_image
    verify_image(game / c.CLIENT, export, c.CLIENT)
    bindings, funcs, _ = c.decode(c.CLIENT, game / c.CLIENT, export)
    sites = c.source_sites(root)
    generator = (root / 'Code/BF2/Core/ConsoleObjectMacro.h').read_text()
    for site in sites:
        site['generator_proven'] = generator_matches(generator, site) if site.get('definitions') and site['macro'] in (
            'BF2_CONSOLE_PROPERTY_STATIC', *CONSTRUCTOR_MACROS) else False
    ownership, modules, _, raw_sources = links.source_models(root, sites)
    pe = c.PE(game / c.CLIENT)
    links.binary_ownership(pe, funcs, bindings, modules)
    complete_ownership(bindings, funcs, sites, ownership, raw_sources)
    if correspondence is None:
        from callee_correspondence import Correspondence
        correspondence = Correspondence([])
        with (root / 'docs/tracks/client/bodies.csv').open(newline='') as stream:
            correspondence.load_sources(root, list(csv.DictReader(stream)))
    results = generate(root, bindings, funcs, sites, ownership, pe, correspondence)
    directory = root / 'docs/tracks/client'
    (directory / 'console-registration.csv').write_text(csv_text(results))
    holdout = directory / 'console-registration-holdout.csv'
    prior = list(csv.DictReader(holdout.open())) if holdout.exists() else []
    holdout.write_text(csv_text(holdout_rows(prior, results), (*FIELDS, 'judgment')))
    (directory / 'console-registration-inputs.json').write_text(json.dumps(dict(
        comparison_sha256=input_digest(root), image_sha256=hashlib.sha256(pe.data).hexdigest()), indent=2) + '\n')
    return {r['address']: r for r in results if r['accepted'] == '1'}
