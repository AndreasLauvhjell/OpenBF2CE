# Content requirements: vehicle-model

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

No extra game file is known for this feature (code only). **(unverified)**

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- vehicle-model ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (20)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.newCar2.brakeTorque` | client | float |
| `openbf2.newCar2.engineBrakeTorque` | client | float |
| `openbf2.newCar2.engineFeedbackMod` | client | float |
| `openbf2.newCar2.frictionMod` | client | float |
| `openbf2.newCar2.frictionTorque` | client | float |
| `openbf2.newCar2.maxRpm` | client | float |
| `openbf2.newCar2.minRpm` | client | float |
| `openbf2.newCar2.slopeTorqueMod` | client | float |
| `openbf2.newCar2.useClutchedTorque` | client | bool |
| `openbf2.newCar2.wheelInertia` | client | float |
| `openbf2.newCar2.wheelLatDriveFrictionMod` | client | float |
| `openbf2.newCar2.wheelLatFrictionMod` | client | float |
| `openbf2.newCar2.wheelLatMinDynamicFriction` | client | float |
| `openbf2.newCar2.wheelLatPeakAt` | client | float |
| `openbf2.newCar2.wheelLatScale` | client | float |
| `openbf2.newCar2.wheelLongDriveFrictionMod` | client | float |
| `openbf2.newCar2.wheelLongFrictionMod` | client | float |
| `openbf2.newCar2.wheelLongMinDynamicFriction` | client | float |
| `openbf2.newCar2.wheelLongPeakAt` | client | float |
| `openbf2.newCar2.wheelLongScale` | client | float |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
