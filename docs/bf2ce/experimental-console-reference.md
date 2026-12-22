# BF2CE experimental: console command reference

> **Status: NOT built and NOT tested.** This list is generated from the source of branch `all/bf2ce-experimental`
> (every `BF2_CONSOLE_*` and `OPENBF2_CONSOLE_*` registration under `Code/BF2`). It gives the **name**, the **value type** and the **source file**.
> It does not give default values. Defaults are in the page of each feature and in the source file named in the last column;
> a default that is not written in a page is **unverified**.

All commands belong to the console object `openbf2`: type `openbf2.<name> <value>` in the client console, or on the server `rcon openbf2.sv.<name> <value>`
(after `rcon login <admin password>`). A command without a value prints the current value. Names starting with `sv.` run on the server.
A `bool` takes `0` or `1`, an `int` a whole number, a `float` a decimal number with a dot, a `std::string` text.

Total: 571 commands.


## client/both: 3dMapIcon (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.3dMapIcon` | int | ModuleWorldObjTemplGame.cpp |

## client/both: anim (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.anim.proneTransitionFix` | bool | OpenBF2AnimConsole.cpp |

## client/both: antenna (6)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.antenna.accelerationFactor` | float | ModuleWorldObjTemplGame.cpp |
| `openbf2.antenna.damping` | float | ModuleWorldObjTemplGame.cpp |
| `openbf2.antenna.maxSwayAngle` | Vec2 | ModuleWorldObjTemplGame.cpp |
| `openbf2.antenna.skeleton` | std::string | ModuleWorldObjTemplGame.cpp |
| `openbf2.antenna.speedFactor` | float | ModuleWorldObjTemplGame.cpp |
| `openbf2.antenna.stiffness` | float | ModuleWorldObjTemplGame.cpp |

## client/both: audio (6)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.audio.directChannels` | bool | OpenBF2Console.cpp |
| `openbf2.audio.newStyleAudio` | bool | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.audio.ownRequestCleanVoice` | bool | OpenBF2Console.cpp |
| `openbf2.audio.ownSpotCleanVoice` | bool | OpenBF2Console.cpp |
| `openbf2.audio.radioVolume` | int | OpenBF2Console.cpp |
| `openbf2.audio.transformationRelativeRoot` | bool | ModuleWorldObjTemplVehicle.cpp |

## client/both: callout (5)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.callout.packOnlyWhenEmpty` | bool | OpenBF2Console.cpp |
| `openbf2.callout.recharging` | bool | OpenBF2Console.cpp |
| `openbf2.callout.reload` | bool | OpenBF2Console.cpp |
| `openbf2.callout.reloadLaunchers` | bool | OpenBF2Console.cpp |
| `openbf2.callout.reloadMinInterval` | int | OpenBF2Console.cpp |

## client/both: console (17)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.console.alias` | command | OpenBF2Console.cpp |
| `openbf2.console.blueHelp` | bool | OpenBF2Console.cpp |
| `openbf2.console.chat` | bool | OpenBF2Console.cpp |
| `openbf2.console.clear` | command | OpenBF2Console.cpp |
| `openbf2.console.didYouMean` | bool | OpenBF2Console.cpp |
| `openbf2.console.dump` | command | OpenBF2Console.cpp |
| `openbf2.console.events` | bool | OpenBF2Console.cpp |
| `openbf2.console.help` | command | OpenBF2Console.cpp |
| `openbf2.console.kills` | bool | OpenBF2Console.cpp |
| `openbf2.console.list` | command | OpenBF2Console.cpp |
| `openbf2.console.log` | command | OpenBF2Console.cpp |
| `openbf2.console.mute` | bool | OpenBF2Console.cpp |
| `openbf2.console.personal` | bool | OpenBF2Console.cpp |
| `openbf2.console.radio` | bool | OpenBF2Console.cpp |
| `openbf2.console.rowColours` | bool | OpenBF2Console.cpp |
| `openbf2.console.TABfirststructonly` | bool | OpenBF2Console.cpp |
| `openbf2.console.unalias` | command | OpenBF2Console.cpp |

## client/both: controls (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.controls.crouchToggle` | bool | OpenBF2CrouchToggleConsole.cpp |

## client/both: debug (4)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.debug.log` | bool | OpenBF2Console.cpp |
| `openbf2.debug.perfData` | bool | OpenBF2Console.cpp |
| `openbf2.debug.perfLog` | bool | OpenBF2Console.cpp |
| `openbf2.debug.stats.frame.sevent` | bool | OpenBF2Console.cpp |

## client/both: drop (27)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.drop.bipodStand` | int | Particle.cpp |
| `openbf2.drop.bipodWeapons` | std::string | Particle.cpp |
| `openbf2.drop.fullCollision` | int | Particle.cpp |
| `openbf2.drop.hatFloatHeight` | float | Particle.cpp |
| `openbf2.drop.headwearOnDeath` | int | Particle.cpp |
| `openbf2.drop.headwearRest` | int | Particle.cpp |
| `openbf2.drop.headwearSpin` | float | Particle.cpp |
| `openbf2.drop.headwearSpinMax` | float | Particle.cpp |
| `openbf2.drop.headwearSpinYaw` | float | Particle.cpp |
| `openbf2.drop.kitGhost` | int | Particle.cpp |
| `openbf2.drop.objectRest` | int | Particle.cpp |
| `openbf2.drop.objectRestMove` | float | Particle.cpp |
| `openbf2.drop.objectRestSeconds` | float | Particle.cpp |
| `openbf2.drop.parachuteHeadwearDropOnDeath` | int | Particle.cpp |
| `openbf2.drop.parachuteWeaponDropOnDeath` | int | Particle.cpp |
| `openbf2.drop.removeHeadwearOnKitTake` | int | Particle.cpp |
| `openbf2.drop.removeOnKitTake` | int | Particle.cpp |
| `openbf2.drop.restBlendByAngle` | int | Particle.cpp |
| `openbf2.drop.restBlendSeconds` | float | Particle.cpp |
| `openbf2.drop.restFlat` | int | Particle.cpp |
| `openbf2.drop.settleDamping` | int | Particle.cpp |
| `openbf2.drop.settleSlideDamping` | float | Particle.cpp |
| `openbf2.drop.settleSpinDamping` | float | Particle.cpp |
| `openbf2.drop.sleepMaxTurn` | float | Particle.cpp |
| `openbf2.drop.weaponOnDeath` | int | Particle.cpp |
| `openbf2.drop.weaponRest` | int | Particle.cpp |
| `openbf2.drop.weaponTime` | float | Particle.cpp |

## client/both: effects (43)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.effects.bloodSync` | int | OpenBF2Console.cpp |
| `openbf2.effects.groundblood` | int | GroundBlood.cpp |
| `openbf2.effects.groundblood.head.reachScale` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.head.sizeScale` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.lifetime` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look0.color` | Vec3 | GroundBlood.cpp |
| `openbf2.effects.groundblood.look0.maxHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look0.minHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look0.texture` | std::string | GroundBlood.cpp |
| `openbf2.effects.groundblood.look1.color` | Vec3 | GroundBlood.cpp |
| `openbf2.effects.groundblood.look1.maxHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look1.minHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look1.texture` | std::string | GroundBlood.cpp |
| `openbf2.effects.groundblood.look2.color` | Vec3 | GroundBlood.cpp |
| `openbf2.effects.groundblood.look2.maxHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look2.minHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.look2.texture` | std::string | GroundBlood.cpp |
| `openbf2.effects.groundblood.maxHalfSize` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.maxPoolDecals` | int | GroundBlood.cpp |
| `openbf2.effects.groundblood.maxStains` | int | GroundBlood.cpp |
| `openbf2.effects.groundblood.pool.decals` | int | GroundBlood.cpp |
| `openbf2.effects.groundblood.pool.interval` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.pool.restDistance` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.pool.restSeconds` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.pool.spread` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.dropHeight` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.jitter` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.reachMax` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.reachMin` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.spacing` | float | GroundBlood.cpp |
| `openbf2.effects.groundblood.stain.spacingSeconds` | float | GroundBlood.cpp |
| `openbf2.effects.redblood` | bool | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.bodyColorEnd` | Vec3 | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.bodyColorStart` | Vec3 | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.extraBodyTemplates` | std::string | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.extraHeadTemplates` | std::string | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.headColorEnd` | Vec3 | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.headColorStart` | Vec3 | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.knifeVest` | bool | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.knifeVest.attacker` | std::string | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.knifeVest.effect` | std::string | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.knifeVest.slot` | int | RedBloodHitEffects.cpp |
| `openbf2.effects.redblood.knifeVest.target` | std::string | RedBloodHitEffects.cpp |

## client/both: flyBy (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.flyBy.fromHead` | bool | OpenBF2FlyByConsole.cpp |

## client/both: game (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.game.frameCapMin` | int | OpenBF2Console.cpp |

## client/both: geometry (4)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.geometry.dropGeom` | int | ModuleWorldObjTemplGame.cpp |
| `openbf2.geometry.GenerateLightmapForThisInstance` | bool | ObjectGeometryConsole.cpp |
| `openbf2.geometry.kit` | int | ModuleWorldObjTemplGame.cpp |
| `openbf2.geometry.subGeometry` | int | ObjectGeometryConsole.cpp |

## client/both: hud (81)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.hud.3d.flag.distanceCenter` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.flag.distanceFontSize` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.flag.heightFix` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.flag.scale` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.iconFollowHud` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.iconScale` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.miscicons.kitScale` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.miscicons.markerScale` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.commanderFlashBlue` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.commanderYellow` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.extraSquadIcons` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.fontSize` | int | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.heightOffset` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneDwell` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneHold` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneMargin` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.lanes` | int | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneScaleFar` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneScaleMid` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneScaleNear` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.laneStep` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.rankIconSize` | float | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.rankIconSquadColor` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.sdf` | bool | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.sdfFont` | std::string | NametagManagerConsole.cpp |
| `openbf2.hud.3d.nametag.textScale` | float | NametagManagerConsole.cpp |
| `openbf2.hud.atlasInset` | int | RendererConsole.cpp |
| `openbf2.hud.chat.commanderOnlyYellow` | bool | OpenBF2HudExtrasConsole.cpp |
| `openbf2.hud.chatFontFiles` | std::string | OpenBF2ChatFontConsole.cpp |
| `openbf2.hud.chatFontSize` | int | OpenBF2ChatFontConsole.cpp |
| `openbf2.hud.chatWidth` | int | Module.cpp |
| `openbf2.hud.font.fill1440` | float | RendererConsole.cpp |
| `openbf2.hud.font.fill4k` | float | RendererConsole.cpp |
| `openbf2.hud.font.outline1440` | float | RendererConsole.cpp |
| `openbf2.hud.font.outline4k` | float | RendererConsole.cpp |
| `openbf2.hud.freeAimCrosshair` | int | Module.cpp |
| `openbf2.hud.freeAimHideSights` | int | Module.cpp |
| `openbf2.hud.freeAimHitIndicator` | int | Module.cpp |
| `openbf2.hud.freeAimRose` | int | Module.cpp |
| `openbf2.hud.halfPixel` | int | RendererConsole.cpp |
| `openbf2.hud.killfeed.artillerydistance` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.destroyedvehicle.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.maxrange.headshot` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.maxrange.longkill` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.maxrange.vehicle` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.minrange.headshot` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.minrange.longkill` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.minrange.vehicle` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.distance.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.enemycommandercolor` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.groupkills` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.groupkills.maxnames` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.headshot.nohelmet` | command | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.headshot.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.headshot.soundlog` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.headshot.soundvolume` | int | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.icon.destroyedvehicle` | std::string | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.icon.headshot` | std::string | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.icon.ricochet` | std::string | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.icon.vehicleexplosion` | std::string | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.icon.wallbang` | std::string | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.reloadlexicon` | command | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.ricochet.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.testlines` | command | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.vehicleexplosion.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.wallbang.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeed.youdestroyedvehicle.show` | bool | OpenBF2Console.cpp |
| `openbf2.hud.killfeedIcons` | int | OpenBF2Console.cpp |
| `openbf2.hud.map.newPlayerBlink` | bool | OpenBF2HudExtrasConsole.cpp |
| `openbf2.hud.maskAspect` | float | RendererConsole.cpp |
| `openbf2.hud.minimapAmmoMarkSpareBit` | bool | GameConsole.cpp |
| `openbf2.hud.minimapBake` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.minimapBake.cache` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.minimapBake.height` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.minimapBake.log` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.minimapBake.rebake` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.minimapBake.size` | int | OpenBF2MinimapBakeConsole.cpp |
| `openbf2.hud.pointer.perFrame` | bool | OpenBF2PointerConsole.cpp |
| `openbf2.hud.pointer.screenPixels` | bool | OpenBF2PointerConsole.cpp |
| `openbf2.hud.pointer.speed` | float | OpenBF2PointerConsole.cpp |
| `openbf2.hud.squad.vehicleIcon` | bool | OpenBF2HudExtrasConsole.cpp |

## client/both: input (2)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.input.rawMouse` | bool | OpenBF2Console.cpp |
| `openbf2.input.spreadMouseTicks` | bool | OpenBF2Console.cpp |

## client/both: newCar2 (20)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.newCar2.brakeTorque` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.engineBrakeTorque` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.engineFeedbackMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.frictionMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.frictionTorque` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.maxRpm` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.minRpm` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.slopeTorqueMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.useClutchedTorque` | bool | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelInertia` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLatDriveFrictionMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLatFrictionMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLatMinDynamicFriction` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLatPeakAt` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLatScale` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLongDriveFrictionMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLongFrictionMod` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLongMinDynamicFriction` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLongPeakAt` | float | ModuleWorldObjTemplVehicle.cpp |
| `openbf2.newCar2.wheelLongScale` | float | ModuleWorldObjTemplVehicle.cpp |

## client/both: perf (21)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.perf.cache.boxcorners` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.constants` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.cullcorners` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.cullstill` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.hudflush` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.hudtext` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.labelmove` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.labelquads` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.lookups` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.maplabels` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.markerlabels` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.markerrays` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.nametags` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.nolights` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.pointatlas` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.preload` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.queuegroup` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.roadinverse` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.shaderbits` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.textnodes` | bool | OpenBF2Console.cpp |
| `openbf2.perf.cache.vegshadow` | bool | OpenBF2Console.cpp |

## client/both: physics (3)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.physics.restGravityComp` | bool | OpenBF2RestContactConsole.cpp |
| `openbf2.physics.restGravityCompSize` | float | OpenBF2RestContactConsole.cpp |
| `openbf2.physics.vehicleDistanceScale` | float | OpenBF2PhysicsConsole.cpp |

## client/both: pose (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.pose.blockFireWhileGoingProne` | bool | OpenBF2PoseCameraConsole.cpp |

## client/both: ragdoll (33)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.ragdoll.birthLift` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.birthPose` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.blastOnce` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.contactFriction` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.damping` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.deathKick` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.elbowLimit` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.firstSnap` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.fixes` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.hipLimits` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.hipTight` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.kneeHinge` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.legCalm` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.legFriction` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.legNudge` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.legRoll` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.masses` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.muscle` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.muscleHeadOnly` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.neck` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.ownPose` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.poseFit` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.seatExit` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.settle` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.shoulderLimits` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.sleepFix` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.speedGuard` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.step1` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.step2` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.step3` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.stepCap` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.stepRescale` | bool | OpenBF2Console.cpp |
| `openbf2.ragdoll.worldGravity` | bool | OpenBF2Console.cpp |

## client/both: rawMouse (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.rawMouse` | bool | OpenBF2Console.cpp |

## client/both: renderer (62)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.renderer.forceLodOvergrowth` | int | OverGrowthConsole.cpp |
| `openbf2.renderer.forceLodStatics` | int | StaticMeshRendererConsole.cpp |
| `openbf2.renderer.freeAim` | int | Module.cpp |
| `openbf2.renderer.freeAimAds` | int | Module.cpp |
| `openbf2.renderer.freeAimAdsMinFov` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsPitch` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsRecoilLimit` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsRecoilOnWeapon` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsShare` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsSwayOnWeapon` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsYaw` | float | Module.cpp |
| `openbf2.renderer.freeAimAdsZoomTime` | float | Module.cpp |
| `openbf2.renderer.freeAimBipod` | int | Module.cpp |
| `openbf2.renderer.freeAimCameraShare` | float | Module.cpp |
| `openbf2.renderer.freeAimPitchLimit` | float | Module.cpp |
| `openbf2.renderer.freeAimRecoilCounter` | float | Module.cpp |
| `openbf2.renderer.freeAimRecoilOnWeapon` | float | Module.cpp |
| `openbf2.renderer.freeAimShape` | int | Module.cpp |
| `openbf2.renderer.freeAimSprintCenter` | int | Module.cpp |
| `openbf2.renderer.freeAimSprintTime` | float | Module.cpp |
| `openbf2.renderer.freeAimSwayOnWeapon` | float | Module.cpp |
| `openbf2.renderer.freeAimYawLimit` | float | Module.cpp |
| `openbf2.renderer.freeAimZoomTime` | float | Module.cpp |
| `openbf2.renderer.pipScope` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeCheapMain` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeCheapMainDetail` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeCheapMainGrass` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeContrast` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeDusk` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeFollowAim` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeFollowDistance` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeFollowModel` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeFringe` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeHaze` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeHoldBreathZoom` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeInterval` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeLensPreset` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeLensRadius` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeLog` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeMainFov` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeMainInterval` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeMaxSize` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeOuterBlur` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeOuterBlurSize` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeOuterDark` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeOverWeapon` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeRadius` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeSaturation` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeShadow` | bool | PipScope.cpp |
| `openbf2.renderer.pipScopeShadowHardness` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeShadowSize` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeShadowStrength` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeShadowSway` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeShadowWalk` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeSuppression` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeTags` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeTint` | std::string | PipScope.cpp |
| `openbf2.renderer.pipScopeTransmission` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeTreeDetail` | int | PipScope.cpp |
| `openbf2.renderer.pipScopeVignette` | float | PipScope.cpp |
| `openbf2.renderer.pipScopeWeapons` | std::string | PipScope.cpp |
| `openbf2.renderer.pipScopeZoomFov` | float | PipScope.cpp |

## client/both: replay (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.replay.skipUnnetworked` | bool | OpenBF2Console.cpp |

## client/both: shadows (8)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.shadows.cropMode` | int | LightManagerConsole.cpp |
| `openbf2.shadows.distance` | float | LightManagerConsole.cpp |
| `openbf2.shadows.mapSize` | int | LightManagerConsole.cpp |
| `openbf2.shadows.minCropSize` | float | LightManagerConsole.cpp |
| `openbf2.shadows.nearCropRadius` | float | LightManagerConsole.cpp |
| `openbf2.shadows.ownSoldier` | bool | SoldierShadowProxy.cpp |
| `openbf2.shadows.ownVehicle` | bool | LightManagerConsole.cpp |
| `openbf2.shadows.softness` | float | LightManagerConsole.cpp |

## client/both: spot (4)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.spot.grenade` | bool | OpenBF2Console.cpp |
| `openbf2.spot.grenadeLaunchers` | bool | OpenBF2Console.cpp |
| `openbf2.spot.grenadeRange` | int | OpenBF2Console.cpp |
| `openbf2.spot.ownGrenade` | bool | OpenBF2Console.cpp |

## client/both: stats (11)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.stats.audio` | bool | OpenBF2Console.cpp |
| `openbf2.stats.audio.log` | bool | OpenBF2Console.cpp |
| `openbf2.stats.fireRate` | bool | OpenBF2FireRateConsole.cpp |
| `openbf2.stats.fireRate.log` | bool | OpenBF2Console.cpp |
| `openbf2.stats.frame` | bool | OpenBF2Console.cpp |
| `openbf2.stats.frame.log` | bool | OpenBF2Console.cpp |
| `openbf2.stats.net` | bool | OpenBF2Console.cpp |
| `openbf2.stats.net.log` | bool | OpenBF2Console.cpp |
| `openbf2.stats.perf` | bool | OpenBF2Console.cpp |
| `openbf2.stats.perf.log` | bool | OpenBF2Console.cpp |
| `openbf2.stats.showall` | bool | OpenBF2Console.cpp |

## client/both: suppression (8)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.suppression.debugRing` | bool | RendererConsole.cpp |
| `openbf2.suppression.effectScale` | float | OpenBF2Console.cpp |
| `openbf2.suppression.sound` | std::string | OpenBF2Console.cpp |
| `openbf2.suppression.tunnel` | bool | RendererConsole.cpp |
| `openbf2.suppression.tunnelDark` | float | RendererConsole.cpp |
| `openbf2.suppression.tunnelInner` | float | RendererConsole.cpp |
| `openbf2.suppression.tunnelOuter` | float | RendererConsole.cpp |
| `openbf2.suppression.tunnelSoft` | float | RendererConsole.cpp |

## client/both: sway (4)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sway.mouseOverrides` | bool | ModuleWorldObjTemplGame.cpp |
| `openbf2.sway.scale` | float | ModuleWorldObjTemplGame.cpp |
| `openbf2.sway.suppression` | bool | ModuleWorldObjTemplGame.cpp |
| `openbf2.sway.suppressionScale` | float | ModuleWorldObjTemplGame.cpp |

## client/both: weapon (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.weapon.preset` | std::string | Module.cpp |

## client/both: zoom (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.zoom.safeSpring` | bool | OpenBF2AnimConsole.cpp |

## server: sv (35)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.adminFreecam` | std::string | OpenBF2Console.cpp |
| `openbf2.sv.admins` | std::string | OpenBF2Console.cpp |
| `openbf2.sv.adminThirdPerson` | std::string | OpenBF2Console.cpp |
| `openbf2.sv.aiSpawnWithoutHuman` | bool | OpenBF2Console.cpp |
| `openbf2.sv.botInputIndex` | bool | NetTuning.cpp |
| `openbf2.sv.covertreloadshout` | bool | OpenBF2Console.cpp |
| `openbf2.sv.covertreloadshoutfriendlyradius` | int | OpenBF2Console.cpp |
| `openbf2.sv.covertreloadshoutminfriendlies` | int | OpenBF2Console.cpp |
| `openbf2.sv.explosionLatencyCompSoldiers` | bool | NetTuning.cpp |
| `openbf2.sv.fineMouse` | bool | OpenBF2Channel.cpp |
| `openbf2.sv.highResTimer` | bool | NetTuning.cpp |
| `openbf2.sv.hitConfirmDetails` | bool | NetTuning.cpp |
| `openbf2.sv.hitDetailsToOthers` | bool | NetTuning.cpp |
| `openbf2.sv.interpMin` | int | NetTuning.cpp |
| `openbf2.sv.latencyCompExtra` | float | NetTuning.cpp |
| `openbf2.sv.latencyCompExtraBase` | float | NetTuning.cpp |
| `openbf2.sv.latencyCompExtraPerTick` | float | NetTuning.cpp |
| `openbf2.sv.latencyCompMax` | float | NetTuning.cpp |
| `openbf2.sv.latencyCompPingFactor` | float | NetTuning.cpp |
| `openbf2.sv.limiterSpinMs` | float | NetTuning.cpp |
| `openbf2.sv.maxPlayerNameLength` | int | OpenBF2Console.cpp |
| `openbf2.sv.maxPlayersLimit` | int | OpenBF2Console.cpp |
| `openbf2.sv.netGhostsPerPacket` | int | NetTuning.cpp |
| `openbf2.sv.netMaxGhosts` | int | NetTuning.cpp |
| `openbf2.sv.netPacketSize` | int | NetTuning.cpp |
| `openbf2.sv.netProfile` | std::string | NetTuning.cpp |
| `openbf2.sv.netScopeBudget` | int | NetTuning.cpp |
| `openbf2.sv.netUpdateRate` | int | NetTuning.cpp |
| `openbf2.sv.netViewDistanceMargin` | float | NetTuning.cpp |
| `openbf2.sv.numPlayersNeededToStartOverride` | int | OpenBF2Console.cpp |
| `openbf2.sv.realShots` | bool | NetTuning.cpp |
| `openbf2.sv.realShotsRange` | float | NetTuning.cpp |
| `openbf2.sv.squadCount` | int | OpenBF2Console.cpp |
| `openbf2.sv.squadSize` | int | OpenBF2Console.cpp |
| `openbf2.sv.tickRate` | int | NetTuning.cpp |

## server: ai (67)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.ai.allowNsfwBots` | bool | OpenBF2BotConsole.cpp |
| `openbf2.sv.ai.bot.ladderTest` | int | OpenBF2LadderConsole.cpp |
| `openbf2.sv.ai.bot.ladderTestHold` | float | OpenBF2LadderConsole.cpp |
| `openbf2.sv.ai.bot.ladderTestKit` | int | OpenBF2LadderConsole.cpp |
| `openbf2.sv.ai.bot.lookLog` | float | OpenBF2BotLookLogConsole.cpp |
| `openbf2.sv.ai.bot.lookLog.t1` | float | OpenBF2BotLookLogConsole.cpp |
| `openbf2.sv.ai.bot.lookLog.t2` | float | OpenBF2BotLookLogConsole.cpp |
| `openbf2.sv.ai.bot.navLog` | float | OpenBF2BotNavLogConsole.cpp |
| `openbf2.sv.ai.bot.navLog.t1` | float | OpenBF2BotNavLogConsole.cpp |
| `openbf2.sv.ai.bot.navLog.t2` | float | OpenBF2BotNavLogConsole.cpp |
| `openbf2.sv.ai.bot.planLockRelease` | float | OpenBF2BotPlanLockConsole.cpp |
| `openbf2.sv.ai.bot.reenterDelay` | float | OpenBF2BotReenterConsole.cpp |
| `openbf2.sv.ai.bot.reloadShoutMinInterval` | int | OpenBF2Console.cpp |
| `openbf2.sv.ai.bot.rocketSteerStop` | float | OpenBF2BotRocketSteerConsole.cpp |
| `openbf2.sv.ai.bot.spinLog` | float | OpenBF2BotSpinLogConsole.cpp |
| `openbf2.sv.ai.bot.spinLog.t1` | float | OpenBF2BotSpinLogConsole.cpp |
| `openbf2.sv.ai.bot.spinLog.t2` | float | OpenBF2BotSpinLogConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimDelay` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimDelay.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimDelay.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimError` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimError.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimError.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimUp` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimUp.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.aimUp.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.lineOfFire.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.log` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.log.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.log.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.maxRange` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.minRange` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.t1` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.tvMissile.t2` | float | OpenBF2BotTvMissileConsole.cpp |
| `openbf2.sv.ai.bot.unlock1Percent` | int | OpenBF2BotUnlockConsole.cpp |
| `openbf2.sv.ai.bot.unlock2Percent` | int | OpenBF2BotUnlockConsole.cpp |
| `openbf2.sv.ai.bot.unlocks` | int | OpenBF2BotUnlockConsole.cpp |
| `openbf2.sv.ai.bot.waterLog` | bool | OpenBF2WaterEscapeConsole.cpp |
| `openbf2.sv.ai.bot.weaponKeyOnce` | int | OpenBF2BotWeaponKeyConsole.cpp |
| `openbf2.sv.ai.botCommander` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.noWish` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.noWish.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.noWish.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.randomPick` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.randomPick.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.randomPick.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBaseWeight` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBaseWeight.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBaseWeight.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBonus` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBonus.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishBonus.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishRankWeight` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishRankWeight.t1` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishRankWeight.t2` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishReplaces` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.botCommander.wishSettleSeconds` | int | OpenBF2BotCommanderConsole.cpp |
| `openbf2.sv.ai.waterEscape` | bool | OpenBF2WaterEscapeConsole.cpp |
| `openbf2.sv.ai.waterEscapeAttempts` | int | OpenBF2WaterEscapeConsole.cpp |
| `openbf2.sv.ai.waterEscapeSearchMax` | float | OpenBF2WaterEscapeConsole.cpp |
| `openbf2.sv.ai.waterEscapeSearchMin` | float | OpenBF2WaterEscapeConsole.cpp |
| `openbf2.sv.ai.waterEscapeStuckTime` | float | OpenBF2WaterEscapeConsole.cpp |

## server: anim (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.anim.proneTransitionFix` | bool | OpenBF2AnimConsole.cpp |

## server: bot (6)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.bot.aimDerivativeFollowsTickrate` | bool | OpenBF2Console.cpp |
| `openbf2.sv.bot.decisionsFollowTickrate` | bool | OpenBF2Console.cpp |
| `openbf2.sv.bot.help` | std::string | OpenBF2Console.cpp |
| `openbf2.sv.bot.lookTurnFollowsTickrate` | bool | OpenBF2Console.cpp |
| `openbf2.sv.bot.pitchAverageFollowsTickrate` | bool | OpenBF2Console.cpp |
| `openbf2.sv.bot.turnSpreadFollowsTickrate` | bool | OpenBF2Console.cpp |

## server: callout (4)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.callout.packOnlyWhenEmpty` | bool | OpenBF2Console.cpp |
| `openbf2.sv.callout.recharging` | bool | OpenBF2Console.cpp |
| `openbf2.sv.callout.reload` | bool | OpenBF2Console.cpp |
| `openbf2.sv.callout.reloadLaunchers` | bool | OpenBF2Console.cpp |

## server: debug (2)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.debug.log` | bool | OpenBF2Console.cpp |
| `openbf2.sv.debug.perfData` | bool | OpenBF2Console.cpp |

## server: deviation (7)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.deviation.holdRemovesAll` | bool | NetTuning.cpp |
| `openbf2.sv.deviation.kickScale` | float | NetTuning.cpp |
| `openbf2.sv.deviation.kickSmooth` | float | NetTuning.cpp |
| `openbf2.sv.deviation.maxSway` | float | NetTuning.cpp |
| `openbf2.sv.deviation.swayScale` | float | NetTuning.cpp |
| `openbf2.sv.deviation.toRecoilRatio` | float | NetTuning.cpp |
| `openbf2.sv.deviation.visible` | bool | NetTuning.cpp |

## server: flyBy (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.flyBy.radius` | int | OpenBF2FlyByConsole.cpp |

## server: gunner (2)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.gunner.seatchainfix` | bool | OpenBF2Console.cpp |
| `openbf2.sv.gunner.spawnprotection` | bool | OpenBF2Console.cpp |

## server: killfeed (13)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.killfeed.allowpersonalkillfeed` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.destroyedvehicle.show` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.maxrange.headshot` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.maxrange.longkill` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.maxrange.vehicle` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.minrange.headshot` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.minrange.longkill` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.minrange.vehicle` | int | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.distance.show` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.headshot.show` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.ricochet.show` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.vehicleexplosion.show` | bool | OpenBF2Console.cpp |
| `openbf2.sv.killfeed.wallbang.show` | bool | OpenBF2Console.cpp |

## server: parachute (9)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.parachute.armstiffness` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.deathanimation` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.deathspinchance` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.headhang` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.health` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.joint` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.legstiffness` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.reach` | int | OpenBF2Console.cpp |
| `openbf2.sv.parachute.stiffness` | int | OpenBF2Console.cpp |

## server: porthole (2)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.porthole.botAimFix` | bool | OpenBF2PortholeConsole.cpp |
| `openbf2.sv.porthole.botSightArc` | bool | OpenBF2PortholeConsole.cpp |

## server: pose (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.pose.blockFireWhileGoingProne` | bool | OpenBF2PoseCameraConsole.cpp |

## server: ragdoll (31)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.ragdoll.birthLift` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.birthPose` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.blastOnce` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.contactFriction` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.damping` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.deathKick` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.elbowLimit` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.fixes` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.hipLimits` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.hipTight` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.kneeHinge` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.legCalm` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.legFriction` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.legNudge` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.legRoll` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.masses` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.muscle` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.muscleHeadOnly` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.neck` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.ownPose` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.poseFit` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.seatExit` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.settle` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.shoulderLimits` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.sleepFix` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.speedGuard` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.step1` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.step2` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.step3` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.stepRescale` | bool | OpenBF2Console.cpp |
| `openbf2.sv.ragdoll.worldGravity` | bool | OpenBF2Console.cpp |

## server: recoil (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.recoil.firstFrameKickRestored` | bool | NetTuning.cpp |

## server: ricochet (3)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.ricochet.baseSpeedLoss` | int | OpenBF2RicochetConsole.cpp |
| `openbf2.sv.ricochet.extraDrag` | int | OpenBF2RicochetConsole.cpp |
| `openbf2.sv.ricochet.speedLossPerDegree` | float | OpenBF2RicochetConsole.cpp |

## server: statusWindow (3)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.statusWindow.changedRowsOnly` | int | OpenBF2Console.cpp |
| `openbf2.sv.statusWindow.expanded` | int | OpenBF2Console.cpp |
| `openbf2.sv.statusWindow.fitBuffer` | int | OpenBF2Console.cpp |

## server: suppression (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.suppression.fillScale` | float | OpenBF2Console.cpp |

## server: tickrate (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.tickrate.fixes` | bool | OpenBF2Console.cpp |

## server: vehicleAbility (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.vehicleAbility.tickScale` | bool | OpenBF2Console.cpp |

## server: weapon (1)

| Command | Type | Source |
| --- | --- | --- |
| `openbf2.sv.weapon.preset` | std::string | NetTuning.cpp |
