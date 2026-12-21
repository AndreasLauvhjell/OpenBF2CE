# Tutorial: APC passengers with their own weapons

This tutorial sets up porthole seats step by step. Background and behaviour are in
[Porthole seats](porthole-seats.md). The files in
[examples/porthole-seats](examples/porthole-seats/README.md) were ADDED by this branch as examples;
they show how the data must look and are not retail files.

## 1. Build one source for server and client

Server, client and AI module must be built from this branch. The engine and the AI module share one
appended interface slot (`isInPortholeSightArc`), and the engine and the renderer share
`getPortholeCamera`. See [building.md](building.md).

## 2. Give weapons the component

Open the `.tweak` of a pistol or primary weapon. Add the three lines from the added example
[weapon-porthole.tweak](examples/porthole-seats/weapon-porthole.tweak):

```
ObjectTemplate.createComponent DefaultPortholeComp
ObjectTemplate.porthole.pivotDistance 0.1
ObjectTemplate.porthole.flashDistance 0.4
```

Repeat for every weapon that passengers may use. A weapon without the component cannot be drawn in
the seat. If no loaded weapon has the component, the APC seats keep the retail fixed gun.

## 3. Optional: move the muzzle point

In the vehicle `.tweak`, add the lines of the added example
[seat-flash-offset.tweak](examples/porthole-seats/seat-flash-offset.tweak) on the seat's
`PlayerControlObject`. Only the muzzle effects that other players see move.

## 4. Pack the files

`.tweak` and `.con` files are text. Put them in the server archive, not in a client-only zip. Use
one zip for this feature. Server and client must use the same weapon data.

## 5. Set the bot switches (optional)

Both switches default to 1. Add the added example
[openbf2-serversettings.con](examples/porthole-seats/openbf2-serversettings.con) to the server
settings, or type each line on its own in the server console (one value per line):

```
rcon login admin
openbf2.sv.porthole.botAimFix 1
openbf2.sv.porthole.botSightArc 1
```

Use `0` to turn a fix off at run time. It takes effect at once.

## 6. Test

1. Start a server with an APC map and bots (LAV-25, BTR-90 or WZ551).
2. Join and enter a rear passenger seat.
3. Check that your pistol or primary is in hand and that you aim only inside the port's limits.
4. Fire. Other players see the muzzle effects start just beyond the port.
5. Leave bots in the other rear seats and watch that they aim and fire at enemies in the sector.
