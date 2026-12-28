#!/usr/bin/env python3
"""Proves that the tier zips in a folder were made from the shader sources in this folder. No compiler, no game, a second or two.
Usage: python check-zips.py [<folder with the zips>] [--stock <folder with bf2/shaders_client and xpack/shaders_client of your own game>]
Default folder: docs/bf2ce/content/dx12-enhanced of this repository.
For every zip: the tier in its OpenBF2_Tier.fxh is the tier in its name; it holds exactly the files that pack-enhanced-shaders.ps1 lists for that tier; every
file is the same as its source (line ends may differ), and has an #endif for each #if. With --stock: no file in a zip is an unchanged file of the original game.
Exit code 0 = all good, 1 = at least one line starts with BAD."""
import glob, os, re, sys, zipfile

here = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]
stock = None
if '--stock' in args:
    i = args.index('--stock'); stock = args[i + 1]; del args[i:i + 2]
folder = args[0] if args else os.path.join(here, '..', '..', '..', 'docs', 'bf2ce', 'content', 'dx12-enhanced')

def norm(data): return data.replace(b'\r\n', b'\n').rstrip()

script = open(os.path.join(here, 'pack-enhanced-shaders.ps1'), encoding='latin-1').read()
table = script[script.index('$min = @{'):script.index('$files = Get-ChildItem')]
low = {n.lower(): int(y) for n, y in re.findall(r'"([^"]+)"\s*=\s*(\d{4})', table)}
waiting = {n.lower() for n in re.findall(r'"([^"]+)"', table[table.index('$waiting'):])}
water = os.path.join(here, '..', '..', '..', 'Code', 'BF2', 'RendDX9', 'Shaders')
sources = {n.lower(): os.path.join(d, n) for d in (here, water) for n in os.listdir(d) if os.path.splitext(n)[1].lower() in ('.fx', '.fxh', '.dfx', '.hlsl', '.hlsli') and n.lower() not in waiting}
for d, _, names in os.walk(os.path.join(here, '..', '..', '..', 'Code', 'BF2', 'External', 'FidelityFX')):      # AMD's FSR 3.1, 2026 only
    sources.update({n.lower(): os.path.join(d, n) for n in names if n.endswith(('.h', '.hlsl'))})
original = set()
if stock:
    for mod in ('bf2', 'xpack'):
        for n in os.listdir(os.path.join(stock, mod, 'shaders_client')):
            path = os.path.join(stock, mod, 'shaders_client', n)
            if os.path.isfile(path): original.add(norm(open(path, 'rb').read()))
    print('original shader files read:', len(original))

bad = 0
zips = sorted(glob.glob(os.path.join(folder, 'openbf2_shaders_*_client.zip')))
names = {os.path.basename(z) for z in zips}
for need in ('2005_vanilla', '2026_realistic_sm5', '2026_realistic_sm6', '2026_faithful'):
    if 'openbf2_shaders_%s_client.zip' % need not in names: print('BAD missing zip', need); bad += 1
for path in zips:
    name = os.path.basename(path); tier = int(name.split('_')[2]); problems = []
    with zipfile.ZipFile(path) as z:
        held = {n.lower(): z.read(n) for n in z.namelist()}
    head = held.pop('openbf2_tier.fxh', b'').decode('latin-1')
    if '// tier %d' % tier not in head or '#define OBF2_TIER %d' % tier not in head: problems.append('wrong or missing tier in OpenBF2_Tier.fxh')
    if tier == 2026 and '#define OBF2_REALISM %d' % ('_realistic_' in name) not in head: problems.append('wrong or missing OBF2_REALISM in OpenBF2_Tier.fxh')
    if ('// shader model 6' in head) != ('_sm6_' in name): problems.append('wrong or missing shader model in OpenBF2_Tier.fxh')
    want = {n for n in sources if low.get(n, 2026) <= tier}
    problems += ['missing ' + n for n in sorted(want - held.keys())] + ['not wanted ' + n for n in sorted(held.keys() - want)]
    for n in sorted(want & held.keys()):
        if norm(held[n]) != norm(open(sources[n], 'rb').read()): problems.append('differs from the source: ' + n)
        text = re.sub(rb'/\*.*?\*/', b'', held[n], flags=re.S)
        ifs, ends = (len(re.findall(rb'(?m)^[ \t]*#[ \t]*' + word, text)) for word in (rb'if', rb'endif'))
        if ifs != ends: problems.append('%d #if and %d #endif: %s' % (ifs, ends, n))
        if norm(held[n]) in original: problems.append('unchanged original file: ' + n)
    print('%s %s: %d files%s' % ('BAD ' if problems else 'ok  ', name, len(held) + 1, ''.join('\n     ' + p for p in problems)))
    bad += len(problems)
print('ZIP CHECK', 'NOT GOOD: %d problem(s)' % bad if bad else 'OK')
sys.exit(1 if bad else 0)
