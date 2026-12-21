# Tutorial: smooth HUD pointer

The HUD pointer is the cursor you move on the spawn screen, the commander map, the radio menus and the
TV-guided missile cross. On this branch it is smooth by default: the mouse moves it every rendered frame.
This tutorial checks that, tests it, tunes it and shows how to get the retail pointer back. It is a client
setting: it works on every server and sends nothing extra.

## Check that it is on

1. Start the game and join a server.
2. Open the console.
3. Type `openbf2.hud.pointer.perFrame` and press Enter. It should print 1.
4. If it prints 0, type `openbf2.hud.pointer.perFrame 1` and press Enter.

## Test it on the spawn screen

1. Die, or join, so that the spawn screen opens.
2. Move the mouse slowly. The pointer should glide in steps of one screen pixel.
3. Click a spawn point and a kit button. Both should react as usual.
4. Open the commander map or a radio menu and check that the pointer moves smoothly there too.

## Test it with a TV-guided missile

1. Get into a vehicle with a TV-guided missile.
2. Aim the cross with the mouse. It should glide.
3. Click on a target. The missile should steer to the spot under the cross, as in retail.

## Tune the speed

1. Type `openbf2.hud.pointer.speed 2` and press Enter. The pointer is twice as fast.
2. Type `openbf2.hud.pointer.speed 0.5`. The pointer is half as fast.
3. Pick the value you like. The range is 0.05 to 10.
4. To compare with the retail distance per mouse count, type `openbf2.hud.pointer.screenPixels 0`.
   Type `openbf2.hud.pointer.screenPixels 1` to go back.

## Turn it off (retail pointer)

1. Type `openbf2.hud.pointer.perFrame 0` and press Enter.
2. The pointer is the retail per-tick pointer again. `speed` and `screenPixels` have no effect now.
3. To start with it off every time, set the environment variable `OPENBF2_HUD_POINTER=0` in the start
   script. On `bf2cebase` you can also put the line from step 1 into
   `mods/<mod>/settings/openbf2-clientsettings.con` (see the [settings tutorial](tutorial-settings-files.md)).

## Notes

- A game controller on the look axes keeps moving the pointer once per tick, also with the smooth pointer on.
- This feature has not been built or run in this form. Report anything odd with a pointer log: set
  `BF2_LOG_POINTER=<file>` before the client starts (only builds that contain the `[TEMP]` log write it).
