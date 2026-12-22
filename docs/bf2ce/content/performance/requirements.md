# Content requirements: performance

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- performance ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (21)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.perf.cache.boxcorners` | client | bool |
| `openbf2.perf.cache.constants` | client | bool |
| `openbf2.perf.cache.cullcorners` | client | bool |
| `openbf2.perf.cache.cullstill` | client | bool |
| `openbf2.perf.cache.hudflush` | client | bool |
| `openbf2.perf.cache.hudtext` | client | bool |
| `openbf2.perf.cache.labelmove` | client | bool |
| `openbf2.perf.cache.labelquads` | client | bool |
| `openbf2.perf.cache.lookups` | client | bool |
| `openbf2.perf.cache.maplabels` | client | bool |
| `openbf2.perf.cache.markerlabels` | client | bool |
| `openbf2.perf.cache.markerrays` | client | bool |
| `openbf2.perf.cache.nametags` | client | bool |
| `openbf2.perf.cache.nolights` | client | bool |
| `openbf2.perf.cache.pointatlas` | client | bool |
| `openbf2.perf.cache.preload` | client | bool |
| `openbf2.perf.cache.queuegroup` | client | bool |
| `openbf2.perf.cache.roadinverse` | client | bool |
| `openbf2.perf.cache.shaderbits` | client | bool |
| `openbf2.perf.cache.textnodes` | client | bool |
| `openbf2.perf.cache.vegshadow` | client | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
