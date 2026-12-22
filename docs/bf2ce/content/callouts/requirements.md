# Content requirements: callouts

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- callouts ----`). Example: `openbf2-clientsettings.con.example` here.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- callouts ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (9)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.callout.packOnlyWhenEmpty` | client | bool |
| `openbf2.callout.recharging` | client | bool |
| `openbf2.callout.reload` | client | bool |
| `openbf2.callout.reloadLaunchers` | client | bool |
| `openbf2.callout.reloadMinInterval` | client | int |
| `openbf2.sv.callout.packOnlyWhenEmpty` | server | bool |
| `openbf2.sv.callout.recharging` | server | bool |
| `openbf2.sv.callout.reload` | server | bool |
| `openbf2.sv.callout.reloadLaunchers` | server | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
