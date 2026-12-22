# How well is a soldier hidden in a smoke grenade cloud: stock (hard cut at the surface) against soft smoke? Monte Carlo with flat pictures that face the camera.
# "before" = the whole soft range before the surface (first version, dropped), "middle" = the range lies half before and half behind it (OpenBF2_SoftSmoke.hlsli).
# Numbers of the stock grenade: 22 pictures of 4 m and 22 of 8 m (e_hgr_SmokeGrenade.tweak). Cloud radius and opacity of one picture are assumptions, so several are shown.
import numpy as np
RANGE = 0.40        # OBF2_SMOKE_SOFT_RANGE
def visible(radius, forward, opacity, mode, trials=600, seed=1):
    rng = np.random.default_rng(seed); n = 44; stock = []; soft = []
    px = rng.uniform(-.25, .25, 40); py = rng.uniform(0, 1.8, 40)                       # 40 points on the body
    for _ in range(trials):
        s = np.r_[np.full(22, 4.), np.full(22, 8.)] * rng.uniform(.8, 1., n)
        v = rng.normal(size=(n, 3)); v /= np.linalg.norm(v, axis=1)[:, None]
        p = v * (radius * rng.uniform(0, 1, n) ** (1/3))[:, None]; p[:, 1] = abs(p[:, 1])
        d = -forward - p[:, 2]                                                          # metres from the picture to the soldier, positive = picture in front
        alpha = opacity * np.clip(1 - ((px[:, None] - p[:, 0])**2 + (py[:, None] - p[:, 1])**2) / (s/2)**2, 0, 1)
        r = np.minimum(RANGE, .5 * s)
        f = np.clip(d / r, 0, 1) if mode == 'before' else np.clip(.5 + d / r, 0, 1)
        stock.append(np.prod(1 - alpha * (d > 0), axis=1).mean()); soft.append(np.prod(1 - alpha * f, axis=1).mean())
    return 100 * np.mean(stock), 100 * np.mean(soft)
print('radius  soldier  opacity  visible stock  before  middle   (before, middle: change in points of 100)')
for radius in (3, 5, 8):
    for part, name in ((0, 'middle'), (.6, 'front'), (.9, 'edge')):
        for opacity in (.3, .6):
            a, b = visible(radius, part * radius, opacity, 'before'); _, c = visible(radius, part * radius, opacity, 'middle')
            print(f'{radius} m     {name:7}  {opacity}      {a:5.1f}          {b - a:+5.1f}   {c - a:+5.1f}')
