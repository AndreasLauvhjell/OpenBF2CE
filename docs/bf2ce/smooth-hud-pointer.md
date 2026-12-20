# Smooth HUD pointer

Branch: `rf/improvement/smooth-hud-pointer`. Built on kr4uzi `f8cd6928e`.

Retail moves the in-game HUD pointer (spawn screen, commander map, radio menus, TV missile cross) once per simulation tick, so it steps at the tick rate. This branch moves it every rendered frame with the same axis scale, map sensitivity, inversion and yaw/pitch ratio as the tick path. The speed can be given in screen pixels per mouse count, so it feels the same at any resolution. The tick still clamps and publishes the pointer, and the tick input samples are unchanged. Nothing is sent to the server. In this branch the feature is OFF by default (retail behaviour); in `bf2cebase-k31` it is on by default.

**Settings.** `openbf2.hud.pointer.perFrame 0|1` (default 0 here), `openbf2.hud.pointer.screenPixels 0|1` (default 1), `openbf2.hud.pointer.speed <f>` (default 1.0). The environment variable `OPENBF2_HUD_POINTER=1` switches it on at start.

**What you must do.** To try it, type `openbf2.hud.pointer.perFrame 1` in the client console, or start the client with `OPENBF2_HUD_POINTER=1`. A game controller or a key mapping on the look axes does not move the per-frame pointer; it keeps the tick path.
