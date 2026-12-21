# Raw mouse input

This guide covers the optional Raw Input mouse backend of the Windows client. The README has a short
summary. The code is in `Code/BF2/IO/Input/MouseDevice.cpp` and the `+rawMouse` launch option in
`Code/BF2/Game/Main/BF2Engine.cpp`. It is marked `[CHOSEN, not recovered]`: retail has no such
option.

## What it does

Retail reads the mouse through a DirectInput buffer that holds 128 events. A mouse with a high
polling rate (1000 Hz or more) can fill that buffer between two frames. When it overflows, the
whole poll is thrown away, so the aim skips or stops for a moment.

With `+rawMouse 1` the client reads the mouse through Windows Raw Input (`WM_INPUT`) instead. Raw
Input has no such buffer limit. The reports are converted into the same samples that the retail path
produces, so sensitivity, inversion and all in-game mouse settings work as before. The DirectInput
device is still created, but it is never acquired.

While the game captures the mouse, the backend registers for exclusive input, hides the cursor and
keeps it inside the game window, as an exclusive DirectInput acquisition does. In menus it is
shared. When the window loses focus, the state resets, as retail does after a lost device.
At most 4096 reports are queued between two polls.

## Setting

| Option | Side | Default | Meaning |
| --- | --- | --- | --- |
| `+rawMouse 1` | client (Windows) | off | Read the mouse through Raw Input. `0` or no option: the retail DirectInput path. |

Add `+rawMouse 1` to the client command line, for example in the shortcut or the start bat. It is
read once at start, so a restart is needed to change it. The option does nothing on a dedicated
server.

## Network

Nothing changes on the network. The change is client-only, so the client plays on retail servers and
other clients, and a server cannot tell whether it is on. It is independent of the finer mouse steps
feature.

## How to test

1. Start the client without the option. The mouse works as in retail.
2. Start the client with `+rawMouse 1`. The mouse works in menus and in game, and the sensitivity
   setting feels the same.
3. In game, the cursor is hidden and stays in the window. Press Alt+Tab and back: the mouse works
   again, with no stuck movement.
4. Use a mouse with a high polling rate (1000 Hz or more) and move it fast in circles. The aim does
   not skip. Compare with step 1, where it may.
5. Join a retail server. The mouse works with the option on.
6. Use `+rawMouse 0`. It behaves as step 1.

## In bf2cebase

- Raw mouse input is off by default. Turn it on with the console command `openbf2.rawMouse 1` or the line `openbf2.rawMouse 1` in `mods/bf2ce-base/Settings/openbf2-clientsettings.con` (a commented example is in that file), or add `+rawMouse 1` to the client command line. The command and the file line apply at the next focus change or level load, because the mouse reads the choice when it activates; the launch option applies from the start. `openbf2.rawMouse 0` goes back to DirectInput. **Unverified:** the switch at run time has not been run in the game.
- Finer mouse steps and the HUD pointer are separate features (the HUD pointer is on by default in bf2cebase).
