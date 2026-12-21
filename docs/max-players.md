# Max players 250: tutorial and every setting

This branch lets a dedicated server run with up to **254 players** (humans and bots together) instead
of the retail 64, lets co-op bots fill those slots, and lets the server use up to **15 squads** of up to
**15 players**. The client draws name tags for every player and shows squads 10 to 15 in its HUD.

All of it is `[CHOSEN, not recovered]` mod behaviour. Every setting defaults to the retail value, so a
server that sets nothing behaves exactly as before.

## Quick start: a 250-bot co-op round

Put these lines in the server's `ServerSettings.con` (any order):

```
openbf2.sv.maxPlayersLimit 254
sv.maxPlayers 4
sv.coopBotCount 250
openbf2.sv.squadCount 15
openbf2.sv.squadSize 12
```

and give the co-op map any size in `maplist.con`, for example:

```
mapList.append dragon_valley gpm_coop 64
```

Then start the dedicated server and join with a client built from this branch. 15 squads of 12 give
180 squad places per team, enough for 125 bots a side.

> **Example files were added** so you can see what this setup looks like:
> [examples/max-players/](../examples/max-players/README.md). They are documentation only; copy the
> lines you need into your own `ServerSettings.con` and `maplist.con`.

## Server settings

All `openbf2.sv.*` settings live on the dedicated server's `openbf2` console object. Set them in
`ServerSettings.con`. Do not put them in the mod's `openbf2.con`: the map list is loaded before that
file runs, so map-list sizes would still be clamped to 64.

| Setting | Range | Default | What it does |
| --- | --- | --- | --- |
| `openbf2.sv.maxPlayersLimit` | 64-254 | 64 | The ceiling for `sv.maxPlayers` and for the size in map-list lines. Also raises the co-op bot limits below. |
| `openbf2.sv.squadCount` | 9-15 | 9 | Squads per team. Read when the server builds its squads at the first map load; change it before the server starts. |
| `openbf2.sv.squadSize` | 6-15 | 6 | Players per squad. Checked whenever someone joins a squad; can be changed live. |

Retail settings that now go higher:

| Setting | Retail limit | With this branch |
| --- | --- | --- |
| `sv.maxPlayers` | 64 | up to `openbf2.sv.maxPlayersLimit` (the `+maxPlayers` command line was never clamped) |
| `mapList.append` / `mapList.insert` size | 64 | up to `openbf2.sv.maxPlayersLimit` |
| `sv.coopBotCount` | 48 | 64 at the default ceiling, otherwise `openbf2.sv.maxPlayersLimit - 1` |
| Co-op humans + bots | 64 | 96 at the default ceiling, otherwise `openbf2.sv.maxPlayersLimit` |

Order does not matter: when `openbf2.sv.maxPlayersLimit` is set, the server re-applies the last
`sv.maxPlayers` and `sv.coopBotCount` it was given. Every change prints one line to the server console
and to stderr, for example:

```
[openbf2] openbf2.sv.maxPlayersLimit 254, sv.maxPlayers 4, sv.coopBotCount 250 (coop bots up to 253, coop humans + bots up to 254)
[openbf2] NetServer connection pool 254 (retail 64)
```

### How the numbers fit together

- **Humans** are limited by `sv.maxPlayers`: the network layer opens that many connections (its pool
  was a fixed 64 before). In co-op the retail rule still caps humans at 32.
- **Co-op bots** come from `sv.coopBotCount`, limited so that humans + bots stay within the co-op budget.
  With `sv.maxPlayers 4` and `sv.coopBotCount 250` you get 4 humans and 250 bots.
- **Player ids** are 8 bits on the wire and 255 means "no player", which is why the ceiling is 254.
  Humans get ids from 0 upward and bots from 255 downward; above 127 players a bot never takes an id
  that a joining human would need.
- **The map-list size** picks the map layer (16, 32, 64, or 128 if the level has one) and is what the
  server reports as the map's maximum. It does not stop bots or humans. If you use reserved slots
  (`sv.numReservedSlots`), set the size at least as high as `sv.maxPlayers`, because the reserved-slot
  check counts against it.

## Squads

- `openbf2.sv.squadCount 15` gives each team the squads Alpha to Oscar. The bots use them too: the AI
  makes one squad coordinator per server squad and fills squads up to `openbf2.sv.squadSize`.
- Squads 10 to 15 have no number icons on the map or in the squad list (the game ships icons for 1 to 9
  only) and no squad voice channel (the VoIP protocol has nine squads per team). Their private-squad
  invitations do not show in the HUD (the invite mask is 8 bits on the wire).
- The squad list still writes "n/6" next to a squad; the client does not know the server's squad size.

## Client

A client built from this branch:

- draws a name tag for every player and bot, up to 256 (retail stops at 64);
- lists squads 10 to 15 in the spawn menu, commander screen, map and scoreboard (the scoreboard groups
  them like squads 1 to 9).

The client's own console has no max-players setting; a game hosted from the client menu keeps the
retail 64.

## Compatibility

- Network format: unchanged. Player and squad ids stay 8 bits.
- Retail clients can join a server with more than 64 players as long as `openbf2.sv.squadCount` is 9.
  They show name tags for 64 players only, and players with an id of 64 or higher have no voice chat.
  Squad sizes above 6 work for them, except that their own menu refuses a squad with exactly 6 members.
- Retail clients must **not** join a server with `openbf2.sv.squadCount` above 9: their HUD keeps
  ten-entry tables indexed by squad id.
- This client builds all 15 squads locally so it can show any squad a server uses. On a server with
  9 squads the extra ones stay empty. Joining a retail server with this client has not been tested.

## Testing status

- Tested: the ceiling, connection pool and map-list size on a server with one human; squad create,
  leave and commander on that server; name tags for 65 players (64 bots plus one human), where the 65th
  tag lands in the second name-tag block.
- Not yet tested in a game: more than 65 players, squads 10 to 15 and squad sizes above 6. Server
  frame time and network load with 250 bots are unknown.

## Files

| Area | Files |
| --- | --- |
| Ceiling, map list, connections, bot ids | `Game/GameServer/ServerSettings.h/.cpp` (`player_limits`), `Game/MapList.cpp`, `IO/Network/ProtocolLayer/NetServer.h/.cpp`, `Game/GameServer/GameServer.cpp`, `Game/Main/OpenBF2Console.cpp` |
| Co-op bots, squads, AI | `Game/GameServer/ServerSettings.cpp`, `Game/GameServer/GameServer.cpp` (`limitCoopPlayers`), `Game/GameLogic/SquadManager/SquadManager.h/.cpp`, `AI/AIInterface/BFKnowledge/BFGame.cpp`, `Scene/Object/PlayerManager.cpp` |
| Name tags | `Geom/NametagManager.h/.cpp`, `Geom/NametagManagerUpdate.inl`, `Geom/NameTagRenderer.h/.cpp`, `Geom/NameTagRendererDraw.inl` |
| HUD squads 10-15 | `Game/GameLogic/SquadManager/ClientSquadManager.cpp`, `Menu/HudSquad.cpp`, `Menu/HudCommander.cpp`, `Menu/HudScoreboard.h/.cpp`, `Menu/Bf2MenuMapNode.cpp`, `Menu/HudVoip.cpp`, `Menu/BF2HudManager*.cpp` |
