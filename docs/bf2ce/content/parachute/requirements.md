# Content requirements: parachute

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- No client commands.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- parachute ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (9)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sv.parachute.armstiffness` | server | int |
| `openbf2.sv.parachute.deathanimation` | server | int |
| `openbf2.sv.parachute.deathspinchance` | server | int |
| `openbf2.sv.parachute.headhang` | server | int |
| `openbf2.sv.parachute.health` | server | int |
| `openbf2.sv.parachute.joint` | server | int |
| `openbf2.sv.parachute.legstiffness` | server | int |
| `openbf2.sv.parachute.reach` | server | int |
| `openbf2.sv.parachute.stiffness` | server | int |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
