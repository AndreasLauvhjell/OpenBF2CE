"""Compares what two runs of the game drew (BF2_CENSUS files, draw-census-on-bf7bbba2.patch).

    python draw_census.py dx9.txt dx12.txt [title]

Pairs the stops of the camera path by camera position and compares, per stop, the set of things that the engine chose
(name, geom, level of detail, place) and, at the ends of the legs, the number of triangles that went to the graphics card in one frame.
Compare two runs of the same renderer first: that is the noise (soldiers, flags, vehicles and particles move).
"""
import collections
import sys

KINDS = {'SM': 'houses, objects, near trees', 'OG': 'far trees (cells)', 'GR': 'grass (cells)', 'BM': 'vehicles, weapons', 'SK': 'soldiers'}


def read(path):
    stops, order, now, seen = {}, [], None, collections.Counter()
    marks = []
    with open(path, encoding='latin-1') as f:
        for line in f:
            p = line.rstrip('\r\n').split('|')
            if p[0] == 'F' and len(p) == 10:
                place = tuple(p[3:9])
                key = place + (seen[place],)
                seen[place] += 1
                now = {'frame': int(p[1]), 'still': int(p[2]), 'place': place, 'things': set()}
                stops[key] = now
                order.append(key)
            elif p[0] == 'O' and len(p) == 9 and now is not None:
                now['things'].add((p[1], p[2], p[3], p[4], round(float(p[5]), 1), round(float(p[6]), 1), round(float(p[7]), 1), float(p[8])))
            elif p[0] == 'T' and len(p) == 4 and now is not None:
                marks.append((now['place'], int(p[1]), int(p[2]), int(p[3])))
    return stops, order, marks


def per_frame(marks):
    """(draws, triangles) of one frame at each place with two marks far apart."""
    out = collections.OrderedDict()
    for a, b in zip(marks, marks[1:]):
        if a[0] == b[0] and b[1] - a[1] >= 1500:
            n = b[1] - a[1]
            out[a[0]] = ((b[2] - a[2]) / n, (b[3] - a[3]) / n)
    return out


def main():
    a, order, marks_a = read(sys.argv[1])
    b, _, marks_b = read(sys.argv[2])
    print('== ' + (sys.argv[3] if len(sys.argv) > 3 else sys.argv[1] + '  against  ' + sys.argv[2]))
    both = [k for k in order if k in b and a[k]['things'] and b[k]['things']]
    print('stops: %d in the first, %d in the second, %d compared' % (len(a), len(b), len(both)))
    if not both:
        return 1
    total = collections.Counter()
    worst = []
    names = collections.Counter()
    for k in both:
        x = {t[:7]: t[7] for t in a[k]['things']}
        y = {t[:7]: t[7] for t in b[k]['things']}
        # the same thing with another level of detail
        lod_x = {(t[0], t[1], t[2]) + t[4:]: t[3] for t in x}
        lod_y = {(t[0], t[1], t[2]) + t[4:]: t[3] for t in y}
        bad = 0
        for t in x:
            total[t[0], 'first'] += 1
            total[t[0], 'metres'] = max(total[t[0], 'metres'], x[t])
        for t in y:
            total[t[0], 'second'] += 1
            total[t[0], 'metres2'] = max(total[t[0], 'metres2'], y[t])
        for t, lod in lod_x.items():
            if t not in lod_y:
                total[t[0], 'missing'] += 1
                names['missing in the second: %s %s' % (t[0], t[1])] += 1
                bad += t[0] in ('SM', 'OG', 'GR')
            elif lod_y[t] != lod:
                total[t[0], 'coarser' if int(lod_y[t]) > int(lod) else 'finer'] += 1
                names['other detail in the second: %s %s' % (t[0], t[1])] += 1
                bad += t[0] == 'SM'
        for t in lod_y:
            if t not in lod_x:
                total[t[0], 'extra'] += 1
                names['only in the second: %s %s' % (t[0], t[1])] += 1
        worst.append((bad, k))
    print('%-30s %10s %10s %9s %7s %9s %7s %18s' % ('all stops together', 'first', 'second', 'missing', 'extra', 'coarser', 'finer', 'farthest (m)'))
    for kind, text in KINDS.items():
        c = lambda what: total[kind, what]
        print('%-30s %10d %10d %9d %7d %9d %7d %8.0f %8.0f' % (text, c('first'), c('second'), c('missing'), c('extra'), c('coarser'), c('finer'), c('metres'), c('metres2')))
    worst.sort(key=lambda w: -w[0])
    print('worst stop: %d differences at camera %s' % (worst[0][0], ' '.join(worst[0][1][:3])))
    for text, n in names.most_common(12):
        print('  %6d x %s' % (n, text))
    pa, pb = per_frame(marks_a), per_frame(marks_b)
    print('one frame, to the graphics card:')
    for place in pa:
        if place in pb:
            print('  camera %-28s draws %8.1f %8.1f   triangles %12.0f %12.0f  (%+.2f %%)' % (
                ' '.join(place[:3]), pa[place][0], pb[place][0], pa[place][1], pb[place][1], 100.0 * (pb[place][1] / max(pa[place][1], 1) - 1)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
