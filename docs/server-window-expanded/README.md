# Expanded server status window

Branch: `delta/ce/feature/serverwindow-expanded`. Part of the BF2CE delta layer: it changes only what the
dedicated server shows in its own console window. No client, protocol or file-format change.

The retail dedicated server prints a four-line header and the console log. This branch keeps that header and
adds, below it, a team line (tickets, players and bots per team, ticket leader), a flag line (flag owners
as counts and the ticket bleed per team), the round's longest kill and longest headshot, and a server line
(uptime, rounds played, memory, slowest frame). On a console of at least 120x30 it also draws one player table
per team (score, kills, deaths, ping; humans marked with `*`), a kill feed, a chat panel with word wrap, and
the newest console lines at the bottom. Names with æøåÆØÅ, ü and ä display correctly on Windows
(the console is read and written as Windows-1252). The Windows console asks for 160x48 at start. The Windows console writes only the rows that changed. CPU use was not measured.

Not included: the AI commander stance and strategy lines. They need the commander stance system, which is not
in this layer.

## Console commands

Each takes `1` or `0`. Without an argument it prints the current value. A change clears the console and
repaints it at once. All three default to `1`.

| Command | Effect |
| --- | --- |
| `openbf2.sv.statusWindow.expanded 1` / `0` | `0` gives the retail layout without the added lines and panels. |
| `openbf2.sv.statusWindow.fitBuffer 1` / `0` | `1` makes the Windows console buffer as large as its window, so old pictures cannot pile up in a scrollback. |
| `openbf2.sv.statusWindow.changedRowsOnly 1` / `0` | `1` writes only the rows that changed. `0` writes every row on every refresh. |

`fitBuffer` and `changedRowsOnly` affect the Windows console only. `expanded` works on every console backend.

## How the numbers are made

- Tickets, players and flag owners are read from the server's game logic. The ticket bleed is the server's own
  change per second (negative means the team drains).
- Longest kill is the distance from the damaging projectile's start position to the victim. A kill without a
  projectile (a crash, a fall, a script) has no distance and is not a record. A headshot is a kill whose
  killing hit was on the `Human_head` material.
- The kill feed and chat history keep the newest 200 lines each.

## Files

- `Code/BF2/Game/Main/StatusMonitor.cpp`: the added lines and panels.
- `Code/BF2/Game/Main/StatusMonitorImpl_win32.cpp`: Windows console size, Windows-1252 and the repaint logic.
- `Code/BF2/Game/Main/ServerStatusFeed.h` / `.cpp`: kill and chat history and the round records.
- `Code/BF2/Game/Main/StatusWindowSettings.h` and `OpenBF2Console.cpp`: the three switches.
- `Code/BF2/Game/GameLogic/GameLogicDamage.cpp` and `Code/BF2/Game/GameServer/GameServer.cpp`: the kill and chat
  feeds, dedicated server only.

Everything is marked `[CHOSEN, not recovered]` in the source. See the tutorial for setup and testing.
