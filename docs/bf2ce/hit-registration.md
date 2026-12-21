# Hit registration (server-confirmed hits and real shots)

Branch: `rf/feature/hit-registration`. Built on kr4uzi `f8cd6928e`.

Retail plays blood and flinch for your own hits at once, tested against the soldier's tick position, which is ahead of the drawn model, and the server may count a miss later. Bullets fired by other shooters are drawn from the viewer's own guess of aim and spread, so bot and remote tracers do not match the server's bullets. This branch lets an OpenBF2 server send the confirmed hit details (`MSG_HIT_DETAILS`) and the real shots (`MSG_REAL_SHOT`) to OpenBF2 clients that announce the matching capability bits on message channel 7. The client then shows blood and flinch from the server's details and draws other shooters' rounds from the server's shots. A vanilla peer on either side is not given these messages; the wire format of existing messages is unchanged. It also adds `openbf2.sv.*` server network settings with a retail profile (default) and an `openbf2` profile, the interpolation auto-adjust default and the retail ping filter, and latency compensation defaults for the `openbf2` profile. Not run against a retail client.

**Settings.** Client: `openbf2.effects.bloodSync` 0 retail, 1 test against the drawn model, 2 (default) wait for the server. Server: `openbf2.sv.netProfile openbf2`, `openbf2.sv.hitConfirmDetails`, `openbf2.sv.hitDetailsToOthers`, `openbf2.sv.realShots`, `openbf2.sv.realShotsRange`, `openbf2.sv.interpMin`.

**What you must do.** To use it, put `openbf2.sv.netProfile openbf2` in `mods/<mod>/settings/openbf2-serversettings.con` of the server. Without that line the server runs the retail profile and sends nothing extra. Clients need no setting: the default of `bloodSync` already waits for the server when it announced details.

## Limits

- Built for the 30 Hz server. The send rate `openbf2.sv.netUpdateRate` is capped at 30 packets per second, `netScopeBudget` (automatic) assumes 30 Hz frames, and the `openbf2` profile adds a fixed 22 ms to the rewind (`openbf2.sv.latencyCompExtra`, default 0.022). The 22 ms is the measured zero point of the rewind error against the drawn model at 30 Hz only.
- At other tick rates `rf/improvement/tickrate` replaces the fixed 22 ms by an automatic value: `latencyCompExtra` is `0.006 + 0.016 * 30 / rate` seconds (that is 6 + 16 * 30 / rate ms; 22 ms at 30 Hz, 10 ms at 120 Hz). `openbf2.sv.latencyCompExtra -1` selects it explicitly and a value of 0 or more overrides it. The 120 Hz point was measured; the 60 and 240 Hz values come from the fit and are not measured. This branch alone does not have that formula.
- The `retail` profile sends nothing extra and leaves the lag compensation at the retail values. It is the default.
- The profile changes network values for every client, including retail clients. Retail clients do not receive the OpenBF2 messages.
- No hit measuring log is part of this branch. The rewind error measurements behind the defaults were taken with test logging that is not on the branch.
- Not run against a retail client or a retail server.

**Merge notes.** This branch adds `Game/Common/OpenBF2Channel.*` (the channel 7 handshake). `rf/improvement/finer-mouse-steps` and `rf/improvement/tickrate` add the same files; merge `rf/improvement/tickrate` first (it owns the handshake) and solve the overlap by hand. `bf2cebase-k31` has that merge. It carries `rf/improvement/client-console-object` as its first commit.
