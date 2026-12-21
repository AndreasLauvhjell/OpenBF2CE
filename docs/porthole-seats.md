# Porthole seats: own weapons in APC firing ports

A non-retail feature (`[CHOSEN, not recovered]`). In Battlefield 2 1.50 the rear passengers of the
LAV-25, BTR-90 and WZ551 fire a fixed gun of the seat. Here they fire their own pistol or primary
weapon through the same port.

## In the game

| Topic | Behaviour |
| --- | --- |
| Weapons | Only weapons with the component `DefaultPortholeComp` (see [Weapon data](#weapon-data)). Every other item cannot be drawn in the seat. |
| Entering | An allowed weapon in hand is kept. Otherwise the primary weapon is drawn, else the pistol, else any other allowed item. |
| Aim | Limited to the rotation range of the seat's port camera: 35 degrees to each side and 25 up and down on the WZ551, 30 and 20 on the BTR-90. The LAV-25 cameras allow 35 and 25, but its ports are as narrow as the BTR-90's, so it is capped to 30 and 20. |
| Aim pivot | The view and the weapon turn about a point in the port, ahead of the eye: the eye moves around it and shots pass through it. The distance is set per weapon. |
| Muzzle flash | Other players see the weapon's own muzzle effects start from a fixed point just beyond the port and point along the aim. The distance is set per weapon. The occupant's own view is unchanged. |
| Ammunition | The soldier's own. |
| Protection | As in retail, the occupant is hidden and is not hit by bullets or explosions. |
| Bots | Use their own allowed weapons from these seats. |
| View | In first person the vehicle shows its inside geometry and is drawn in the normal pass; the weapon is drawn over it. In third person it looks as from outside. |

## Requirements

Server and client must both run this change with the same weapon data. A client without it does not
understand these seats. No protocol field changes.

The seats exist only when at least one loaded weapon carries `DefaultPortholeComp`. With data that
never uses it, such as unmodified game data, the APC seats keep their retail firing port gun.

## Weapon data

The component is off unless a weapon's `.tweak` adds it:

```
ObjectTemplate.createComponent DefaultPortholeComp
ObjectTemplate.porthole.pivotDistance 0.1
ObjectTemplate.porthole.flashDistance 0.4
```

| Property | Meaning | Default | Range |
| --- | --- | --- | --- |
| `porthole.pivotDistance` | Metres from the eye, looking straight ahead, to the aim pivot. 0 turns about the eye. | 0.1 | 0 to 1.5 |
| `porthole.flashDistance` | Metres straight out from the pivot to the fixed point where others see the muzzle effects. | 0.4 | 0 to 1.5 |

A seat can move that muzzle point without moving the eye, the aim or the shots. Add the same
component to the seat's `PlayerControlObject` in the vehicle `.tweak`:

```
ObjectTemplate.createComponent DefaultPortholeComp
ObjectTemplate.porthole.flashOffset 0/-0.1/0
```

| Property | Meaning | Default | Range |
| --- | --- | --- | --- |
| `porthole.flashOffset` | Metres right/up/forward, in the port camera's frame, added to the muzzle point that others see. | 0/0/0 | -1.5 to 1.5 per axis |

The intended data set is every pistol (item slot 2) and primary weapon (item slot 3). The component
works on a weapon in any slot. A build without this feature ignores the component and reports the
two properties as unknown.

## How it works

A child position is a porthole seat when every weapon below it is a firing port gun (a template name
that contains `firingport`) and it has a camera. See
[PortholeSeat.h](../Code/BF2/Game/Objects/Game/PortholeSeat.h).

Such a seat leaves its camera, gun and gun base unused and drops its own bot armament. The engine
then treats it like a retail open seat, a position without own cameras: weapon keys, HUD, ammunition,
network state, kill credit and the bots' borrowed armament follow the soldier. The additions for the
closed hull are the soldier's placement behind the port, the look limits, the weapon filter, hiding
and protection, and the vehicle's inside geometry. The component is template-only; see
[DefaultPortholeCompTemplate.h](../Code/BF2/Game/Objects/Weapons/PortholeComponents/DefaultPortholeCompTemplate.h).

A bot's firing check turns a seat's camera base by the AI offset
`setCameraRelativeDofRotationOffsetDeg`. A porthole seat skips that turn, because its camera base
already holds the port camera's yaw. Target selection and sensing start from the seat's own
transformation and still need the offset in the vehicle's AI data.

`openbf2.sv.porthole.botAimFix 0` turns the skip off at run time (default 1).

A bot turns its view only inside the port's look limits, so the view frustum of the sensing code
misses part of that sector. A bot in a porthole seat therefore sees every enemy inside the limits;
terrain and objects still block the sight line. `openbf2.sv.porthole.botSightArc 0` turns this off at
run time (default 1). `IAIObjectEnvironment` has one slot appended for it, `isInPortholeSightArc`:
the engine and the AI module must be built from the same source.

`IPlayerControlObject` has one slot appended after the retail slots, `getPortholeCamera`. The engine
and the renderer module must be built from the same source.

## Not covered

- Medic and supply items thrown into a porthole seat have no special rule.
- Seat positions of modified vehicles are recognised by the same weapon name rule only.
