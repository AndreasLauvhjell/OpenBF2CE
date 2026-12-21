# Tracers (speed, ricochet and steep fire)

Branch: `base/rf/fix/tracer-speed`. Built on kr4uzi `f8cd6928e`. Client only.

In retail the visible tracer of a machine gun lags behind the real bullet. A tracer is a second projectile. When the weapon has a tracer interval above 1, retail slows the tracer-carrying round to 0.75 times its speed on the client (500 m/s becomes 375 m/s). The tracer is also destroyed at the round's first collision, so a round that ricochets or goes through a wall flies on without a visible tracer. Rounds fired steeply up or down are drawn only once per tick, because the frame interpolator skips any object that moved 4 m or more vertically in one tick. This feature fixes all three. The tracer keeps the full launch speed, it stays until the round stops (the round sets its position and velocity, also after a ricochet), and projectiles and tracers are interpolated up to 100 m of vertical movement. Networked rounds (missiles, some grenades) keep the retail path. Nothing is sent over the network and no game file changes.

**Settings.** There is no switch. The fix is always on in this build. The server is not affected, because tracers exist only on the client.

## Limits

- No live on/off switch, so you cannot compare with retail in one run.
- Visual only. Hit registration does not change.
- With `openbf2.sv.realShots` another shooter's rounds are launched from the server's real shots. How tracers behave together with that path has not been tested (unverified).
- Not run in the game from this base branch.
