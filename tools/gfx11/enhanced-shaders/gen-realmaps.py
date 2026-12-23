# Writes Code/BF2/Geom/EnhancedRealMaps.inl from realistic-maps.csv, and checks the numbers against the values that the study gave.
import csv, os
H = os.path.dirname(os.path.abspath(__file__)); rows = list(csv.DictReader(open(os.path.join(H, 'realistic-maps.csv')))); names = list(rows[0])[1:]
def P(c, k, d):
    gh, gd, al, w = (.970678, .508342, 17.0681, .447829) if d < 7.5 else (.988177, .555671, 21.9955, .481955); gh *= k; gd *= k
    hg = lambda g: (1 - g * g) * .0795775 * max(1 + g * g - 2 * g * c, 1e-4) ** -1.5
    return (1 - w) * hg(gh) + w * hg(gd) * (1 + al * c * c) / (1 + al * (1 + 2 * gd * gd) / 3)
def fog(m, c, lit):
    from math import exp
    r = {k: float(m[k]) for k in names}; T = exp(-r['tauSun']); d = r['droplet']; direct = min(P(c, 1, d), 30) * T; multi = (1 - T) * exp(-.357 * r['tauSun']) * (.748 * min(P(c, .989, d), 30) + 1.057 * P(c, .595, d)); o = []
    for ch in 'RGB':
        L = r['fogSun' + ch] * (direct * lit + multi) + r['rest0' + ch]; v = (.18 * (L / .18) ** 1.75) ** (1 / 2.2); o.append(round(v if v < .75 else .75 + .25 * (1 - exp(-(v - .75) / .25)), 4))
    return o
film = lambda x: x ** .82 if x > .1 else .1514 * (x * 10) ** .5
by = {m['map']: m for m in rows}
for m, c, lit, want in (('songhua_stalemate', .5, 1, (.8466, .8170, .7890)), ('songhua_stalemate', .5, 0, (.8045, .7751, .7542)), ('songhua_stalemate', -.8, 1, (.6855, .6698, .6757)), ('fushe_pass', .5, 1, (.6155, .6484, .7076)), ('fushe_pass', .5, 0, (.4847, .5213, .5929)), ('fushe_pass', -.8, 1, (.5021, .5381, .6080))):
    got = fog(by[m], c, lit); print('ok ' if max(abs(a - b) for a, b in zip(got, want)) < .002 else 'BAD', m, c, lit, got, want)
f = by['fushe_pass']; print('surface', [[round(film(float(f['sun' + c]) * s + float(f['sky' + c]) * k), 4) for c in 'RGB'] for s, k in ((1, 1), (0, 1), (0, .1))])
out = '// Made by tools/gfx11/enhanced-shaders/gen-realmaps.py from realistic-maps.csv. Do not change by hand.\n' + ''.join('{ "%s", { %s } },\n' % (r['map'], ', '.join('%gf' % float(r[n]) if '.' in '%g' % float(r[n]) else '%g.0f' % float(r[n]) for n in names)) for r in rows)
open(os.path.join(H, '..', '..', '..', 'Code', 'BF2', 'Geom', 'EnhancedRealMaps.inl'), 'w', newline='\n').write(out); print(len(rows), 'maps')
