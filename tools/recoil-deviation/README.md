# add_deviation_comp.py

Adds `ObjectTemplate.createComponent DefaultRecoilDeviationComp` to every handheld weapon tweak of a mod that has a `SoldierDeviationComp`.

```
python tools/recoil-deviation/add_deviation_comp.py "<mod folder>"          # list only, writes nothing
python tools/recoil-deviation/add_deviation_comp.py "<mod folder>" --apply  # write, after a backup copy of each zip
```

It reads `ServerArchives.con` of the mod, takes the first mounted zip that holds each `Weapons/Handheld/*.tweak`, and
rewrites that zip. The backup goes to `<mod folder>/backup-recoil-deviation-<time>/`. Running it twice changes nothing.
The block it writes is shown in [examples/recoil-based-deviation/rifle.tweak.example](../../examples/recoil-based-deviation/rifle.tweak.example)
(marked ADDED). Weapon tweaks are text, so they belong to the **server** archives; the client mounts them too.
