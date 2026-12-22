# Content requirements: server-network-and-misc

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- No client commands.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- server-network-and-misc ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (35)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.sv.adminFreecam` | server | std::string |
| `openbf2.sv.admins` | server | std::string |
| `openbf2.sv.adminThirdPerson` | server | std::string |
| `openbf2.sv.aiSpawnWithoutHuman` | server | bool |
| `openbf2.sv.botInputIndex` | server | bool |
| `openbf2.sv.covertreloadshout` | server | bool |
| `openbf2.sv.covertreloadshoutfriendlyradius` | server | int |
| `openbf2.sv.covertreloadshoutminfriendlies` | server | int |
| `openbf2.sv.explosionLatencyCompSoldiers` | server | bool |
| `openbf2.sv.fineMouse` | server | bool |
| `openbf2.sv.highResTimer` | server | bool |
| `openbf2.sv.hitConfirmDetails` | server | bool |
| `openbf2.sv.hitDetailsToOthers` | server | bool |
| `openbf2.sv.interpMin` | server | int |
| `openbf2.sv.latencyCompExtra` | server | float |
| `openbf2.sv.latencyCompExtraBase` | server | float |
| `openbf2.sv.latencyCompExtraPerTick` | server | float |
| `openbf2.sv.latencyCompMax` | server | float |
| `openbf2.sv.latencyCompPingFactor` | server | float |
| `openbf2.sv.limiterSpinMs` | server | float |
| `openbf2.sv.maxPlayerNameLength` | server | int |
| `openbf2.sv.maxPlayersLimit` | server | int |
| `openbf2.sv.netGhostsPerPacket` | server | int |
| `openbf2.sv.netMaxGhosts` | server | int |
| `openbf2.sv.netPacketSize` | server | int |
| `openbf2.sv.netProfile` | server | std::string |
| `openbf2.sv.netScopeBudget` | server | int |
| `openbf2.sv.netUpdateRate` | server | int |
| `openbf2.sv.netViewDistanceMargin` | server | float |
| `openbf2.sv.numPlayersNeededToStartOverride` | server | int |
| `openbf2.sv.realShots` | server | bool |
| `openbf2.sv.realShotsRange` | server | float |
| `openbf2.sv.squadCount` | server | int |
| `openbf2.sv.squadSize` | server | int |
| `openbf2.sv.tickRate` | server | int |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
