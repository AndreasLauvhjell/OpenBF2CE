#!/usr/bin/env python3
"""Finds build faults on Linux before the slow MSVC build: python3 tools/gfx11/check-build.py [--base COMMIT] [--jobs 4]

Needs g++-mingw-w64-x86-64. Reads the working tree, writes only in a temporary folder. It does not take the place of the MSVC build.
1. Includes and syntax: every unit of RendDX9.dll (Code/Build/renddx9.cmd) is compiled with NO extra include folder, as the MSVC build does it.
2. RendDX9.dll: names of the project that a unit needs and no unit defines (LNK2001).
3. BF2.exe: CMake takes every .cpp under Code/BF2 into the game too. The units changed since --base are compiled again without BF2_IMAGE_RENDDX9.
   A name that they newly need must have a home in the game. A file that is only for RendDX9.dll needs #ifdef BF2_IMAGE_RENDDX9 round its text.
4. New .cpp files that no list of the RendDX9.dll build names.
5. New lines with std::min( or std::max( outside Platform/Gfx11: windows.h has macros with these names, and MSVC stops with C2589. MinGW does not see it. Write (std::min)(a, b).
Units that MinGW cannot read (they use what only MSVC has) are counted and named only if they changed since --base."""
import argparse, concurrent.futures as cf, os, re, shutil, subprocess, sys, tempfile

GXX, NM = 'x86_64-w64-mingw32-g++', 'x86_64-w64-mingw32-nm'
FLAGS = ('-std=c++17 -O0 -c -w -fpermissive -fno-access-control -fmax-errors=300 -DDEDICATED=0 -DBF2_GFX_DX11=1 -DBF2_PLUGIN_ABI_NATIVE=1 '
         '-DWIN32 -D_WINDOWS -DNOMINMAX -include cmath -include BF2/Core/BuildConfig.h').split()

def git(*a):
    return subprocess.run(['git', *a], check=True, capture_output=True, text=True).stdout

def export(files, read, to):
    """Copies the sources; #error lines ask for MSVC and are taken out."""
    for f in files:
        if not re.search(r'\.(cpp|c|h|hpp|inl|inc)$', f) or '/External/python' in f.lower(): continue
        data = read(f)
        if data is None: continue
        if f.endswith('/GeometryPartAccess.h'):                      # a part of it is only for MSVC, but MinGW can read it
            data = data.replace(b'#if defined(_MSC_VER) || defined(BF2_STATIC_PLUGINS)', b'#if 1')
        path = os.path.join(to, f[len('Code/'):]); os.makedirs(os.path.dirname(path), exist_ok=True)
        if '/External/' not in f: data = re.sub(rb'(?m)^([ \t]*)#[ \t]*error.*$', rb'\1', data)
        with open(path, 'wb') as out: out.write(data)

def from_disk(f):
    try: return open(f, 'rb').read()
    except OSError: return None

def build(tree, unit, tag, dll):
    out = os.path.join(tree, 'o', tag + '_' + unit.replace('/', '_') + '.o'); os.makedirs(os.path.dirname(out), exist_ok=True)
    more = ['-DBF2_IMAGE_RENDDX9'] if dll else []
    if unit.startswith(('Geom/', 'RendDX9/')): more += ['-Dsmall=char']      # as rpcndr.h of Windows has it: a variable must not have that name
    if '/d9/D9D3dx' in unit: more += ['-DBF2_D3DX_PORT=1']
    p = subprocess.run([GXX, *FLAGS, *more, 'BF2/' + unit, '-o', out], cwd=tree, capture_output=True, text=True)
    if p.returncode: return unit, None, None, [l for l in p.stderr.splitlines() if 'error' in l]
    has, needs = set(), set()
    for line in subprocess.run([NM, '-C', out], capture_output=True, text=True).stdout.splitlines():
        m = re.match(r'[0-9a-f ]{16} (\w) (.*)', line)
        if m: (needs if m[1] == 'U' else has).add(m[2])
    return unit, has, needs, []

def ours(name):
    return re.match(r'(vtable for |typeinfo for |guard variable for )?(dice|bf2gfx11|renddx9abi|renddx9)\b', name) is not None

def defines(text):
    """Names that a unit which MinGW cannot read seems to define: a function with a body, or a variable. A call alone does not count."""
    text = re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)
    names = set(re.findall(r'(?m)^(?!extern\b|return\b|#)[ \t]{0,4}(?:[\w:<>,*&]+[ \t*&]+)*(?:\w+::)*~?(\w+)[ \t]*\([^;{}]*\)[^;{}()]*(?::[^;{}]*(?:\{[^{}]*\}[^;{}]*)*)?\{', text))
    names |= {'vtable ' + c for c in re.findall(r'(?m)^[^;#\n]*?\b(\w+)::~?\w+[ \t]*\([^;\n]*$', text)}
    return names | set(re.findall(r'(?m)^(?!extern\b|return\b|using\b|#)(?:[\w:<>,]+[ \t*&]+)+(\w+)[ \t]*(?:=[^;]*|\[[^;]*|\{[^;]*)?;', text))

def last(name):
    """dice::a::B::f(int) const -> f. A name in a unit that MinGW cannot read counts as defined there."""
    if name.startswith(('vtable for ', 'typeinfo for ')): return 'vtable ' + re.findall(r'\w+', name)[-1]
    return re.findall(r'\w+', re.sub(r'\(.*', '', re.sub(r'<.*?>|\[abi:\w+\]', '', name)) or name)[-1]

def main():
    a = argparse.ArgumentParser(); a.add_argument('--base', default='HEAD~1'); a.add_argument('--jobs', type=int, default=4); a = a.parse_args()
    if not shutil.which(GXX): sys.exit(GXX + ' is missing')
    os.chdir(git('rev-parse', '--show-toplevel').strip())
    files = git('ls-files', '--cached', '--others', '--exclude-standard', 'Code').splitlines()
    listed = open('Code/Build/renddx9.cmd', errors='replace').read()
    units = sorted({u.replace('\\', '/') for u in re.findall(r'"%BF2%\\([^"%*!]+\.cpp)"', listed)})
    kit = sorted({'../RendDX9Abi/' + u.replace('\\', '/') for u in re.findall(r'"%ABI%\\([^"%*!]+\.cpp)"', listed)})
    changed = [f[len('Code/BF2/'):] for f in git('diff', '--name-only', '--diff-filter=AM', a.base, '--', 'Code/BF2/*.cpp').splitlines()]
    new = [f[len('Code/BF2/'):] for f in git('diff', '--name-only', '--diff-filter=A', a.base, '--', 'Code/BF2/*.cpp').splitlines()]
    names = {os.path.basename(f) for f in files}
    bad = 0
    def report(text):
        nonlocal bad; bad += 1; print('FAULT', text)
    with tempfile.TemporaryDirectory(prefix='bf2-check-') as top, cf.ThreadPoolExecutor(a.jobs) as pool:
        now, old = os.path.join(top, 'now'), os.path.join(top, 'old')
        export(files, from_disk, now)
        game = [u for u in changed if not u.startswith(('Platform/Gfx11/', 'External/', 'Memory/', 'AI/AIDLL/'))]
        dll = [pool.submit(build, now, u, 'dll', True) for u in units + kit]
        exe = [pool.submit(build, now, u, 'exe', False) for u in game]
        def base(f):
            p = subprocess.run(['git', 'show', a.base + ':' + f], capture_output=True); return p.stdout if p.returncode == 0 else None
        # The headers of the base commit are needed too, so its whole tree is written out.
        with subprocess.Popen(['git', 'archive', a.base, 'Code'], stdout=subprocess.PIPE) as tar:
            raw = os.path.join(top, 'raw'); os.makedirs(raw); subprocess.run(['tar', 'x', '-C', raw, '--exclude=*/External/python*'], stdin=tar.stdout, check=True)
        export(git('ls-tree', '-r', '--name-only', a.base, 'Code').splitlines(), lambda f: from_disk(os.path.join(raw, f)), old)
        was = [pool.submit(build, old, u, 'exe', False) for u in game if u not in new]

        def fresh(errors, before):
            """The errors that the base commit did not have; the line number does not count."""
            known = {re.sub(r':\d+:\d+', '', e) for e in before}
            return [e for e in errors if re.sub(r':\d+:\d+', '', e) not in known][:5]
        has, needs, unread = set(), {}, set()
        for r in dll:
            unit, h, n, errors = r.result()
            if errors:
                try: text = open(os.path.join(now, 'BF2', unit), errors='replace').read()
                except OSError: text = ''
                unread |= defines(text)
                lost = [m for e in errors for m in re.findall(r'error: ([^:]+): No such file', e)]
                own = any(os.path.basename(f) in names for f in lost)
                if own or (unit in changed and not lost and (unit in new or fresh(errors, build(old, unit, 'dll', True)[3]))): report('RendDX9.dll, %s does not compile:\n   %s' % (unit, '\n   '.join(fresh(errors, []) if own or unit in new else fresh(errors, build(old, unit, 'dll', True)[3]))))
                else: print('not read', unit, errors[0][:200])
                continue
            has |= h
            for name in n: needs.setdefault(name, []).append(unit)
        print('RendDX9.dll: %d units' % len(units + kit))
        for name in sorted(n for n in needs if ours(n) and n not in has and last(n) not in unread):
            report('RendDX9.dll: nobody defines %s, needed by %s' % (name, ', '.join(needs[name][:3])))

        before, after, said = {}, {}, {}
        for r in was: unit, _, n, said[unit] = r.result(); before[unit] = n or set()
        home = set()
        for r in exe:
            unit, h, n, errors = r.result()
            if errors and unit not in new and not fresh(errors, said[unit]): print('not read', unit, errors[0][:200]); continue
            if errors: report('BF2.exe, %s does not compile:\n   %s' % (unit, '\n   '.join(fresh(errors, said.get(unit, []))))); continue
            home |= h; after[unit] = n
        known = set().union(*before.values()) if before else set()
        written = set()                                          # a new file has nothing to compare with: its names must stand in some file of the game
        if any(u in new for u in after):
            for f in files:
                if not f.startswith('Code/BF2/') or not f.endswith('.cpp') or f.startswith(('Code/BF2/RendDX9/', 'Code/BF2/AI/AIDLL/')): continue
                text = open(os.path.join(now, f[len('Code/'):]), errors='replace').read()
                if '#ifdef BF2_IMAGE_RENDDX9' not in text[:3000]: written |= defines(text)
        for unit, n in sorted(after.items()):
            for name in sorted(x for x in n if ours(x) and x not in home and x not in known and x not in before.get(unit, ()) and not (unit in new and last(x) in written)):
                report('BF2.exe: %s newly needs %s: is it defined in the game?' % (unit, name))
        print('BF2.exe: %d changed units' % len(game))
    for unit in new:
        if unit not in units and unit.startswith(('Geom/', 'RendDX9/', 'Platform/Gfx11/')): report('%s is new and not in Code/Build/renddx9.cmd' % unit)
    at = None
    for line in git('diff', '-U0', '--diff-filter=AM', a.base, '--', 'Code/BF2').splitlines():
        if line.startswith('+++ '):
            at = line[6:] if re.search(r'\.(cpp|h|inl)$', line) and not line.startswith(('+++ b/Code/BF2/Platform/Gfx11/', '+++ b/Code/BF2/External/')) else None
            if at and re.search(r'define NOMINMAX|undef (min|max)\b', open(at, errors='replace').read()): at = None
        elif at and line.startswith('+') and re.search(r'\bstd::(min|max)\(|>::(min|max)\(', line.split('//')[0]): report('%s: a macro of Windows breaks this line, write (std::min)(a, b): %s' % (at, line[1:].strip()[:120]))
    print('%d faults' % bad); return 1 if bad else 0

if __name__ == '__main__': sys.exit(main())
