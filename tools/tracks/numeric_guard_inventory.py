#!/usr/bin/env python3
"""Audit numeric guard selection against the revision before the native MSVC policy.

This is a source-selection audit, not an MSVC compile. Includes are omitted, so it
does not validate header dependencies, ABI, overload resolution or code generation.
The CSV records every compiler/Windows/BF2_NATIVE_X87 guard in numeric source files,
including guards whose text did not change. The file list compares active tokens
with Clang's preprocessor under explicit MSVC client macro sets.
"""
import argparse
import csv
import difflib
from pathlib import Path
import re
import subprocess


def old_text(base, path):
    return subprocess.check_output(['git', 'show', base + ':' + path], text=True, errors='replace')


def logical_lines(lines):
    i = 0
    while i < len(lines):
        start = i
        line = lines[i]
        while line.rstrip().endswith('\\') and i + 1 < len(lines):
            i += 1
            line = line.rstrip()[:-1] + ' ' + lines[i]
        yield start, line
        i += 1


def guards(lines):
    stack = []
    result = {}
    for i, line in logical_lines(lines):
        match = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)', line)
        if not match:
            continue
        kind = match[1]
        if re.search(r'_MSC_VER|_M_IX86|_M_X64|_WIN32|BF2_NATIVE_X87', line):
            result[i] = (line.strip(), ' > '.join(stack), first_arm(lines, i))
        if kind in ('if', 'ifdef', 'ifndef'):
            stack.append(line.strip())
        elif kind in ('elif', 'else') and stack:
            stack[-1] = line.strip()
        elif kind == 'endif' and stack:
            stack.pop()
    return result


def first_arm(lines, i):
    body = []
    depth = 0
    for start, line in logical_lines(lines):
        if start <= i:
            continue
        if re.match(r'\s*#\s*(if|ifdef|ifndef)\b', line):
            depth += 1
        if re.match(r'\s*#\s*endif\b', line):
            if depth == 0:
                break
            depth -= 1
        if depth == 0 and re.match(r'\s*#\s*(else|elif)\b', line):
            break
        if line.strip() and not line.lstrip().startswith('//'):
            body.append(line.strip())
    return ' '.join(body)


def alternative_arm(lines, i):
    body, depth, alternative = [], 0, False
    for start, line in logical_lines(lines):
        if start <= i:
            continue
        if re.match(r'\s*#\s*(if|ifdef|ifndef)\b', line):
            depth += 1
        if re.match(r'\s*#\s*endif\b', line):
            if depth == 0:
                break
            depth -= 1
        if depth == 0 and re.match(r'\s*#\s*(else|elif)\b', line):
            alternative = True
        if alternative and line.strip() and not line.lstrip().startswith('//'):
            body.append(line.strip())
    return ' '.join(body)


def active(text, current, path=''):
    # Policy macros represent the forced BuildConfig + X87Compat selection. No
    # standard-library headers are parsed under a simulated compiler identity.
    aidll = '/AI/AIDLL/' in path
    defines = ['_WIN32=1', '_WIN64=1', '_MSC_VER=1940', '_M_X64=1', '_M_AMD64=1',
               'DEDICATED=' + str(int(aidll)), 'BF2_IMAGE_CLIENT=1',
               'BF2_IMAGE_RENDDX9=1', 'BF2_RENDDX9=1', 'BF2_IMAGE_SWIFFPLAYER=1']
    if current and not aidll:
        # Observe definitions in the policy headers themselves; ordinary source
        # files see the policy already established by their forced/header includes.
        if not path.endswith('Core/BuildConfig.h'):
            defines.append('BF2_NATIVE_X87=1')
        if not path.endswith(('Core/BuildConfig.h', 'Platform/X87Compat.h')):
            defines.append('BF2X87_CLIENT_FLOAT=1')
    # This check-only header emits no C++ tokens. Do not count its new include as
    # a change of arithmetic arms; numeric_include_audit.py checks it independently.
    text = re.sub(r'^\s*#\s*include\s+"[^"\n]*NumericPolicyCheck\.h"[^\n]*', '', text, flags=re.M)
    # Retain includes as tokens for selection comparison without opening them.
    text = re.sub(r'^\s*#\s*include\s+([^\n]+)', r'INCLUDED_HEADER(\1)', text, flags=re.M)
    text = re.sub(r'^\s*#\s*(?:pragma|error|warning)[^\n]*', '', text, flags=re.M)
    result = subprocess.run(['clang', '-E', '-P', '-x', 'c++', '-nostdinc', '-undef',
                             *['-D' + d for d in defines], '-'],
                            input=text, text=True, capture_output=True, check=True)
    return result.stdout.split()


def marked_active(lines, current, path, file_guards):
    marked = []
    for i, line in logical_lines(lines):
        marked.append(line)
        if i in file_guards:
            # A marker immediately inside #if/#elif/#ifdef/#ifndef observes the
            # full enclosing context, not just the spelling of this condition.
            marked.append('BF2_NUMERIC_GUARD_LINE_' + str(i))
    tokens = active('\n'.join(marked), current, path)
    selected = {int(token.rsplit('_', 1)[-1]) for token in tokens
                if token.startswith('BF2_NUMERIC_GUARD_LINE_')}
    return [token for token in tokens if not token.startswith('BF2_NUMERIC_GUARD_LINE_')], selected


def include_owners(files, wanted):
    reverse = {}
    root = Path.cwd()
    for path in files:
        if Path(path).suffix not in ('.cpp', '.h', '.inl') or path.endswith('Platform/NumericPolicyCheck.h'):
            continue
        for include in re.findall(r'^\s*#\s*include\s*"([^"]+)"', Path(path).read_text(errors='replace'), re.M):
            for candidate in (Path(path).parent / include, Path('Code/BF2') / include, Path('Code') / include):
                if candidate.is_file():
                    target = str(candidate.resolve().relative_to(root))
                    reverse.setdefault(target, set()).add(path)
                    break
    result = {}
    for path in wanted:
        owners, visited, pending = set(), set(), [path]
        while pending:
            target = pending.pop()
            if target in visited:
                continue
            visited.add(target)
            for parent in reverse.get(target, ()):
                if parent.endswith('.cpp'):
                    owners.add(parent)
                else:
                    pending.append(parent)
        result[path] = sorted(owners)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', default='9921a15d')
    parser.add_argument('--output', default='out/numeric-selection')
    parser.add_argument('--write-catalog', action='store_true',
                        help='refresh the generated catalog in docs/native-client-numerics.md')
    args = parser.parse_args()
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    files = subprocess.check_output(['git', 'ls-files', 'Code/BF2'], text=True).splitlines()
    baseline_files = set(subprocess.check_output(
        ['git', 'ls-tree', '-r', '--name-only', args.base, '--', 'Code/BF2'], text=True).splitlines())
    rows, changed = [], []
    hunks = set(subprocess.check_output(['git', 'diff', '--name-only', args.base, '--', 'Code/BF2'], text=True).splitlines())
    for path in files:
        if Path(path).suffix not in ('.cpp', '.h', '.inl'):
            continue
        new = Path(path).read_text(errors='replace')
        if path.endswith('Platform/NumericPolicyCheck.h'):
            continue
        # Scan the whole subsystem, including numeric files with no bf2x87:: use.
        if not re.search(r'bf2x87|BF2_NATIVE_X87|BF2X87_CLIENT_FLOAT', new) and not path.endswith('BuildConfig.h'):
            continue
        old = old_text(args.base, path) if path in baseline_files else ''
        before, after = old.splitlines(), new.splitlines()
        mapping = {}
        for tag, i, j, k, l in difflib.SequenceMatcher(a=before, b=after, autojunk=False).get_opcodes():
            if tag == 'equal':
                mapping.update((x, k + x - i) for x in range(i, j))
            elif tag == 'replace':
                mapping.update((x, min(k + x - i, l - 1)) for x in range(i, j))
        old_guards, new_guards = guards(before), guards(after)
        old_active, old_selected = marked_active(before, False, path, old_guards)
        new_active, new_selected = marked_active(after, True, path, new_guards)
        used = set()
        for i, (guard, context, arm) in old_guards.items():
            j = mapping.get(i)
            match = new_guards.get(j, ('', '', ''))
            if j in new_guards:
                used.add(j)
            if '/AI/AIDLL/' in path:
                effect = 'AI compiles DEDICATED=1: adapter macro and arithmetic remain unchanged.'
            elif 'BF2_NATIVE_X87' in guard and path.endswith('BuildConfig.h'):
                effect = 'Adapter policy definition: absent before, enabled for default MSVC native clients now; extended opt-in excluded.'
            elif 'BF2_NATIVE_X87' in guard:
                effect = 'BF2_NATIVE_X87 undefined before, defined now: portable arm enabled (subject to enclosing guards); legacy alternative disabled. Numeric type now binary32.'
            elif guard != match[0] or context != match[1]:
                effect = 'Default MSVC native client now selects shared binary32; legacy x86/dedicated/AI dispatch retained.'
            else:
                effect = 'Guard unchanged. Any selected bf2x87::Real changes binary64 to binary32; ABI/platform dispatch unchanged.'
            rows.append([path, i + 1, '' if j is None else j + 1, guard, match[0], arm, match[2], effect, context, match[1],
                         'yes' if i in old_selected else 'no', 'yes' if j in new_selected else 'no',
                         alternative_arm(before, i), '' if j is None else alternative_arm(after, j)])
        for j in sorted(new_guards.keys() - used):
            guard, context, arm = new_guards[j]
            rows.append([path, '', j + 1, '', guard, '', arm, 'New policy definition or assertion; see first arm.', '', context,
                         '', 'yes' if j in new_selected else 'no', '', alternative_arm(after, j)])
        if path not in ('Code/BF2/Core/BuildConfig.h', 'Code/BF2/Platform/X87Compat.h'):
            if old_active != new_active:
                reason = 'active source selection'
            elif '/AI/AIDLL/' not in path and re.search(r'\bbf2x87::|using namespace bf2x87', ' '.join(new_active)):
                reason = 'shared helper/type selection; source tokens unchanged'
            else:
                continue
            changed.append((path, 'yes' if path in hunks else 'no', reason))
    with (output / 'msvc-guards.csv').open('w', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(['file', 'before line', 'after line', 'guard before', 'guard after',
                         'first arm before', 'first arm after', 'MSVC x64 consequence',
                         'enclosing conditions before', 'enclosing conditions after',
                         'first arm selected before', 'first arm selected after',
                         'alternative arms before', 'alternative arms after'])
        writer.writerows(rows)
    with (output / 'active-files.csv').open('w', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(['file', 'has source diff', 'reason'])
        writer.writerows(changed)
    native_guards = sorted({(row[0], int(row[2]), row[4]) for row in rows
                            if row[2] and 'BF2_NATIVE_X87' in row[4]})
    (output / 'portable-numeric-guards.txt').write_text(''.join(
        f'{path}:{line}: {guard}\n' for path, line, guard in native_guards))
    print(f'{len(rows)} guards in {len(set(row[0] for row in rows))} files; '
          f'{len(changed)} files depend on changed selection '
          f'({sum(h == "no" for _, h, _ in changed)} without a hunk).')
    if args.write_catalog:
        doc = Path('docs/native-client-numerics.md')
        begin = '<!-- BEGIN GENERATED NUMERIC CATALOG -->'
        end = '<!-- END GENERATED NUMERIC CATALOG -->'
        catalog = [begin, '', f'This audit covers {len(changed)} adapter/helper source files '
                   f'({sum(p.endswith(".cpp") for p, _, _ in changed)} `.cpp`, '
                   f'{sum(p.endswith(".inl") for p, _, _ in changed)} `.inl`, '
                   f'{sum(p.endswith(".h") for p, _, _ in changed)} `.h`). '
                   'The policy/check headers are `Core/BuildConfig.h`, `Platform/X87Compat.h` and '
                   '`Platform/NumericPolicyCheck.h`; '
                   '[Math/PortableX87.h](../Code/BF2/Math/PortableX87.h) supplies the expression adapters.', '']
        for reason, title in [('active source selection', 'Files with active source selection changes'),
                              ('shared helper/type selection; source tokens unchanged', 'Additional active helper/type users')]:
            group = [(p, h) for p, h, r in changed if r == reason]
            catalog += ['### ' + title, '', f'{len(group)} files. "Diff" means a source hunk relative to `{args.base}`, including comments.', '',
                        '| Source | Diff |', '| --- | --- |']
            catalog += [f'| [{p.removeprefix("Code/BF2/")}](../{p}) | {h} |' for p, h in group]
            catalog.append('')
        owners = include_owners(files, [p for p, _, _ in changed if not p.endswith('.cpp')])
        catalog += ['### Include owners for the build log', '',
                    'Quoted-include owners are listed conservatively, including conditional includes. '
                    'Check the applicable Windows image manifest; an include path alone does not establish active code.', '',
                    '| Included source | Owning translation units |', '| --- | --- |']
        for path, parents in owners.items():
            links = ', '.join(f'[{p.removeprefix("Code/BF2/")}](../{p})' for p in parents)
            catalog.append(f'| [{path.removeprefix("Code/BF2/")}](../{path}) | {links or "No quoted-include owner found; inspect the image manifest."} |')
        catalog.append('')
        catalog.append(end)
        text = doc.read_text()
        doc.write_text(text[:text.index(begin)] + '\n'.join(catalog) + text[text.index(end) + len(end):])


if __name__ == '__main__':
    main()
