# Tutorial: the expanded server status window

## 1. Open it big enough

The panels need a console of at least 120 columns by 30 rows. The server asks Windows for 160x48 when it
starts. Windows Terminal does not let a program resize its window, so the request may have no effect there.
Either start the server in the classic console host, for example
`start "" conhost.exe bf2_w32ded.exe +dedicated 1 ...` (use your normal server command), or set the start size
of the Windows Terminal profile (`initialCols` 160, `initialRows` 48). If the window is too small, the server
line shows `[window WxH, panels need 120x30]`.

## 2. Read the screen

Top to bottom: the retail header, then the team line, flag line, longest kill and headshot, and the server line.
Below the separator are the two player tables on the left, the kill feed and chat on the right, and the newest
console lines at the bottom. `*` marks a human, `[B]` a bot, `x` a dead player.

## 3. Switch parts on and off while the server runs

Type in the server console, or send through rcon after `rcon login <password>`:

```
openbf2.sv.statusWindow.expanded 0
openbf2.sv.statusWindow.expanded 1
openbf2.sv.statusWindow.fitBuffer 0
openbf2.sv.statusWindow.fitBuffer 1
openbf2.sv.statusWindow.changedRowsOnly 0
openbf2.sv.statusWindow.changedRowsOnly 1
```

`openbf2.sv.statusWindow.expanded` with no value prints the current setting. To start with other values, put the
lines in `openbf2.con` in the active mod folder; the server runs that file at start.

## 4. Example file (added by this branch)

`docs/server-window-expanded/examples/openbf2.con` is an example added by this branch, not part of the original
game. Copy it to `mods/<your mod>/openbf2.con` to set the three switches at start. It does not load anything else.

## 5. Check that it works

1. Start the server and a map with bots. The expanded screen shows after the map starts.
2. Let log lines run, then scroll up in the console. There must be no old copies of the screen.
3. Make the window smaller, then larger. The screen must redraw cleanly with no leftovers.
4. Send chat as a player. A long message wraps in the chat panel.
5. Get a kill. It shows in the kill feed. A headshot or a long kill updates the record line.
6. Run `openbf2.sv.statusWindow.expanded 0`. The retail layout returns. Run it with `1`; the panels return.
