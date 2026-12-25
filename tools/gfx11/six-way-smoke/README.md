# Light pictures from six sides for smoke

`sixway` makes two light pictures for a smoke picture that a mod or the game has already. With them (console switch
`openbf2.gfx.enhanced.sixWaySmoke`, 2026 shaders) the lumps of the smoke get light and shade from the real direction of the
sun, the sky, lamps and fires. The opacity of the smoke does not change, so it hides exactly as much as before.

```
cl /O2 /EHsc /std:c++14 sixway.cpp
sixway smoke.dds -frames 4 4 -preview look.ppm
```

`smoke.dds` stays as it is. `smoke_6a.dds` and `smoke_6b.dds` go beside it in the mod. `-frames` is the number of frames across
and down if the picture is a book of frames. All options are at the start of `sixway.cpp`.

All smoke of a mod in one step (Python 3, nothing to install): it finds the smoke pictures and their frames in the effect files,
writes one archive with all light pictures, and prints the line that mounts it. Without `--make` it only shows the list.

```
python make_pictures.py <mod folder> --tool sixway.exe --out <new folder> --make
```

| File | R | G | B | A |
|---|---|---|---|---|
| `X_6a.dds` | light from the right | light from above | light from behind the smoke | 255 |
| `X_6b.dds` | light from the left | light from below | light from the side of the camera | 255 = the pixel has light pictures |

- `value = 2 * stored * stored`. 1 = as bright as a white wall that the same light meets straight on; the smoke is white.
- `l` = direction to the light in the axes of the picture (x right, y up, z away from the camera):
  `light = l.x * l.x * (l.x > 0 ? right : left) + l.y * l.y * (l.y > 0 ? above : below) + l.z * l.z * (l.z > 0 ? behind : front)`.
- The two pictures may be larger or smaller than `X.dds`, but frames and places are the same. A8R8G8B8 or DXT5, with mips.
- The order right, above, behind / left, below, front is the usual one, so pictures from other programs can be used after their
  numbers are changed to the scale above. Then `X.dds` has to come from the same program.

How it works: the opacity of a pixel says how much smoke lies behind it. The outline is blown up like a balloon, and the light
that is painted into the picture shapes the lumps at the front. Then light is followed backwards from each pixel through the
cloud (Henyey-Greenstein 0.6, nothing is absorbed), and the six values are the best fit to all directions.

Pictures made from files of the game belong in a mod, not in this repository.
