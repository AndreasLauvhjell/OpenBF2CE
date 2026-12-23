#!/usr/bin/env python3
"""Makes the ground shadow map of a level (openbf2.gfx.enhanced.groundShadows, "2026 realistic") from ray traced sun shadow maps.

    python pack-ground-shadow.py OUT.sunground STILL.sunshade [PLANTS.sunshade]

The .sunshade files hold the share of the sun that reaches the ground (first of two 16 bit values, see docs/bf2ce/dx12-enhanced.md). This file keeps only that value, in 8 bits,
as large as the first map; the second map (plants) is multiplied in. Put the result into a zip as objects/sunshade/<level>.sunground. It shrinks a lot in a zip."""
import struct
import sys

import numpy as np


def read(path):
    data = open(path, "rb").read()
    if data[:8] != b"SUNSHD01":
        sys.exit(f"{path} is not a sun shadow map")
    width, height, low_x, low_z, step = struct.unpack_from("<2i3f", data, 8)
    return np.frombuffer(data, "<u2", width * height * 2, 64).reshape(height, width, 2)[..., 0].astype(np.float32) / 65535, (low_x, low_z, step), data[36:48]


def along(size, low, step, low2, step2, size2):
    """Where the middles of `size` texels lie in the other map: two neighbours and the share of the second."""
    at = (low + (np.arange(size) + 0.5) * step - low2) / step2 - 0.5
    first = np.floor(at).astype(int)
    return np.clip(first, 0, size2 - 1), np.clip(first + 1, 0, size2 - 1), (at - first).astype(np.float32)


if len(sys.argv) not in (3, 4):
    sys.exit(__doc__)
sun, (x, z, step), to_sun = read(sys.argv[2])
if len(sys.argv) == 4:
    plants, (x2, z2, step2), to_sun2 = read(sys.argv[3])
    if to_sun2 != to_sun:
        sys.exit("the two maps were made for different suns")
    a, b, f = along(sun.shape[1], x, step, x2, step2, plants.shape[1])
    c, d, g = along(sun.shape[0], z, step, z2, step2, plants.shape[0])
    for row in range(sun.shape[0]):                     # row by row: a map of 0.25 m would need gigabytes at once
        line = plants[c[row]] * (1 - g[row]) + plants[d[row]] * g[row]
        sun[row] *= line[a] * (1 - f) + line[b] * f
with open(sys.argv[1], "wb") as out:
    out.write(b"SUNGRD01" + struct.pack("<2i3f", sun.shape[1], sun.shape[0], x, z, step) + to_sun + bytes(8))
    out.write(np.round(sun * 255).astype(np.uint8).tobytes())
print(f"{sys.argv[1]}: {sun.shape[1]} x {sun.shape[0]}, {step} m, {100 * float((sun < 0.5).mean()):.2f} % in the shade")
