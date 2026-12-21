# Tutorial: hit registration (server-confirmed hits and real shots)

This feature needs an OpenBF2 server and an OpenBF2 client. With a retail peer on either side nothing extra is sent and hits behave as in retail.

## Steps

1. On the server, open `mods/<mod>/settings/openbf2-serversettings.con` and add:

   ```
   openbf2.sv.netProfile openbf2
   ```

   The `openbf2` profile turns the hit details and real shots on. Restart the server.
2. Start an OpenBF2 client and join. The client needs no setting: `openbf2.effects.bloodSync` already defaults to 2.
3. Shoot another soldier. Blood and flinch for your hits now appear when the server confirms the hit, placed on the model you see.

## Settings and defaults

Client (type in the console, or put in `openbf2-clientsettings.con`):

| Command | Default | Meaning |
| --- | --- | --- |
| `openbf2.effects.bloodSync 0` | 2 | 0 = retail (at once, on the tick position, 1-2 ticks ahead of the model). 1 = at once, on the drawn model. 2 = wait for the server. |

Server (`openbf2-serversettings.con`; value shown is retail profile / openbf2 profile):

| Command | Default | Meaning |
| --- | --- | --- |
| `openbf2.sv.netProfile retail\|openbf2` | retail | Presets the values below. |
| `openbf2.sv.hitConfirmDetails 0\|1` | 0 / 1 | Send hit details to the shooter. |
| `openbf2.sv.hitDetailsToOthers 0\|1` | 0 / 1 | Send hit details of every counted hit to the other OpenBF2 clients. |
| `openbf2.sv.realShots 0\|1` | 0 / 1 | Send the real bullets of other shooters (bots and remote players) to OpenBF2 clients. |
| `openbf2.sv.realShotsRange <m>` | 1000 | 0 = any distance. |
| `openbf2.sv.interpMin <n>` | 0 | Floor for the client interpolation time the server rewinds to. 0 = retail. |
| `openbf2.sv.latencyCompMax <s>` | 0.3 | Longest rewind. |
| `openbf2.sv.latencyCompExtra <s>` | 0 / automatic | Seconds added to a remote player's rewind, range 0 to 0.1. In bf2cebase the `openbf2` profile uses the automatic value `0.006 + 0.016 * 30 / rate` (22 ms at 30 Hz, 10 ms at 120 Hz); -1 selects it explicitly, 0 or more overrides it. |
| `openbf2.sv.latencyCompPingFactor <f>` | 0.5 / 0 | Part of the measured ping added to the rewind. |
| `openbf2.sv.netUpdateRate <n>` | table / tick rate | Packets per second to each client, at most one per tick (30, 60 or 120). 0 = the retail connection table. |

## Change a value while the server runs

Over rcon, `rcon login admin` first, then for example:

```
rcon exec openbf2.sv.realShots 0
rcon exec openbf2.sv.latencyCompExtra 0.01
rcon exec openbf2.sv.realShots
```

A live change applies at once to every connected client. A command without a value prints the current value.

## Compare retail and openbf2 profile

1. Start the server with `openbf2.sv.netProfile retail` (or no settings file). Join with an OpenBF2 client and shoot a moving bot at 100 ms or more ping. Note when blood appears and whether missed shots show blood.
2. Run `rcon exec openbf2.sv.netProfile openbf2`, shoot the same bot again. Blood now waits for the server and sits on the model you see.
3. Set `openbf2.effects.bloodSync 0` in the client console to see the retail placement again with the same server.

This is a visual comparison. The branch has no measuring log, and no numbers are claimed here.

## Turn it off

- One client: `openbf2.effects.bloodSync 0`.
- The whole server side: `openbf2.sv.netProfile retail`, or set `hitConfirmDetails`, `hitDetailsToOthers` and `realShots` to 0.

## Verify that it works

1. After the server start, read the server log for the applied `openbf2.sv.*` values.
2. In the client console type `openbf2.effects.bloodSync`. It prints the current value.
3. Test by shooting a moving bot at 100+ ms ping: with value 2 blood appears a moment later, on the model, and a missed shot shows no blood. With value 0 you see blood on shots the server later counts as a miss. This difference is visible but was **not measured** here.

## Known issues

- Not run against a retail client or server (unverified).
- The latency compensation follows the tick rate in bf2cebase (automatic extra). The 60 Hz and 240 Hz values are not measured; 120 Hz is. On the standalone branch the fixed 22 ms fits 30 Hz only.
- Needs the extension channel (message channel 7): both ends must announce the capability. A peer that does not answer gets nothing.
- The server profile changes network values for everybody, including retail clients.
