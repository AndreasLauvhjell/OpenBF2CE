#!/usr/bin/env python3
"""Check numeric declaration visibility under a simulated MSVC x64 client profile.

Expand repository includes with Clang's preprocessor, omitting system/SDK includes.
This checks conditional includes and declaration order, not C++ types, overloads,
the Windows SDK/STL, MSVC code generation, linking or runtime behavior. Two workers
are used; each translation unit is preprocessed separately. No software is installed.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
HEADERS = {
    'Code/BF2/Platform/X87Compat.h': 'bf2x87',
    'Code/BF2/Math/PortableX87.h': 'bf2x87',
    'Code/BF2/RendDX9/RendDX9Math.h': 'rendmath',
}
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"\n]+)[>"]', re.M)
DECL = re.compile(r'\binline\s+[^;{]*?\b(\w+)\s*\(|\busing\s+(\w+)\s*='
                  r'|\btypedef\s+[^;]+?\b(\w+)\s*;|^\s*const\s+\w+\s+(\w+)\s*=', re.M)


def catalog():
    doc = (ROOT / 'docs/native-client-numerics.md').read_text()
    body = doc.split('<!-- BEGIN GENERATED NUMERIC CATALOG -->')[1]
    classes = {}
    for title, section in zip(('selection', 'helper'),
                              body.split('### ')[1:3]):
        for path in re.findall(r'\]\(\.\./(Code/BF2/[^)]+\.cpp)\)', section):
            classes[path] = title
    owners = set(re.findall(r'\]\(\.\./(Code/BF2/[^)]+\.cpp)\)', body)) - classes.keys()
    return classes, owners


def plugins():
    variables = {
        'CODE': 'Code', 'BF2': 'Code/BF2', 'ABI': 'Code/RendDX9Abi',
        'RD9ABI': 'Code/RendDX9Abi', 'EXT': 'Code/BF2/External',
        'SWF': 'Code/BF2/External/gameswf/SwiffPlayer', 'SND': 'Code/BF2/Sound/SoundEngine',
        'FWD': 'Code/BF2/Platform/Gfx/D3D9Forward',
        'FFB': 'Code/BF2/External/ffmpeg-bink',
        'OGG': 'Code/BF2/External/libogg-1.3.6', 'VORBIS': 'Code/BF2/External/libvorbis-1.3.7',
    }
    result = {}
    for plugin in ('renddx9', 'swiffplayer', 'bf2audio'):
        variables['ABI'] = 'Code/' + {'renddx9': 'RendDX9Abi',
            'swiffplayer': 'SwiffPlayerAbi', 'bf2audio': 'BF2AudioAbi'}[plugin]
        # Include all literal C/C++ source paths, even optional fallback/seam entries.
        # Non-source comments are excluded; paths used by the compile loops are retained.
        script = '\n'.join(line for line in (ROOT / f'Code/Build/{plugin}.cmd').read_text().splitlines()
                           if not line.lstrip().lower().startswith('rem '))
        paths = set()
        for raw in re.findall(r'"([^"\n]+\.(?:cpp|c))"', script, re.I):
            path = re.sub(r'[%!]([A-Z0-9_]+)[%!]', lambda m: variables[m[1]], raw)
            path = path.replace('\\', '/')
            if not (ROOT / path).is_file():
                raise RuntimeError(f'Unresolved plugin source: {plugin}: {raw} -> {path}')
            paths.add(path)
        result[plugin] = sorted(paths)
    return result


class Mirror:
    def __init__(self, output, revision):
        self.root = output / 'includes'
        self.revision = revision
        self.seen = set()
        self.declarations = {'bf2x87': set(), 'rendmath': set()}
        self.omitted = set()
        self.git = subprocess.Popen(['git', 'cat-file', '--batch'], cwd=ROOT,
                                    stdin=subprocess.PIPE, stdout=subprocess.PIPE) if revision else None

    def read(self, path):
        if self.revision:
            self.git.stdin.write(f'{self.revision}:{path}\n'.encode())
            self.git.stdin.flush()
            header = self.git.stdout.readline().split()
            if header[-1] == b'missing':
                raise RuntimeError(f'Missing revision source: {self.revision}:{path}')
            content = self.git.stdout.read(int(header[-1]))
            self.git.stdout.read(1)
            return content.decode(errors='replace')
        return (ROOT / path).read_text(errors='replace')

    def close(self):
        if self.git:
            self.git.stdin.close()
            self.git.wait()

    def add(self, path):
        if path in self.seen:
            return
        self.seen.add(path)
        source = self.read(path)
        namespace = HEADERS.get(path)
        if namespace:
            lines = []
            # Instrument namespace declarations, not similarly named local variables.
            stripped = re.sub(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"',
                              lambda m: '\n' * m[0].count('\n'), source)
            depth = 0
            namespace_depth = 3 if namespace == 'rendmath' else 1
            for line, code in zip(source.splitlines(), stripped.splitlines()):
                match = DECL.search(code)
                if match and depth == namespace_depth:
                    name = next(g for g in match.groups() if g)
                    self.declarations[namespace].add(name)
                    lines.append(f'AUDIT_DECL_{namespace}_{name}')
                lines.append(line)
                depth += code.count('{') - code.count('}')
            source = '\n'.join(lines) + '\n'

        def include(match):
            name = match[2].replace('\\', '/')
            bases = ([Path(path).parent] if match[1] == '"' else []) + [
                Path('Code/BF2'), Path('Code'), Path('Code/BF2/External'),
                Path('Code/BF2/External/gameswf'),
                Path('Code/BF2/External/libogg-1.3.6/include'),
                Path('Code/BF2/External/libvorbis-1.3.7/include'),
                Path('Code/BF2/External/ffmpeg-bink/shim')]
            for base in bases:
                target = (ROOT / base / name).resolve()
                if target.is_file() and target.is_relative_to(ROOT):
                    relative = target.relative_to(ROOT).as_posix()
                    self.add(relative)
                    return '#include "' + (self.root / relative).as_posix() + '"'
            self.omitted.add(name)
            return '// audit: external include omitted: ' + name

        source = INCLUDE.sub(include, source)
        destination = self.root / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(source)


def visibility(text, names):
    declared = {'bf2x87': set(), 'rendmath': set()}
    imported = []
    depth = 0
    failures, uses = [], 0
    patterns = [r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                r'AUDIT_DECL_(bf2x87|rendmath)_(\w+)',
                r'\b(bf2x87|rendmath)::(\w+)',
                r'using\s+namespace\s+(bf2x87|rendmath)\s*;',
                r'(?<![\w:.])(' + '|'.join(sorted(set.union(*names.values()))) + r')\s*\(',
                r'([{}])']
    for match in re.finditer('|'.join('(?:' + p + ')' for p in patterns), text):
        if match[0][0] in ('"', "'"):
            continue
        declaration_ns, declaration, use_ns, use, import_ns, bare, brace = match.groups()
        if declaration_ns:
            declared[declaration_ns].add(declaration)
        elif use_ns:
            uses += 1
            if use not in declared[use_ns]:
                failures.append(use_ns + '::' + use)
        elif import_ns:
            imported.append((import_ns, depth))
            if not declared[import_ns]:
                failures.append('using namespace ' + import_ns)
        elif bare:
            for ns, _ in imported:
                if bare in names[ns] and bare not in declared[ns]:
                    failures.append(ns + '::' + bare + ' (unqualified)')
        elif brace == '{':
            depth += 1
        elif brace == '}':
            imported = [(ns, level) for ns, level in imported if level < depth]
            depth -= 1
    return uses, sorted(set(failures))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', default='out/numeric-includes')
    parser.add_argument('--revision', help='audit an existing revision instead of the working tree')
    args = parser.parse_args()
    os.chdir(ROOT)
    output = (ROOT / args.output).resolve()
    output.mkdir(parents=True, exist_ok=True)
    classes, owners = catalog()
    manifests = plugins()
    jobs = [(path, 'catalog-' + category, '') for path, category in sorted(classes.items())]
    jobs += [(path, 'include-owner', '') for path in sorted(owners)]
    for plugin, paths in manifests.items():
        jobs += [(path, plugin, 'BF2_IMAGE_' + {'renddx9': 'RENDDX9',
                  'swiffplayer': 'SWIFFPLAYER', 'bf2audio': 'BF2AUDIO'}[plugin] + '=1')
                 for path in paths]
    mirror = Mirror(output, args.revision)
    mirror.add('Code/BF2/Core/BuildConfig.h')
    for path, _, _ in jobs:
        mirror.add(path)
    mirror.close()
    (output / 'omitted-includes.txt').write_text('\n'.join(sorted(mirror.omitted)) + '\n')
    defines = ['_MSC_VER=1940', '_WIN32=1', '_WIN64=1', '_M_X64=100', '_M_AMD64=100',
               'WIN32=1', '_WINDOWS=1', 'DEDICATED=0', '_DLL=1', '_MT=1',
               'D3DX_SDK_VERSION=25',
               'BF2_PLUGIN_ABI_NATIVE=1', '_ITERATOR_DEBUG_LEVEL=0',
               'LDBL_MANT_DIG=53', '__cplusplus=199711L', '_MSVC_LANG=201402L']

    def check(job):
        path, category, image = job
        images = [image] if image else ['BF2_IMAGE_CLIENT=1', 'BF2_IMAGE_RENDDX9=1',
                                       'BF2_IMAGE_SWIFFPLAYER=1', 'BF2_IMAGE_BF2AUDIO=1']
        # The renderer .cmd uses /MD without /DNDEBUG; SwiffPlayer/audio specify it.
        if category != 'renddx9':
            images.append('NDEBUG=1')
        command = ['clang', '-E', '-P', '-x', 'c++', '-nostdinc', '-undef',
                   '-Wno-builtin-macro-redefined', *['-D' + d for d in defines + images]]
        wrapper = '#include "' + str(mirror.root / path) + '"\n'
        wrapper += '#if defined(BF2_NATIVE_X87)\nAUDIT_ADAPTER_ENABLED\n#endif\n'
        forced = subprocess.run(command + ['-include', str(mirror.root / 'Code/BF2/Core/BuildConfig.h'), '-'],
                                input=wrapper, text=True, capture_output=True)
        key = category + '/' + path.replace('/', '_')
        artifact = output / 'preprocessed' / key
        artifact.parent.mkdir(parents=True, exist_ok=True)
        artifact.with_suffix('.ii').write_text(forced.stdout)
        artifact.with_suffix('.log').write_text(forced.stderr)
        uses, failures = visibility(forced.stdout, mirror.declarations)
        if forced.returncode:
            failures.append('preprocessor error (see log)')
        missing = 'n/a'
        if category.startswith('catalog-') or category == 'include-owner':
            unforced = subprocess.run(command + ['-'], input=wrapper, text=True, capture_output=True)
            if unforced.returncode and 'force-include Core/BuildConfig.h' in unforced.stderr:
                missing = 'rejected'
            elif not unforced.returncode and 'AUDIT_ADAPTER_ENABLED' in unforced.stdout:
                missing = 'transitive policy include'
            else:
                missing = 'MISSED'
            artifact.with_suffix('.missing.log').write_text(unforced.stderr)
        return [category, path, uses, '; '.join(failures), missing]

    with ThreadPoolExecutor(max_workers=2) as pool:
        rows = list(pool.map(check, jobs))
    with (output / 'results.csv').open('w', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(['class', 'translation unit', 'qualified uses', 'missing declarations/errors',
                         'missing forced include'])
        writer.writerows(rows)
    for category in sorted({row[0] for row in rows}):
        group = [r for r in rows if r[0] == category]
        print(f'{category}: {len(group)} TUs, {sum(bool(r[3]) for r in group)} declaration/preprocessing failures, '
              f'{sum(r[4] == "MISSED" for r in group)} missed forced-include checks, '
              f'{sum(r[4] == "transitive policy include" for r in group)} transitive policy includes')
    failed = [row for row in rows if row[3] or row[4] == 'MISSED']
    for row in failed:
        print(': '.join(map(str, row)))
    print('Repository include expansion only; external headers omitted. MSVC compilation still required.')
    return bool(failed)


if __name__ == '__main__':
    raise SystemExit(main())
