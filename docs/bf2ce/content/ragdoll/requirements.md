# Content requirements: ragdoll

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- ragdoll ----`). Example: `openbf2-clientsettings.con.example` here.
- Server commands: `mods/<mod>/settings/openbf2-serversettings.con` (section `// ---- ragdoll ----`), written without `rcon`. Example: `openbf2-serversettings.con.example` here.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (64)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.ragdoll.birthLift` | client | bool |
| `openbf2.ragdoll.birthPose` | client | bool |
| `openbf2.ragdoll.blastOnce` | client | bool |
| `openbf2.ragdoll.contactFriction` | client | bool |
| `openbf2.ragdoll.damping` | client | bool |
| `openbf2.ragdoll.deathKick` | client | bool |
| `openbf2.ragdoll.elbowLimit` | client | bool |
| `openbf2.ragdoll.firstSnap` | client | bool |
| `openbf2.ragdoll.fixes` | client | bool |
| `openbf2.ragdoll.hipLimits` | client | bool |
| `openbf2.ragdoll.hipTight` | client | bool |
| `openbf2.ragdoll.kneeHinge` | client | bool |
| `openbf2.ragdoll.legCalm` | client | bool |
| `openbf2.ragdoll.legFriction` | client | bool |
| `openbf2.ragdoll.legNudge` | client | bool |
| `openbf2.ragdoll.legRoll` | client | bool |
| `openbf2.ragdoll.masses` | client | bool |
| `openbf2.ragdoll.muscle` | client | bool |
| `openbf2.ragdoll.muscleHeadOnly` | client | bool |
| `openbf2.ragdoll.neck` | client | bool |
| `openbf2.ragdoll.ownPose` | client | bool |
| `openbf2.ragdoll.poseFit` | client | bool |
| `openbf2.ragdoll.seatExit` | client | bool |
| `openbf2.ragdoll.settle` | client | bool |
| `openbf2.ragdoll.shoulderLimits` | client | bool |
| `openbf2.ragdoll.sleepFix` | client | bool |
| `openbf2.ragdoll.speedGuard` | client | bool |
| `openbf2.ragdoll.step1` | client | bool |
| `openbf2.ragdoll.step2` | client | bool |
| `openbf2.ragdoll.step3` | client | bool |
| `openbf2.ragdoll.stepCap` | client | bool |
| `openbf2.ragdoll.stepRescale` | client | bool |
| `openbf2.ragdoll.worldGravity` | client | bool |
| `openbf2.sv.ragdoll.birthLift` | server | bool |
| `openbf2.sv.ragdoll.birthPose` | server | bool |
| `openbf2.sv.ragdoll.blastOnce` | server | bool |
| `openbf2.sv.ragdoll.contactFriction` | server | bool |
| `openbf2.sv.ragdoll.damping` | server | bool |
| `openbf2.sv.ragdoll.deathKick` | server | bool |
| `openbf2.sv.ragdoll.elbowLimit` | server | bool |
| `openbf2.sv.ragdoll.fixes` | server | bool |
| `openbf2.sv.ragdoll.hipLimits` | server | bool |
| `openbf2.sv.ragdoll.hipTight` | server | bool |
| `openbf2.sv.ragdoll.kneeHinge` | server | bool |
| `openbf2.sv.ragdoll.legCalm` | server | bool |
| `openbf2.sv.ragdoll.legFriction` | server | bool |
| `openbf2.sv.ragdoll.legNudge` | server | bool |
| `openbf2.sv.ragdoll.legRoll` | server | bool |
| `openbf2.sv.ragdoll.masses` | server | bool |
| `openbf2.sv.ragdoll.muscle` | server | bool |
| `openbf2.sv.ragdoll.muscleHeadOnly` | server | bool |
| `openbf2.sv.ragdoll.neck` | server | bool |
| `openbf2.sv.ragdoll.ownPose` | server | bool |
| `openbf2.sv.ragdoll.poseFit` | server | bool |
| `openbf2.sv.ragdoll.seatExit` | server | bool |
| `openbf2.sv.ragdoll.settle` | server | bool |
| `openbf2.sv.ragdoll.shoulderLimits` | server | bool |
| `openbf2.sv.ragdoll.sleepFix` | server | bool |
| `openbf2.sv.ragdoll.speedGuard` | server | bool |
| `openbf2.sv.ragdoll.step1` | server | bool |
| `openbf2.sv.ragdoll.step2` | server | bool |
| `openbf2.sv.ragdoll.step3` | server | bool |
| `openbf2.sv.ragdoll.stepRescale` | server | bool |
| `openbf2.sv.ragdoll.worldGravity` | server | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
