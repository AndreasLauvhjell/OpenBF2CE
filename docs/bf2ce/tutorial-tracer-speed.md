# Tutorial: tracers

You need to do nothing. The fix is built into the client and has no setting.

## What you should see

1. Tracers of machine guns reach the target at the same moment as the bullet. In retail they lag by a quarter of the bullet speed.
2. A round that ricochets or goes through a thin wall keeps its tracer until the round stops.
3. Fire from a tall building or a helicopter straight down, or up, draws smoothly. Retail draws it in steps of one tick.

## Verify that it works

1. Start a client and server of this build. Use a machine gun with tracers (for example an LMG or a vehicle gun) and a target 300 m away.
2. Fire a burst. The tracers should arrive with the hits. In retail the tracers arrive late and the hit comes before the tracer.
3. Fire at a wall at a shallow angle. The tracer should continue after the ricochet.
4. Fire steeply downwards from a high place. The tracer should move smoothly.

## Turn it off

There is no switch. To get retail behaviour use a build without this feature.

## Known issues

- No live switch.
- Together with `openbf2.sv.realShots` (other shooters' rounds from the server) the tracers have not been tested **(unverified)**.
- This base build has not been played with this feature.
