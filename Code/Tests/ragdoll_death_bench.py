"""Many random ragdoll deaths in the testbed, old behaviour against the death model, as numbers.

Build the testbed with ragdoll_death_sim.py first; this runs its executable. Each case is one death of
a joined client's body (server and client solver, states at 30 Hz with 100 ms delay, for 1 s).

    python Code/Tests/ragdoll_death_bench.py --exe <out>/ragdoll_death_sim.exe --scripts <...Animations>
        --output <dir> [--count 400] [--tune "name=value ..."] [--variant label="name=value ..."]
"""
import argparse
import math
import random
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import ragdoll_death_sim as sim

SECONDS = 8.0
TERRAIN = ["flat", "slope up", "slope down", "kerb", "drop", "side slope"]


def ground(terrain, x, z):
    return {1: 0.36 * z, 2: -0.36 * z, 3: 0.35 * min(1.0, max(0.0, (z - 0.35) / 0.3)),
            4: -0.6 * min(1.0, max(0.0, (z - 0.35) / 0.6)),
            5: 0.36 * x}.get(terrain, 0.0)


def cases(count, seed=20261219):
    rng = random.Random(seed)
    for number in range(count):
        pose = rng.choices(["stand", "crouch", "prone", "run"], [45, 20, 15, 20])[0]
        bone = rng.choices([15, 31, 47, 2, 7, 1, 6, 16, 32], [18, 18, 12, 11, 11, 5, 5, 10, 10])[0]
        power = rng.choice([0.6, 0.7, 1.0, 1.0, 1.15, 1.5, 1.7, 1.7])
        yaw = rng.uniform(0.0, 360.0)
        shot = math.radians(rng.uniform(0.0, 360.0))
        direction = (round(math.sin(shot), 3), round(rng.uniform(-0.25, 0.05), 3), round(math.cos(shot), 3))
        yield dict(pose=pose, bone=bone, direction=direction, cause=power,
                   terrain=rng.choices(range(6), [50, 10, 10, 10, 10, 10])[0],
                   speed=round(rng.uniform(3.0, 7.0), 2) if pose == "run" else 0.0,
                   move=rng.choice([0, 0, 0, 90, -90, 180]), seed=number + 1, yaw=round(yaw, 1))


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def mid(a, b):
    return ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / n, a[1] / n, a[2] / n)


def angle(a, b):
    return math.degrees(math.acos(max(-1.0, min(1.0, dot(unit(a), unit(b))))))


def body(p):
    """The engine's body frame: right = hip 1 - hip 6, up = hips to shoulders, forward = up x right."""
    hips, shoulders = mid(p[1], p[6]), mid(p[15], p[31])
    right = unit(sub(p[1], p[6]))
    up = sub(shoulders, hips)
    along = dot(up, right)
    up = unit(sub(up, (right[0] * along, right[1] * along, right[2] * along)))
    return hips, shoulders, right, up, cross(up, right)


def joints(p):
    """Signed knee bends (negative = bent backwards), thigh flexions, elbow bends and the neck."""
    hips, shoulders, right, up, forward = body(p)
    knees, thighs, elbows = [], [], []
    for hip, knee, ankle in ((1, 2, 4), (6, 7, 9)):
        thigh, shin = unit(sub(p[knee], p[hip])), unit(sub(p[ankle], p[knee]))
        front = unit(cross(right, thigh))
        bend = angle(thigh, shin)
        knees.append(bend if dot(shin, front) <= 0 else -bend)
        down, ahead = -dot(thigh, up), dot(thigh, forward)
        thighs.append(math.degrees(math.atan2(ahead, down)) if math.hypot(down, ahead) > 0.3 else 0.0)
    for shoulder, elbow, hand in ((15, 16, 19), (31, 32, 34)):
        elbows.append(angle(sub(p[elbow], p[shoulder]), sub(p[hand], p[elbow])))
    return knees, thighs, elbows, angle(sub(p[47], shoulders), up)


def arm_in_trunk(p):
    """An elbow, hand or forearm middle inside 80 % of the trunk ellipse (0.07 x 0.10 m) between hips and shoulders."""
    hips, shoulders = mid(p[1], p[6]), mid(p[15], p[31])
    right = unit(sub(p[1], p[6]))
    up = sub(shoulders, hips)
    up = unit(sub(up, tuple(right[i] * dot(up, right) for i in range(3))))
    forward = cross(up, right)
    height = dot(sub(shoulders, hips), up)
    for e, h in ((16, 19), (32, 34)):
        for point in (p[e], p[h], mid(p[e], p[h])):
            rel = sub(point, hips)
            if 0.0 < dot(rel, up) < height and (dot(rel, right) / 0.056) ** 2 + (dot(rel, forward) / 0.08) ** 2 < 1.0:
                return True
    return False


NAMES = [
    ("arm_in_any", "an arm inside the trunk while falling (t > 0.3 s)"),
    ("arm_in", "an arm inside the trunk at rest"),
    ("knee_back", "knee bent backwards at rest (> 10 deg)"),
    ("knee_back_any", "knee bent backwards while falling (> 25 deg)"),
    ("thigh_range", "hip outside range at rest (flex > 135 or back > 45)"),
    ("elbow_fold", "elbow folded at rest (> 155 deg)"),
    ("neck", "neck over 75 deg at rest"),
    ("leg_up", "knee or ankle 0.25 m above the hips at rest"),
    ("not_lying", "trunk not down at rest (sitting, kneeling)"),
    ("pop_up", "rose 0.25 m again after the fall"),
    ("jump", "a joint moved 0.25 m in 1/30 s against the hips (snap)"),
    ("under", "a joint under the ground at rest"),
    ("restless", "still moving after 6 s"),
    ("creep", "body crept 0.1 m in the last 2 s"),
    ("crossed", "ankles crossed at rest"),
]
VALUES = [("ground_time", "s to the trunk being down"), ("rest_time", "s until still"),
          ("travel", "m the hips travelled"), ("split", "m client-server difference at rest")]


def measure(case, frames, server):
    terrain = case["terrain"]
    high = lambda p: p[1] - ground(terrain, p[0], p[2])
    out = dict.fromkeys([n for n, _ in NAMES], False)
    previous, low_since, lowest, rest, ground_time = None, False, 9.0, 0.0, SECONDS
    for t, p in frames:
        hips, shoulders = mid(p[1], p[6]), mid(p[15], p[31])
        if previous:
            step = max(math.dist(p[b], previous[b]) for b in p)
            if step > 0.015:
                rest = t
            # relative to the hips: a runner's whole body may move 0.3 m in a frame
            moved = sub(mid(p[1], p[6]), mid(previous[1], previous[6]))
            if t > 0.15 and max(math.dist(sub(p[k], previous[k]), moved) for k in p) > 0.25:
                out["jump"] = True
        if t > 0.3 and arm_in_trunk(p):
            out["arm_in_any"] = True
        if t > 0.3 and min(joints(p)[0]) < -25:
            out["knee_back_any"] = True
        height = high(shoulders)
        if height < 0.35 and not low_since:
            low_since, ground_time = True, t
        if low_since:
            lowest = min(lowest, height)
            if height - lowest > 0.25:
                out["pop_up"] = True
        previous = p
    end = frames[-1][1]
    hips, shoulders, right = mid(end[1], end[6]), mid(end[15], end[31]), body(end)[2]
    knees, thighs, elbows, neck = joints(end)
    out["arm_in"] = arm_in_trunk(end)
    out["knee_back"] = min(knees) < -10
    out["thigh_range"] = max(thighs) > 135 or min(thighs) < -45
    out["elbow_fold"] = max(elbows) > 155
    out["neck"] = neck > 75
    out["leg_up"] = max(high(end[b]) for b in (2, 4, 7, 9)) - high(hips) > 0.25
    out["not_lying"] = high(shoulders) > 0.45 or high(hips) > 0.45
    out["under"] = min(high(end[b]) for b in end) < -0.04
    out["restless"] = rest > 6.0
    before = next(p for t, p in frames if t >= SECONDS - 2.0)
    out["creep"] = math.dist(hips, mid(before[1], before[6])) > 0.1
    out["crossed"] = dot(sub(end[4], end[9]), right) < -0.15
    out["ground_time"] = ground_time
    out["rest_time"] = rest
    first = mid(frames[0][1][1], frames[0][1][6])
    out["travel"] = math.hypot(hips[0] - first[0], hips[2] - first[2])
    out["split"] = sum(math.dist(end[b], server[-1][1][b]) for b in end) / len(end)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--scripts", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--count", type=int, default=400)
    parser.add_argument("--variant", action="append", default=[], help='label=name=value name=value')
    parser.add_argument("--draw", help="metric name: draw the first eight failing cases of the last variant")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    variants = [("old", "deathModel=0"), ("new", "")]
    if args.variant:
        variants = [tuple(v.split("=", 1)) for v in args.variant]
    todo = list(cases(args.count))

    def one(case, tune):
        options = {k: v for k, v in case.items() if k not in ("pose", "bone", "direction", "cause")}
        frames, server = [sim.run(args.exe, args.scripts, case["pose"], case["bone"], case["direction"],
                                  case["cause"], net=1, seconds=SECONDS, tune=tune, server=s, **options)
                          for s in (False, True)]
        return frames, measure(case, frames, server)

    results = {}
    for label, tune in variants:
        with ThreadPoolExecutor(8) as pool:
            results[label] = list(pool.map(lambda c: one(c, tune), todo))

    print("%-52s %s" % ("share of %d deaths" % len(todo), "  ".join("%8s" % l for l, _ in variants)))
    for key, text in NAMES:
        print("%-52s %s" % (text, "  ".join("%7.1f%%" % (100.0 * sum(m[key] for _, m in results[l]) / len(todo))
                                         for l, _ in variants)))
    for key, text in VALUES:
        print("%-52s %s" % ("median " + text, "  ".join(
            "%8.2f" % sorted(m[key] for _, m in results[l])[len(todo) // 2] for l, _ in variants)))
    label = variants[-1][0]
    print("\nby group (%s): share with a knee back, leg up, not lying, restless" % label)
    for title, pick in [("pose " + p, lambda c, p=p: c["pose"] == p) for p in ("stand", "crouch", "prone", "run")] + [
            (TERRAIN[i], lambda c, i=i: c["terrain"] == i) for i in range(6)]:
        group = [m for c, (_, m) in zip(todo, results[label]) if pick(c)]
        if group:
            print("  %-12s n=%3d  %s" % (title, len(group), "  ".join(
                "%5.1f%%" % (100.0 * sum(m[k] for m in group) / len(group))
                for k in ("knee_back", "leg_up", "not_lying", "restless"))))
    if args.draw:
        failing = [(c, f) for c, (f, m) in zip(todo, results[label]) if m[args.draw]][:8]
        rows = [("%s b%d %s p%.2f" % (c["pose"], c["bone"], TERRAIN[c["terrain"]], c["cause"]), f)
                for c, f in failing]
        if rows:
            sim.draw(rows, args.output / (args.draw + ".png"), times=(0.0, 0.2, 0.33, 0.5, 0.67, 0.9, 1.2, 1.6, 2.2, 4.0, 8.0))
            for c, _ in failing:
                print(c)


if __name__ == "__main__":
    main()
