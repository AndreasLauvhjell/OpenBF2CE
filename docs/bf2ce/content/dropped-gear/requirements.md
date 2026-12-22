# Content requirements: dropped-gear

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- dropped-gear ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (27)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.drop.bipodStand` | client | int |
| `openbf2.drop.bipodWeapons` | client | std::string |
| `openbf2.drop.fullCollision` | client | int |
| `openbf2.drop.hatFloatHeight` | client | float |
| `openbf2.drop.headwearOnDeath` | client | int |
| `openbf2.drop.headwearRest` | client | int |
| `openbf2.drop.headwearSpin` | client | float |
| `openbf2.drop.headwearSpinMax` | client | float |
| `openbf2.drop.headwearSpinYaw` | client | float |
| `openbf2.drop.kitGhost` | client | int |
| `openbf2.drop.objectRest` | client | int |
| `openbf2.drop.objectRestMove` | client | float |
| `openbf2.drop.objectRestSeconds` | client | float |
| `openbf2.drop.parachuteHeadwearDropOnDeath` | client | int |
| `openbf2.drop.parachuteWeaponDropOnDeath` | client | int |
| `openbf2.drop.removeHeadwearOnKitTake` | client | int |
| `openbf2.drop.removeOnKitTake` | client | int |
| `openbf2.drop.restBlendByAngle` | client | int |
| `openbf2.drop.restBlendSeconds` | client | float |
| `openbf2.drop.restFlat` | client | int |
| `openbf2.drop.settleDamping` | client | int |
| `openbf2.drop.settleSlideDamping` | client | float |
| `openbf2.drop.settleSpinDamping` | client | float |
| `openbf2.drop.sleepMaxTurn` | client | float |
| `openbf2.drop.weaponOnDeath` | client | int |
| `openbf2.drop.weaponRest` | client | int |
| `openbf2.drop.weaponTime` | client | float |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
