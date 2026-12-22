# Weapon sway (tutorial)

`[CHOSEN, not recovered]` Retail Battlefield 2 has no weapon sway. This feature is inspired by the BF2142 gun
sway; the patterns, the breath meter and the tweak lines are this tree's own.

## What it does

A weapon with a `DefaultSwayComp` makes the local player's aim drift in a pattern while zoomed in. The sway is added to
the mouse look **on the client, before the input is sent**, so the view and the aim drift together and the server sees
ordinary mouse movement. Nothing changes on the server, in the protocol or for bots.

- Patterns: `vertical`, `horizontal`, `figure8`, `random`, `random8` (random figure eights).
- Strength follows the stance: crouch and prone use the weapon's own `deviation.devMod*` ratio, or an overwrite.
- **Hold breath** (the sprint key while zoomed) calms the sway. It is a meter that runs out and refills.
  `sway.holdZoomFactor` zooms in a little while holding (weapon and hands zoom with the picture).
- The sway is always added on top of your own mouse movement (`openbf2.sway.mouseOverrides 1` gives BF2142's rule:
  a larger mouse movement drops the sway).
- Optional sounds `openbf2_holdbreath_begin`, `_during` (loop), `_end`, played only when the mod defines them in
  its game sounds file. No sound files are shipped.

## Quick start

1. Both the server and the client need a build with this branch (the server reads the tweak lines too).
2. Add the block from the **added example file**
   `docs/examples/weapon-sway/Weapons/Handheld/usrif_m4/usrif_m4.sway-example.tweak` to a weapon's `.tweak`
   (text files belong in the server archive of your mod). I added that file; it is not part of retail.
3. Join, zoom in with that weapon. Hold the sprint key to hold your breath.

## Tweak lines (`ObjectTemplate.sway.*`)

| Line | Meaning |
|---|---|
| `pattern` | `vertical`, `horizontal`, `figure8`, `random`, `random8` |
| `amplitudeX`, `amplitudeY` | Size in degrees, standing |
| `period` | Seconds for one cycle |
| `amplitudeXMin`, `amplitudeYMin`, `periodRandom` | `random8` only: each round draws a size between Min and the amplitude, and a time within +-`periodRandom` |
| `angleMin`, `angleMax`, `angleEachLobe` | `random8`: tilt of the eight in degrees |
| `onlyWhenZoomed` | 1 = only while zoomed (0 also works at the hip, e.g. for a mounted gun) |
| `fadeIn` | Seconds to build up after zooming |
| `holdTime`, `holdCooldown`, `holdMinMeter` | Breath meter: seconds a full meter lasts, seconds to refill, meter needed to start (0..1). `holdTime 0` = no hold |
| `holdStrength` | Sway kept while holding (0 = none, 1 = no effect) |
| `holdFadeTime` | Seconds to calm down and to come back |
| `holdZoomFactor`, `holdZoomTime` | Zoom factor while holding (0 = none; use a little under the weapon's own zoom factor), and seconds |
| `poseScaleCrouchOverwrite`, `poseScaleProneOverwrite` | Stance strength; negative = from `devMod` |
| `deployedBipodScale` | Multiplier while a bipod is deployed (needs the bipod branch, see "Better together") |

## Console (client, live)

| Command | Meaning |
|---|---|
| `openbf2.sway.scale 0..10` | Strength of every weapon's sway. 1 = data, 0 = off |
| `openbf2.sway.mouseOverrides 0/1` | 0 (default) = always added; 1 = a larger mouse movement drops it |
| `openbf2.sway.suppression 0/1`, `openbf2.sway.suppressionScale 0..10` | Suppression makes the sway stronger (needs a meter, see below). Factor = `1 + meter x scale` |

## Better together

Each feature works **alone**. A missing partner means "no effect", never an error. Together:

| Combine | Better because | How |
|---|---|---|
| Sway + Bipod | A deployed weapon sways less | Merge the bipod branch, set `sway.deployedBipodScale` per weapon (picked up by `__has_include`, no other glue) |
| Sway + Suppression | Under fire the sway grows (full meter = 2x) | The suppression code calls `world::setSwaySuppressionSource(fn)` once, with a function that returns the local meter 0..1 |
| Sway + Free aim | The weapon sways on screen while the camera stays still | Free aim treats look input that did not come from the mouse as sway; no sway setting needed |
| Sway + PiP scope | Holding breath zooms the lens | Uses `sway.holdZoomFactor` |
| Sway + Recoil based deviation | The hidden spread cone becomes a visible sway | Deviation asks `findVisibleDeviationComp`; sway keeps the final formula |

## Test steps

1. `openbf2.sway.scale` prints 1.
2. Zoom a rifle that has the block: the aim drifts. `openbf2.sway.scale 3`: three times bigger. `openbf2.sway.scale 0`: no sway.
3. Move the mouse slowly while zoomed: sway stays on top. `openbf2.sway.mouseOverrides 1`: it nearly vanishes while you move.
4. Hold the sprint key while zoomed: the sway calms, the picture zooms a little (with `holdZoomFactor`), the meter runs out after `holdTime`.
5. Crouch and lie down: the sway gets smaller.

Not built or tested by the author on this base.
