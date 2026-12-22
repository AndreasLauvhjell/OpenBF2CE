# Content requirements: hud

> **BUILT (x86 server + client, 2026-12-22), NOT PLAY-TESTED.** The example files in this folder are **examples only**. Every line is commented out; remove the leading `//` to use one.

## Files and mod content

Name tag icons `Menu/Nametag/Objects2.dds` (squad 7-9 leader icons); chat fonts `_8` and `_16` (`openbf2_chatfont16_client.zip`); minimap bake needs no file (it bakes at level load).

## Where the settings go

- Client commands: `mods/<mod>/settings/openbf2-clientsettings.con` (section `// ---- hud ----`). Example: `openbf2-clientsettings.con.example` here.
- No server commands.
- Values typed in the console last only until the file runs again (client: next level load). The loader is `base/rf/feature/client-settings-file`; a build without it does not save values between starts.

## Commands (82)

| Command | Side | Type |
| --- | --- | --- |
| `openbf2.3dMapIcon` | client | int |
| `openbf2.hud.3d.flag.distanceCenter` | client | bool |
| `openbf2.hud.3d.flag.distanceFontSize` | client | float |
| `openbf2.hud.3d.flag.heightFix` | client | bool |
| `openbf2.hud.3d.flag.scale` | client | float |
| `openbf2.hud.3d.iconFollowHud` | client | bool |
| `openbf2.hud.3d.iconScale` | client | float |
| `openbf2.hud.3d.miscicons.kitScale` | client | float |
| `openbf2.hud.3d.miscicons.markerScale` | client | float |
| `openbf2.hud.3d.nametag.commanderFlashBlue` | client | bool |
| `openbf2.hud.3d.nametag.commanderYellow` | client | bool |
| `openbf2.hud.3d.nametag.extraSquadIcons` | client | bool |
| `openbf2.hud.3d.nametag.fontSize` | client | int |
| `openbf2.hud.3d.nametag.heightOffset` | client | float |
| `openbf2.hud.3d.nametag.laneDwell` | client | float |
| `openbf2.hud.3d.nametag.laneHold` | client | float |
| `openbf2.hud.3d.nametag.laneMargin` | client | float |
| `openbf2.hud.3d.nametag.lanes` | client | int |
| `openbf2.hud.3d.nametag.laneScaleFar` | client | float |
| `openbf2.hud.3d.nametag.laneScaleMid` | client | float |
| `openbf2.hud.3d.nametag.laneScaleNear` | client | float |
| `openbf2.hud.3d.nametag.laneStep` | client | float |
| `openbf2.hud.3d.nametag.rankIconSize` | client | float |
| `openbf2.hud.3d.nametag.rankIconSquadColor` | client | bool |
| `openbf2.hud.3d.nametag.sdf` | client | bool |
| `openbf2.hud.3d.nametag.sdfFont` | client | std::string |
| `openbf2.hud.3d.nametag.textScale` | client | float |
| `openbf2.hud.atlasInset` | client | int |
| `openbf2.hud.chat.commanderOnlyYellow` | client | bool |
| `openbf2.hud.chatFontFiles` | client | std::string |
| `openbf2.hud.chatFontSize` | client | int |
| `openbf2.hud.chatWidth` | client | int |
| `openbf2.hud.font.fill1440` | client | float |
| `openbf2.hud.font.fill4k` | client | float |
| `openbf2.hud.font.outline1440` | client | float |
| `openbf2.hud.font.outline4k` | client | float |
| `openbf2.hud.freeAimCrosshair` | client | int |
| `openbf2.hud.freeAimHideSights` | client | int |
| `openbf2.hud.freeAimHitIndicator` | client | int |
| `openbf2.hud.freeAimRose` | client | int |
| `openbf2.hud.halfPixel` | client | int |
| `openbf2.hud.killfeed.artillerydistance` | client | bool |
| `openbf2.hud.killfeed.destroyedvehicle.show` | client | bool |
| `openbf2.hud.killfeed.distance.maxrange.headshot` | client | int |
| `openbf2.hud.killfeed.distance.maxrange.longkill` | client | int |
| `openbf2.hud.killfeed.distance.maxrange.vehicle` | client | int |
| `openbf2.hud.killfeed.distance.minrange.headshot` | client | int |
| `openbf2.hud.killfeed.distance.minrange.longkill` | client | int |
| `openbf2.hud.killfeed.distance.minrange.vehicle` | client | int |
| `openbf2.hud.killfeed.distance.show` | client | bool |
| `openbf2.hud.killfeed.enemycommandercolor` | client | bool |
| `openbf2.hud.killfeed.groupkills` | client | bool |
| `openbf2.hud.killfeed.groupkills.maxnames` | client | int |
| `openbf2.hud.killfeed.headshot.nohelmet` | client | command |
| `openbf2.hud.killfeed.headshot.show` | client | bool |
| `openbf2.hud.killfeed.headshot.soundlog` | client | bool |
| `openbf2.hud.killfeed.headshot.soundvolume` | client | int |
| `openbf2.hud.killfeed.icon.destroyedvehicle` | client | std::string |
| `openbf2.hud.killfeed.icon.headshot` | client | std::string |
| `openbf2.hud.killfeed.icon.ricochet` | client | std::string |
| `openbf2.hud.killfeed.icon.vehicleexplosion` | client | std::string |
| `openbf2.hud.killfeed.icon.wallbang` | client | std::string |
| `openbf2.hud.killfeed.reloadlexicon` | client | command |
| `openbf2.hud.killfeed.ricochet.show` | client | bool |
| `openbf2.hud.killfeed.testlines` | client | command |
| `openbf2.hud.killfeed.vehicleexplosion.show` | client | bool |
| `openbf2.hud.killfeed.wallbang.show` | client | bool |
| `openbf2.hud.killfeed.youdestroyedvehicle.show` | client | bool |
| `openbf2.hud.killfeedIcons` | client | int |
| `openbf2.hud.map.newPlayerBlink` | client | bool |
| `openbf2.hud.maskAspect` | client | float |
| `openbf2.hud.minimapAmmoMarkSpareBit` | client | bool |
| `openbf2.hud.minimapBake` | client | int |
| `openbf2.hud.minimapBake.cache` | client | int |
| `openbf2.hud.minimapBake.height` | client | int |
| `openbf2.hud.minimapBake.log` | client | int |
| `openbf2.hud.minimapBake.rebake` | client | int |
| `openbf2.hud.minimapBake.size` | client | int |
| `openbf2.hud.pointer.perFrame` | client | bool |
| `openbf2.hud.pointer.screenPixels` | client | bool |
| `openbf2.hud.pointer.speed` | client | float |
| `openbf2.hud.squad.vehicleIcon` | client | bool |

Defaults and meaning: [console reference](../../experimental-console-reference.md) (type and source file) and the source file named there. A default not written in a feature page is **unverified**.

## Test logs

Logs of this feature (if any) need `BF2_LOG_ALL=1` or `openbf2.debug.log 1` plus the feature variable; see [logging](../logging/requirements.md).
