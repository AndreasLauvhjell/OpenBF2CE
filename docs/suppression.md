# Suppression

`[CHOSEN, not recovered]`. Retail has no suppression system. Near misses and close explosions fill a
hidden meter. The victim sees the tinnitus screen effect and can be given a sound; both grow with the
meter. No bar or marker is drawn.

## Data

Without data nothing suppresses. Both components are template data only. They belong in the same
`.con` / `.tweak` files as the rest of the template.

Projectile template:

```
ObjectTemplate.createComponent ProjectileSuppressionComp
ObjectTemplate.suppression.nearMiss 15
ObjectTemplate.suppression.explosion 60
ObjectTemplate.suppression.explosionHold 3.0
```

| Property | Default | Meaning |
|---|---|---|
| `nearMiss` | 0 | Meter units for one pass close to an enemy |
| `explosion` | 0 | Meter units for an explosion at distance 0, falling linearly to 0 at the explosion radius |
| `explosionHold` | 3.0 | Seconds an explosion gain is held at least before it falls |

Kit template (or the soldier template, used when the kit has no meter):

```
ObjectTemplate.createComponent SuppressionMeterComp
ObjectTemplate.suppressionMeter.size 100
ObjectTemplate.suppressionMeter.lockTime 1.0
ObjectTemplate.suppressionMeter.reductionPerSecond 20
```

| Property | Default | Meaning |
|---|---|---|
| `size` | 100 | Level of full effect. A larger meter needs more fire |
| `lockTime` | 1.0 | Seconds the level is held after the latest gain |
| `reductionPerSecond` | 20 | Units removed per second after the lock time (linear) |

A soldier with no component anywhere gets the defaults. A retail game does not know the components:
it attaches nothing and reports the property lines as unknown commands.

## Rules

| Rule | Value |
|---|---|
| Near miss | The projectile's closest approach to a point 1 m above the soldier origin is at most 2 m. Counts once per pass. Only soldiers the collision broad phase offers the projectile are tested |
| Near miss filter | Enemy shooters only. A projectile without a shooter does not count |
| One shot, one gain | One shot gives one soldier only its largest amount: a pass seen in two steps counts once, and an explosion after a near miss of the same projectile adds only the difference (its hold still applies) |
| Shotgun | A shot with several projectiles (`ObjectTemplate.fire.batchSize` above 1) counts once, worth 4 pellets (`nearMiss` 3 gives 12) |
| Explosion | Distance below the explosion radius; no line of sight test. The retail tinnitus is unchanged. Teammates' explosions do not count, the own ones do |
| Victim | The soldier of a living human or bot: on foot, man-down, or in an open vehicle position |
| Open position | The position template has `ObjectTemplate.isOpenVehicle 1` (retail data: jeep and boat seats, tank and APC top guns, transport helicopter seats, stationary weapons, ladders). Closed seats gain nothing |
| Closed seat, death | The effect is silent in a closed seat while the meter keeps falling; death or a new soldier empties it |
| Bots | Server meter only: no message, no effect, no behaviour change. `suppression::serverLevelFraction` is the hook for a later reaction |

## Screen effect

The blur is the average of the last four frames. With `openbf2_suppression.fx` it lies outside a clear
ellipse in the middle of the screen; the ellipse shrinks as the meter fills, and the blur outside reaches
its full share at half meter. Pack the file from `Code/BF2/RendDX9/Shaders/` at the root of
`suppressioneffect_shader_client.zip` in the mod and add to its `ClientArchives.con`:

```
fileManager.mountArchive suppressioneffect_shader_client.zip Shaders
```

The renderer reads it at game start, so the look can be changed without a rebuild. Without the file, or
when it does not compile, the whole screen is blurred. The retail explosion tinnitus keeps the retail
shader; while both run, it is the blur inside the ellipse.

| Client console | Default | Meaning |
|---|---|---|
| `openbf2.suppression.tunnel` | 1 | 0 blurs the whole screen |
| `openbf2.suppression.tunnelOuter` | -1 (shader: 1.4) | Clear radius when suppression starts. 1 reaches the middle of each screen edge |
| `openbf2.suppression.tunnelInner` | -1 (shader: 0.35) | Clear radius at full meter |
| `openbf2.suppression.tunnelSoft` | -1 (shader: 0.45) | Width of the transition |
| `openbf2.suppression.tunnelDark` | -1 (shader: 0) | Darkening outside the ellipse, 0..1 |
| `openbf2.suppression.effectScale` | 1 | 0..2. Strength of the blur, the darkening and the sound together. 0: no effect; 2: full strength at half the meter, and a blur share up to 0.97 (1 is 0.85) |
| `openbf2.suppression.debugRing` | 0 | Debug: red lines at the end of the clear ellipse and, thinner, where the full effect starts |

Radii and the edge width take 0..2 (1.41 reaches the corners). A mod can set its own look with these lines
in `Settings/openbf2-clientsettings.con`, which runs at start and after every level load; a value typed in
the console holds until the next level load.

## Fill rate

| Server console | Default | Meaning |
|---|---|---|
| `openbf2.sv.suppression.fillScale` | 1 | 0..5. Every gain on the server (near misses and explosions, bots too) is multiplied by it before it reaches the meter. 0.5 fills half as fast; 0: nobody gains, and explosions give no hold |

Set it in `settings/openbf2-serversettings.con` or with rcon. It exists on the dedicated server only. Clients need no change: they get the resulting level.

## Sound

| Client console | Default | Meaning |
|---|---|---|
| `openbf2.suppression.sound` | blank | Sound file that loops while the meter shows, its volume following the meter; other sounds are muffled with it. Blank or `none`: no sound, no muffling |

The sound is silent while the retail tinnitus plays, so the two do not overlap.
`Common/Sound/tinnitus.wav` gives the ringing of the first version.

## Code

| Part | Place |
|---|---|
| Components | `Code/BF2/Game/Objects/SuppressionCompTemplates.*` |
| Server meter and client decay | `Code/BF2/Game/Common/Suppression.*` |
| Near-miss hook | `SoldierResponsePhysics::checkSoldierVsPoint` (the retail flyby test is unchanged) |
| Explosion hook | `GameLogicExplosion::serverHandleExplosion`, soldier loop |
| Shot number | `FireComp::launchProjectile` (one number per shot or batch) and `MultiFireComp::launchProjectile` |
| Wire | Extension channel message 8, capability bit 8 (`OpenBF2Channel.*`) |
| Sound | `BfSoundEngine`: a looping sound, driven through the properties `openbf2SuppressionRinging` (strength) and `openbf2SuppressionRingingSound:<file>` |
| Screen | `RendDX9/PostProductionFrameWork.cpp`, driven by local event `ECGameLogic` 40: our shader `RendDX9/Shaders/openbf2_suppression.fx`, else the Tinnitus pass |

## Wire

`MSG_SUPPRESSION`, server to the victim only, 20 bytes: version, level, size, remaining lock
seconds, reduction per second. Sent when the level rises, at most every 0.1 s per player; a held
back value follows after the interval. The client runs the lock and the linear decay itself. A
listen server hands its own player's message over locally. Vanilla peers never see the message.

