# Content requirements: ricochet

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- No client commands.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- ricochet ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (3)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sv.ricochet.baseSpeedLoss` | server | int |
| `openbf2.sv.ricochet.extraDrag` | server | int |
| `openbf2.sv.ricochet.speedLossPerDegree` | server | float |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
