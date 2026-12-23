# Real water and wind (feature page)

Branch: `theoretical/ce/feature/real-water`, based on `f8cd6928e`. Status: **theoretical** (never compiled on this
base, never run in the game; only text checks and offline simulations). See
[tutorial](../real-water-tutorial.md) for the step-by-step guide and test blocks, and
[content requirements](content/real-water/requirements.md) for the files you need.

Everything is off by default. With every switch at its default the game behaves like the base. This branch has no
settings loader, so values typed in the console are NOT saved between starts. Use the settings loader of
`base/rf/feature/client-settings-file` (not copied here) or put the lines into your own `.con` files.

Side: C = client, S = server. "Same" = the value must be the same on the server and on every client, because physics,
waves and flow run on both sides from the shared tick. Retail clients cannot join a server with these features on.

| Command | Side | Values | Default | What it does (0 / default = retail) |
| --- | --- | --- | --- | --- |
| `openbf2.physics.windScale` | C+S same | 0..10 | 0 | Factor on the global wind that moves physics bodies. 0 = no wind drag change. |
| `openbf2.physics.windMax` | C+S same | 0..100 m/s | 15 | Upper limit of the wind speed used. |
| `openbf2.physics.windScaleSoldier` / `windScaleVehicle` / `windScaleWing` / `windScaleOther` | C+S same | 0..10 | 0.3 / 1 / 1 / 1 | Per-consumer factor, times `windScale`. |
| `openbf2.water.windScroll` | C | 0/1 | 0 | 3D water pattern also drifts with the wind. |
| `openbf2.water.windScrollScale` / `windScrollMax` | C | 0..1 / 0..100 | 0.03 / 15 | Drift as a fraction of wind speed; wind speed limit. |
| `openbf2.wind.gusts` | C+S same | 0/1 | 0 | Wind gusts on the shared tick. |
| `openbf2.wind.gustAmplitude` / `gustPeriod` | C+S same | 0..1 / 1..120 s | 0.5 / 8 | Size and period of gusts. |
| `openbf2.water.waves` | C+S same | 0/1 | 0 | Gerstner wave height for boats and bodies. 0 = flat water. |
| `openbf2.water.wavesCount` | C+S same | 1..4 | 3 | Number of waves. |
| `openbf2.water.wavesAmplitude` | C+S same | 0..5 m | 0.8 | Wave height scale. |
| `openbf2.water.wavesLength` | C+S same | 8..400 m | 40 | Wave length. |
| `openbf2.water.wavesSteepness` | C+S same | 0..0.8 | 0.5 | Sharpness of the crests (limited to a slope of 0.35 per wave set). |
| `openbf2.water.wavesSpread` | C+S same | 0..90 deg | 40 | Direction spread around the wind. |
| `openbf2.water.wavesMinWind` | C+S same | 0..30 m/s | 3 | Wind speed below which waves fade out. |
| `openbf2.water.wavesShoreDepth` | C+S same | 1..50 m | 6 | Waves fade in shallow water. |
| `openbf2.water.wavesWindExponent` | C+S same | 0.5..3 | 1 | Wave size below 12 m/s = full size x (wind/12)^exponent. 1 = linear. |
| `openbf2.water.flow` | C+S same | 0/1 | 0 | Currents and waterfalls push floaters and waders. |
| `openbf2.water.flowMax` | C+S same | 0..10 m/s | 3 | Current speed limit. |
| `openbf2.water.flowScaleVehicle` / `flowScaleSoldier` / `flowScaleOther` | C+S same | 0..4 | 1 / 0.3 / 1 | Push factor per body type. |
| `openbf2.water.flowRelax` | C+S same | 0..4 1/s | 0.8 | How fast a body reaches the current speed. |
| `openbf2.water.flowMaxAccel` | C+S same | 0..10 m/s2 | 3 | Largest push. |
| `openbf2.water.flowWakeSpeed` | C+S same | 0..5 m/s | 0.3 | Speed range of the wake effect. |
| `openbf2.water.flowPulse` | C+S same | 0..0.5 | 0.1 | Slow pulsing of the current. |
| `openbf2.water.flowSinkCap` | C+S same | 0/1 | 0 | 1 = clamp the summed vertical push of plunge pools to `flowMaxAccel`. |
| `openbf2.water.flowAutoLoad` | C+S same | 0/1 | 0 | 1 = at level load run `<level>/openbf2-water-flow.con`. Set before the level loads. |
| `openbf2.waterFlowAdd cx cz halfLength halfWidth yawDeg [speed]` | C+S same | command | none | Adds a current volume. |
| `openbf2.waterFlowAddFall cx cz radius speed [sink]` | C+S same | command | none | Adds a waterfall plunge pool. |
| `openbf2.waterFlowTemplate <name> <radius> <speed> <sink>` | C+S same | command | none | Every object of that template gets a plunge pool (up to 16 rows). |
| `openbf2.waterFlowClear` | C+S | command | - | Removes all flow volumes. |
| `openbf2.water.shader` | C | 0/1 | 0 | 3D water uses `openbf2_waterbase.fx` (and the xpack file). Needs the files, see requirements. After a change run `shadermanager.reloadAllEffects`. |
| `openbf2.water.shaderPhases` / `shaderFoam` | C | 0/1 | 0 / 0 | Two-phase flow scroll (ps_2_a or higher); foam from surface compression. |
| `openbf2.water.shaderPhaseScale` / `shaderPhasePeriod` / `shaderWaveNormal` / `shaderFoamThreshold` / `shaderFoamGain` | C | 0..1 / 1..120 s / 0..4 / 0..1 / 0..20 | 0.03 / 10 / 1 / 0.7 / 3 | Shader look tuning. |
| `openbf2.water.shaderGridCells` | C | 0 / 64 / 128 | 0 | Sea grid cells per side. 0 = 128 with shader 1, else the retail 64. Set before the first level. |
| `openbf2.water.windGustFactor`, `openbf2.water.shaderWaveData` | C | - | - | Written by the game. Do not set by hand. |

Moving waves in the picture need both `openbf2.water.waves 1` and `openbf2.water.shader 1`.
If the console row `openbf2.gfx.enhanced.water` exists (branch `ce/feature/dx12-enhanced`) and is 1, its water file is used
first for the vanilla base and our foam is skipped; the expansion-pack base ignores it.

## Settings files
The base template (`mods/<mod>/settings/openbf2-clientsettings.con` and `openbf2-serversettings.con`, with the loader)
lives on `bf2ce-base` and is NOT part of this branch, so no settings file is shipped here (no new file names invented).
Ready-to-paste lines, commented, are in [example-settings.con](content/real-water/example-settings.con): put the client
rows into `openbf2-clientsettings.con` and the shared physics rows into both files when you merge with `bf2ce-base`.

## What is not tested
Nothing in this branch was compiled or run on this base. The shader files were never compiled here, and the loading of
`openbf2_waterwaves.fxh` from `mods/xpack/shaders/` is unverified. Loose files in the mod folder are not seen by the
content check; put the shader files in the mod archive if the loose files are not picked up.
