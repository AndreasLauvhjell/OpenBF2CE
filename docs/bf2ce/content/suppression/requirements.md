# Content requirements: suppression

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

`suppressioneffect_shader_client.zip` with `openbf2_suppression.fx` at its root, mounted with `fileManager.mountArchive`; a suppression sound; suppression values on the weapons.

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- suppression ----`). Example: `openbf2-clientsettings.con.example` here.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- suppression ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (9)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.suppression.debugRing` | client | bool |
| `openbf2.suppression.effectScale` | client | float |
| `openbf2.suppression.sound` | client | std::string |
| `openbf2.suppression.tunnel` | client | bool |
| `openbf2.suppression.tunnelDark` | client | float |
| `openbf2.suppression.tunnelInner` | client | float |
| `openbf2.suppression.tunnelOuter` | client | float |
| `openbf2.suppression.tunnelSoft` | client | float |
| `openbf2.sv.suppression.fillScale` | server | float |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
