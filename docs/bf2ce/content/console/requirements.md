# Content requirements: console

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- console ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (28)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.console.alias` | client | command |
| `openbf2.console.blueHelp` | client | bool |
| `openbf2.console.chat` | client | bool |
| `openbf2.console.clear` | client | command |
| `openbf2.console.didYouMean` | client | bool |
| `openbf2.console.dump` | client | command |
| `openbf2.console.events` | client | bool |
| `openbf2.console.help` | client | command |
| `openbf2.console.kills` | client | bool |
| `openbf2.console.list` | client | command |
| `openbf2.console.log` | client | command |
| `openbf2.console.mute` | client | bool |
| `openbf2.console.personal` | client | bool |
| `openbf2.console.radio` | client | bool |
| `openbf2.console.rowColours` | client | bool |
| `openbf2.console.TABfirststructonly` | client | bool |
| `openbf2.console.unalias` | client | command |
| `openbf2.stats.audio` | client | bool |
| `openbf2.stats.audio.log` | client | bool |
| `openbf2.stats.fireRate` | client | bool |
| `openbf2.stats.fireRate.log` | client | bool |
| `openbf2.stats.frame` | client | bool |
| `openbf2.stats.frame.log` | client | bool |
| `openbf2.stats.net` | client | bool |
| `openbf2.stats.net.log` | client | bool |
| `openbf2.stats.perf` | client | bool |
| `openbf2.stats.perf.log` | client | bool |
| `openbf2.stats.showall` | client | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
