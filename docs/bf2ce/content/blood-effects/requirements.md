# Content requirements: blood-effects

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

`Common/Material/OpenBf2_Helmets.con` and sound `openbf2_headshot` for the headshot cue; blood colours go in a section of `openbf2-clientsettings.con`.

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- blood-effects ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (43)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.effects.bloodSync` | client | int |
| `openbf2.effects.groundblood` | client | int |
| `openbf2.effects.groundblood.head.reachScale` | client | float |
| `openbf2.effects.groundblood.head.sizeScale` | client | float |
| `openbf2.effects.groundblood.lifetime` | client | float |
| `openbf2.effects.groundblood.look0.color` | client | Vec3 |
| `openbf2.effects.groundblood.look0.maxHalfSize` | client | float |
| `openbf2.effects.groundblood.look0.minHalfSize` | client | float |
| `openbf2.effects.groundblood.look0.texture` | client | std::string |
| `openbf2.effects.groundblood.look1.color` | client | Vec3 |
| `openbf2.effects.groundblood.look1.maxHalfSize` | client | float |
| `openbf2.effects.groundblood.look1.minHalfSize` | client | float |
| `openbf2.effects.groundblood.look1.texture` | client | std::string |
| `openbf2.effects.groundblood.look2.color` | client | Vec3 |
| `openbf2.effects.groundblood.look2.maxHalfSize` | client | float |
| `openbf2.effects.groundblood.look2.minHalfSize` | client | float |
| `openbf2.effects.groundblood.look2.texture` | client | std::string |
| `openbf2.effects.groundblood.maxHalfSize` | client | float |
| `openbf2.effects.groundblood.maxPoolDecals` | client | int |
| `openbf2.effects.groundblood.maxStains` | client | int |
| `openbf2.effects.groundblood.pool.decals` | client | int |
| `openbf2.effects.groundblood.pool.interval` | client | float |
| `openbf2.effects.groundblood.pool.restDistance` | client | float |
| `openbf2.effects.groundblood.pool.restSeconds` | client | float |
| `openbf2.effects.groundblood.pool.spread` | client | float |
| `openbf2.effects.groundblood.stain.dropHeight` | client | float |
| `openbf2.effects.groundblood.stain.jitter` | client | float |
| `openbf2.effects.groundblood.stain.reachMax` | client | float |
| `openbf2.effects.groundblood.stain.reachMin` | client | float |
| `openbf2.effects.groundblood.stain.spacing` | client | float |
| `openbf2.effects.groundblood.stain.spacingSeconds` | client | float |
| `openbf2.effects.redblood` | client | bool |
| `openbf2.effects.redblood.bodyColorEnd` | client | Vec3 |
| `openbf2.effects.redblood.bodyColorStart` | client | Vec3 |
| `openbf2.effects.redblood.extraBodyTemplates` | client | std::string |
| `openbf2.effects.redblood.extraHeadTemplates` | client | std::string |
| `openbf2.effects.redblood.headColorEnd` | client | Vec3 |
| `openbf2.effects.redblood.headColorStart` | client | Vec3 |
| `openbf2.effects.redblood.knifeVest` | client | bool |
| `openbf2.effects.redblood.knifeVest.attacker` | client | std::string |
| `openbf2.effects.redblood.knifeVest.effect` | client | std::string |
| `openbf2.effects.redblood.knifeVest.slot` | client | int |
| `openbf2.effects.redblood.knifeVest.target` | client | std::string |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
