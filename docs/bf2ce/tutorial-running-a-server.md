# Tutorial: running a server

This page covers the dedicated server `bf2_w64ded.exe` of bf2cebase. You need your own Battlefield 2 1.50.

## 1. Start it

Keep `Server BF2CE.bat` (from the release package) in your Battlefield 2 folder and double-click it. Edit
the lines at the top of the file to change the mod, the port (default 16568, UDP) or the player limit.
It runs:

```
openbf2\server\bf2_w64ded.exe +modPath mods/bf2ce-base +config mods/bf2ce-base/Settings/ServerSettings.con +mapList mods/bf2ce-base/Settings/maplist.con +port 16568
```

Normal server options (name, password, game mode, bots) are in `mods/bf2ce-base/Settings/ServerSettings.con`.
The map list is `maplist.con` in the same folder.

## 2. Choose the tick rate

`openbf2.sv.tickRate` in `settings/openbf2-serversettings.con`:

| Value | Who can join | Notes |
| --- | --- | --- |
| 30 | Everyone, including retail clients | Retail behaviour. |
| 60 | OpenBF2 clients only | |
| 120 | OpenBF2 clients only | The shipped file sets this. |

Only 30, 60 and 120 are accepted. Any other value is refused and the log says so. The value is read once at
start. A change while the server runs is ignored; restart the server. With a rate above 30, vehicle auras,
script triggers and spawn groups still run at the retail rate of 30 per second
(switches `openbf2.mt.abilityTicks`, `triggerTicks`, `spawnGroupTicks`, default on).

A tick rate above 30 needs a faster CPU core. Check the server log line `tickRate <n> Hz` after the start.

## 3. Choose the network profile

`openbf2.sv.netProfile retail` keeps the vanilla network values. `openbf2` raises update rate, packet size
and the number of objects per packet. Retail clients can join with both. The values are in the
[settings tutorial](tutorial-settings-files.md). You can override each one in the file.

## 4. Hit registration for OpenBF2 clients

With the `openbf2` profile the server sends hit details and other players' real shots to OpenBF2 clients
that announce them. Retail clients get nothing extra. Switch off one part with
`openbf2.sv.hitConfirmDetails 0`, `openbf2.sv.hitDetailsToOthers 0` or `openbf2.sv.realShots 0`.

## 5. Bots

This branch has two bot fixes and no skill switches:

- `openbf2.sv.ai.bot.reenterDelay 15`: a bot that left a vehicle or emplacement skips it for 15 s. 0 = retail.
- `openbf2.sv.ai.bot.weaponKeyOnce 1`: a bot's held weapon key counts once. 0 = retail.

The skill switches `openbf2.sv.bot.*` are not in bf2cebase today. This page will be extended when the
tickrate work that adds them is merged.

## 6. Check that it works

- The log shows `tickRate <n> Hz` and the applied `openbf2.sv.*` values.
- Join with a client. With `openbf2.sv.fineMouse 1` and an OpenBF2 client the fine mouse steps are on.
- The AI guards write `<mod>/Logs/plsfix.log` when they fire.

## Compatibility reminder

Tick rate 60 and 120 exclude unmodified retail clients. If you want retail players, use 30.
Linux servers are not supported yet.
