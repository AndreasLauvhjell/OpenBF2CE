"""Does smoke hide as much with the billows of OpenBF2_WheelDust.hlsli as without them? Copy of its formulas in numpy. python -I test-cloud-cover.py
Looks through many round pictures that lie over each other at random and compares how much light comes through: mean, and how much of the area one can look through well (more than 30 %)."""
import sys
import numpy as np
SMOKE, DUST, LIGHT, ROLL_SMOKE, ROLL_DUST = .40, .60, .32, 5., 2.       # OpenBF2_Strength.fxh

def rnd(x, y, z):
    x, y, z = np.modf(x * .1031)[0] % 1, np.modf(y * .1030)[0] % 1, np.modf(z * .0973)[0] % 1
    d = x * (y + 33.33) + y * (z + 33.33) + z * (x + 33.33)
    x, y, z = x + d, y + d, z + d
    return ((x + y) * z) % 1

def hills(x, y, z):
    a, b, c = np.floor(x), np.floor(y), np.floor(z)
    u, v, w = (t * t * (3 - 2 * t) for t in (x - a, y - b, z - c))
    r = lambda i, j, k: rnd(a + i, b + j, c + k)
    n = [r(i, j, 0) + (r(i, j, 1) - r(i, j, 0)) * w for j in (0, 1) for i in (0, 1)]
    p, q = n[0] + (n[1] - n[0]) * u, n[2] + (n[3] - n[2]) * u
    return (p + (q - p) * v) * 2 - 1

def billows(x, y, z):
    return hills(x, y, z) + .5 * hills(x * 2.1 + 17.3, y * 2.1 + 17.3, z * 1.6 + 17.3) + .25 * hills(x * 4.3 + 41.9, y * 4.3 + 41.9, z * 2.4 + 41.9)

def shape(alpha, bx, by, age, own, size, dust, sun=(.6, .5)):
    f = max(1.5, size / 1.5)
    x, y, z = bx * f + own * 61, by * f + own * 37 - age * 1.5, own * 53 + age * (ROLL_DUST if dust else ROLL_SMOKE)
    thick = billows(x, y, z)
    swing = (DUST if dust else SMOKE) * (.6 + .4 * age)
    room = np.minimum(1, (1 - alpha) / np.maximum(alpha, 1e-4))
    side = thick - billows(x + sun[0] * .35, y + sun[1] * .35, z)
    return alpha * (1 + np.clip(thick * swing, -1, 1) * room), 1 + np.clip(side * LIGHT, -.5, .5)

if __name__ == '__main__':
    rng = np.random.default_rng(1)
    n = 96
    gx, gy = np.meshgrid(np.linspace(-1, 1, n), np.linspace(-1, 1, n))
    print('kind   size  alpha  pictures   light through: before  after    area over 30 %: before  after')
    for dust, size, peak, count in ((1, 1.5, .25, 6), (1, 3, .4, 10), (0, 2, .3, 12), (0, 4, .3, 12), (0, 4, .6, 12), (0, 8, .5, 20)):
        a = b = ga = gb = 0.
        rounds = 150
        for _ in range(rounds):
            t0 = np.ones((n, n)); t1 = np.ones((n, n))
            for _ in range(count):
                bx, by = gx * .5 + rng.uniform(-.6, .6), gy * .5 + rng.uniform(-.6, .6)
                al = peak * np.clip(1 - bx * bx - by * by, 0, 1)
                s, _l = shape(al, bx, by, rng.uniform(), rng.uniform(), size, dust)
                t0 *= 1 - al; t1 *= 1 - s
            a += t0.mean() / rounds; b += t1.mean() / rounds; ga += (t0 > .3).mean() / rounds; gb += (t1 > .3).mean() / rounds
        print(f"{'dust ' if dust else 'smoke'}  {size:3} m  {peak:.2f}   {count:3}                      {a:.3f}   {b:.3f}                     {ga:.3f}   {gb:.3f}")
