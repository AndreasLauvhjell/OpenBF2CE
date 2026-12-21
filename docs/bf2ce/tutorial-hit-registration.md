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
| `openbf2.sv.latencyCompExtra <s>` | 0 / automatic | Seconds added to the rewind. -1 = automatic. |

## Turn it off

- One client: `openbf2.effects.bloodSync 0`.
- The whole server side: `openbf2.sv.netProfile retail`, or set `hitConfirmDetails`, `hitDetailsToOthers` and `realShots` to 0.

## Verify that it works

1. After the server start, read the server log for the applied `openbf2.sv.*` values.
2. In the client console type `openbf2.effects.bloodSync`. It prints the current value.
3. Test by shooting a moving bot at 100+ ms ping: with value 2 blood appears a moment later, on the model, and a missed shot shows no blood. With value 0 you see blood on shots the server later counts as a miss. This difference is visible but was **not measured** here.

## Known issues

- Not run against a retail client or server (unverified).
- Needs the extension channel (message channel 7): both ends must announce the capability. A peer that does not answer gets nothing.
- The server profile changes network values for everybody, including retail clients.
