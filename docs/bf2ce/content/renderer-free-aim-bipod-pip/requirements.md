# Content requirements: renderer-free-aim-bipod-pip

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

Bipod: see `../bipod/`. PiP scope: the scope lens needs the filter shader shipped in the build; a scope model with a lens material. Free aim: no file.

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- renderer-free-aim-bipod-pip ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (62)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.renderer.forceLodOvergrowth` | client | int |
| `openbf2.renderer.forceLodStatics` | client | int |
| `openbf2.renderer.freeAim` | client | int |
| `openbf2.renderer.freeAimAds` | client | int |
| `openbf2.renderer.freeAimAdsMinFov` | client | float |
| `openbf2.renderer.freeAimAdsPitch` | client | float |
| `openbf2.renderer.freeAimAdsRecoilLimit` | client | float |
| `openbf2.renderer.freeAimAdsRecoilOnWeapon` | client | float |
| `openbf2.renderer.freeAimAdsShare` | client | float |
| `openbf2.renderer.freeAimAdsSwayOnWeapon` | client | float |
| `openbf2.renderer.freeAimAdsYaw` | client | float |
| `openbf2.renderer.freeAimAdsZoomTime` | client | float |
| `openbf2.renderer.freeAimBipod` | client | int |
| `openbf2.renderer.freeAimCameraShare` | client | float |
| `openbf2.renderer.freeAimPitchLimit` | client | float |
| `openbf2.renderer.freeAimRecoilCounter` | client | float |
| `openbf2.renderer.freeAimRecoilOnWeapon` | client | float |
| `openbf2.renderer.freeAimShape` | client | int |
| `openbf2.renderer.freeAimSprintCenter` | client | int |
| `openbf2.renderer.freeAimSprintTime` | client | float |
| `openbf2.renderer.freeAimSwayOnWeapon` | client | float |
| `openbf2.renderer.freeAimYawLimit` | client | float |
| `openbf2.renderer.freeAimZoomTime` | client | float |
| `openbf2.renderer.pipScope` | client | bool |
| `openbf2.renderer.pipScopeCheapMain` | client | bool |
| `openbf2.renderer.pipScopeCheapMainDetail` | client | float |
| `openbf2.renderer.pipScopeCheapMainGrass` | client | bool |
| `openbf2.renderer.pipScopeContrast` | client | float |
| `openbf2.renderer.pipScopeDusk` | client | float |
| `openbf2.renderer.pipScopeFollowAim` | client | bool |
| `openbf2.renderer.pipScopeFollowDistance` | client | float |
| `openbf2.renderer.pipScopeFollowModel` | client | int |
| `openbf2.renderer.pipScopeFringe` | client | float |
| `openbf2.renderer.pipScopeHaze` | client | float |
| `openbf2.renderer.pipScopeHoldBreathZoom` | client | int |
| `openbf2.renderer.pipScopeInterval` | client | int |
| `openbf2.renderer.pipScopeLensPreset` | client | int |
| `openbf2.renderer.pipScopeLensRadius` | client | float |
| `openbf2.renderer.pipScopeLog` | client | bool |
| `openbf2.renderer.pipScopeMainFov` | client | float |
| `openbf2.renderer.pipScopeMainInterval` | client | int |
| `openbf2.renderer.pipScopeMaxSize` | client | int |
| `openbf2.renderer.pipScopeOuterBlur` | client | float |
| `openbf2.renderer.pipScopeOuterBlurSize` | client | int |
| `openbf2.renderer.pipScopeOuterDark` | client | float |
| `openbf2.renderer.pipScopeOverWeapon` | client | bool |
| `openbf2.renderer.pipScopeRadius` | client | float |
| `openbf2.renderer.pipScopeSaturation` | client | float |
| `openbf2.renderer.pipScopeShadow` | client | bool |
| `openbf2.renderer.pipScopeShadowHardness` | client | float |
| `openbf2.renderer.pipScopeShadowSize` | client | float |
| `openbf2.renderer.pipScopeShadowStrength` | client | float |
| `openbf2.renderer.pipScopeShadowSway` | client | float |
| `openbf2.renderer.pipScopeShadowWalk` | client | float |
| `openbf2.renderer.pipScopeSuppression` | client | float |
| `openbf2.renderer.pipScopeTags` | client | int |
| `openbf2.renderer.pipScopeTint` | client | std::string |
| `openbf2.renderer.pipScopeTransmission` | client | float |
| `openbf2.renderer.pipScopeTreeDetail` | client | int |
| `openbf2.renderer.pipScopeVignette` | client | float |
| `openbf2.renderer.pipScopeWeapons` | client | std::string |
| `openbf2.renderer.pipScopeZoomFov` | client | float |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
