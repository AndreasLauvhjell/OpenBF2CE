#!/usr/bin/env python3
"""Writes Code/BF2/Geom/EnhancedNightLamps.inl: which way each lamp of a night level lights, and where its housing stops the light. Own code.

  gen-night-lamps.py lamp-cones.csv fixture-turns.csv > Code/BF2/Geom/EnhancedNightLamps.inl

Both files are made from the game files outside this repository (graphics/light-simulation/v3/night-maps): one row for each lamp, in the same order. lamp-cones.csv says where light can leave (rays from the lamp),
fixture-turns.csv which lamp mesh it hangs in and how that mesh is turned.
The angles of the fixtures are read from the shape of their meshes and from what such lamps do [CHOSEN]. All are half angles from the axis: full light up to the first, none from the second on.
"""
import csv, math, sys

# mesh: axis in the space of the mesh, full, none
DOWN = (0.0, -1.0, 0.0)
FIXTURES = {
    # Street lamps: a closed housing with a bowl of glass under it. The bowl hangs a little out of the housing, so a little light goes level.
    'lamp_post': (DOWN, 70, 100), 'xp1_light_glow_17': (DOWN, 70, 100),
    'lamppost_highway_01': (DOWN, 70, 100), 'lamppost_highway_02': (DOWN, 70, 100), 'xp1_lamppost_highway_01_glow': (DOWN, 70, 100), 'xp1_lamppost_highway_02_glow': (DOWN, 70, 100),
    'xp1_devils_lamp': (DOWN, 110, 130),        # a lantern: glass on four sides, a roof
    'xp1_lightbulb': (DOWN, 140, 165), 'xp1_lightbulb_glow': (DOWN, 140, 165),       # a bare bulb: only its socket stops light
    'xp1_lightbulb_shade': (DOWN, 60, 80),      # the bulb stands 3 cm over the edge of a cone of sheet metal, 12 cm wide
    'floodlight': (DOWN, 80, 110),              # a mast with three heads that look out and down. The level has one lamp in the middle for all three
    # Floods: the way of their glass. It is flat and lies open, so it lights wide: the wall and the door under the lamp get about half of what a lamp without a housing gives them, the wall over it nothing.
    'xp1_motion_lamp': ((0.0, -0.26, 0.97), 60, 100), 'xp1_motion_lamp_glow': ((0.0, -0.26, 0.97), 60, 100), 'xp1_construction_lamp': ((0.0, 0.26, 0.97), 60, 100),
}
# mesh: middle of its glass or bulb in the space of the mesh, metres from it at most. Only a lamp that stands there can show as a point of light (switch lampSeen): the levels have lamps up to 1.5 m beside their mesh,
# and those were white points in empty air (night round of 2026-12-27). Lamps on a mast of flood lights are not here: they stand up to 4 m under its heads.
BOWL, SMALL = 0.25, 0.15
GLASS = {
    'lamp_post': ([(1.69, 2.48, 0.0)], BOWL), 'xp1_light_glow_17': ([(1.69, 2.48, 0.0)], BOWL),
    'lamppost_highway_01': ([(-1.0, 2.97, 0.0)], BOWL), 'xp1_lamppost_highway_01_glow': ([(-1.0, 2.97, 0.0)], BOWL),
    'lamppost_highway_02': ([(-2.15, 2.85, 0.0), (2.15, 2.85, 0.0)], BOWL), 'xp1_lamppost_highway_02_glow': ([(-2.15, 2.85, 0.0), (2.15, 2.85, 0.0)], BOWL),
    'xp1_devils_lamp': ([(0.0, 2.4, 0.0)], SMALL),
    'xp1_lightbulb': ([(0.0, 0.04, 0.0)], SMALL), 'xp1_lightbulb_glow': ([(0.0, 0.04, 0.0)], SMALL), 'xp1_lightbulb_shade': ([(0.0, 0.0, 0.0)], SMALL),
    'xp1_motion_lamp': ([(0.0, -0.05, 0.18)], SMALL), 'xp1_motion_lamp_glow': ([(0.0, 0.27, 0.08)], SMALL), 'xp1_construction_lamp': ([(0.0, 0.22, 0.06)], SMALL),
}
NEAR = 1.5          # metres: a lamp hangs in this mesh
PAIR = 3.0          # metres: the second copy of a lamp (DY in its name) takes the cone of the first


def unit(v):
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / n for c in v)


def at_glass(row, place):
    if row['fixture'] not in GLASS:
        return 0
    way = [place[c] - float(row['fixture_' + 'xyz'[c]]) for c in range(3)]
    here = [sum(way[c] * float(row['t%d%d' % (r, c)]) for c in range(3)) for r in range(3)]      # in the space of the mesh
    glasses, most = GLASS[row['fixture']]
    return int(min(math.dist(here, g) for g in glasses) <= most)


def main():
    cones, turns = (list(csv.DictReader(open(name, newline=''))) for name in sys.argv[1:3])
    assert len(cones) == len(turns)
    lamps = []
    for a, b in zip(cones, turns):
        place = tuple(float(a[c]) for c in 'xyz')
        assert all(abs(place[i] - float(b[c])) < 0.01 for i, c in enumerate('xyz')), 'the files do not have the same order'
        cone = None
        if b['fixture'] in FIXTURES and float(b['distance_m']) <= NEAR:
            axis, full, none = FIXTURES[b['fixture']]
            cone = (unit([sum(axis[r] * float(b['t%d%d' % (r, c)]) for r in range(3)) for c in range(3)]), full, none, b['fixture'], int(a['dynamic_copy'] == '0') and at_glass(b, place))
        elif a['kind'] == 'shell' and a['dynamic_copy'] == '0':        # on a wall or under a ceiling: nothing behind it
            none = min(int(a['half_angle_deg']), 170)
            cone = (unit([float(a['axis_' + c]) for c in 'xyz']), max(none - 25, 30), none, 'house', 0)
        lamps.append([a['level'], a['dynamic_copy'] == '1', place, cone])
    for lamp in lamps:
        if not lamp[1] or lamp[3]:
            continue
        near = [(math.dist(lamp[2], o[2]), i) for i, o in enumerate(lamps) if o[0] == lamp[0] and not o[1] and o[3] and math.dist(lamp[2], o[2]) < PAIR]
        if near:
            lamp[3] = (*lamps[min(near)[1]][3][:4], 0)
    print('// Made by tools/gfx11/enhanced-shaders/gen-night-lamps.py. x, y, z of the lamp, the way it lights, half angle of full light and of no light, in degrees, 1 = the lamp stands at the glass of its mesh (it can show as a point of light). Lamps that are not here light all round.')
    for level in dict.fromkeys(l[0] for l in lamps):
        kinds = {}
        for l in lamps:
            if l[0] == level and l[3]:
                kinds.setdefault(l[3][3], []).append(l)
        left = sum(1 for l in lamps if l[0] == level and not l[3])
        print('// ---- %s: %d lamps, %d more light all round' % (level.lower(), sum(map(len, kinds.values())), left))
        for kind, all_ in kinds.items():
            print('// %s' % ('on a wall, under a ceiling or beside something else that stops the light' if kind == 'house' else kind))
            for i in range(0, len(all_), 3):
                print(' '.join('{ %sf, %sf, %sf, %sf, %sf, %sf, %d, %d, %d },' % (*('%.3f' % c for c in l[2]), *('%.3f' % (c + 0.0) for c in l[3][0]), l[3][1], l[3][2], l[3][4]) for l in all_[i:i + 3]))


main()
