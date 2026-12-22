# Real water: content requirements

Nothing is needed for the physics features (wind, waves, currents): they work on any map once the switches are on, with
the same values on the server and on every client.

## Shader files (only for `openbf2.water.shader 1`, client)
Copy from `Code/BF2/RendDX9/Shaders/` into the mod archive (or mod folder):

| File in the repository | Goes to (inside the mod) |
| --- | --- |
| `openbf2_waterbase.fx` | `shaders/openbf2_waterbase.fx` |
| `openbf2_waterwaves.fxh` | `shaders/openbf2_waterwaves.fxh` |
| `openbf2_waterbase_xpack.fx` | `mods/xpack/shaders/openbf2_waterbase_xpack.fx` (only for expansion-pack water files) |
| `openbf2_waterwaves.fxh` | `mods/xpack/shaders/openbf2_waterwaves.fxh` (same file, second copy) |

Best: put all four in the mod zip/archive. The engine maps `shaders/X`, `mods/<mod>/shaders/X` and `mods/xpack/shaders/X`
to one virtual path; the first mounted archive with the name wins. A loose file in `mods/xpack/shaders/` is not verified.
Without the files the shipped shader stays and one warning is logged.

## Flow volumes (optional, per level)
Put `openbf2-water-flow.con` in the level folder and set `openbf2.water.flowAutoLoad 1` before the level loads.
See [openbf2-water-flow.example.con](openbf2-water-flow.example.con). Without the file nothing is added.

## Settings lines
See [example-settings.con](example-settings.con). This branch has no settings loader: paste the lines into your own
`.con` (server `openbf2.con` / client console) or use the loader from `base/rf/feature/client-settings-file`.
