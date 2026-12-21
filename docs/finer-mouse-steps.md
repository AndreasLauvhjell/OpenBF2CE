# Finer mouse steps

This guide covers the optional finer input axis steps. The README has a short summary.
The code is in `Game/Common/OpenBF2Channel.*`, `Game/Common/PlayerAction.*`,
`Game/GameClient/GameClient.cpp` and `Game/GameServer/GameServer.cpp`. Every part is marked
`[CHOSEN, not recovered]`: retail has no such feature.

## What it does

A retail `PlayerAction` stores each of its six input axes (yaw, pitch, roll, throttle and the mouse
look axes) as a 16-bit integer in steps of 1/100. A mouse movement smaller than one step rounds to
zero and is lost. At a low sensitivity, slow aiming and slow vehicle steering therefore move in jumps
or not at all.

With finer steps, the same field holds steps of 1/2048. Nothing else about the action changes:
`PlayerAction` has the same size, and the network packet has the same layout. The step size is
a property of each action, not a build constant. The client and the server agree on it for each
connection, and both sides use the same rule, so each side reads the values with the step size
the other side wrote them with.

It covers all input axes of the controlled soldier or vehicle: aiming and looking with the mouse,
and steering of ground vehicles, helicopters and planes. It does **not** cover the HUD or menu
pointer. That is a separate feature (smooth HUD pointer).

## How the two sides agree

The client and the server use the OpenBF2 extension channel, which is the same handshake as hit
registration (event category 7, hello and welcome messages, magic `0x3246424F`). Retail programs
register no handler for category 7, so they drop these messages unread.

1. The client sends a hello that carries its capabilities. Fine steps are capability bit 21
   (`CAP_FINE_AXIS`).
2. The server answers with a welcome that carries its capabilities.
3. The client uses fine steps only when the welcome carries bit 21, and its own setting is on.
4. When the client starts to use fine steps, it sends message 21 (`MSG_FINE_AXIS_FROM`). It
   carries the input index from which the new step size applies. The index lies 90 inputs ahead of
   the current one (about 3 seconds at 30 Hz). The server reads an action with the new step size only
   from that index on, so a switch never happens before the client's actions arrive.
5. A change in either setting during a game repeats this, so there is no restart.

A retail peer never answers, so the other side never sees bit 21 and keeps 100 steps in both
directions. The ids are listed in the channel registry in the project notes (`net/channel-registry.md`).

## Settings

| Setting | Side | Default | Meaning |
| --- | --- | --- | --- |
| `openbf2.sv.fineMouse` | server | 1 | Offer fine steps. `0` forces retail steps for all clients. |
| `openbf2.fineMouse` | client | 1 | Use fine steps if the server offers them. `0` forces retail steps for this player. |

The server has the last word: with `openbf2.sv.fineMouse 0` a client can keep its own setting at
1, but it has no effect. Fine steps are on only when both settings are 1 and both peers run this
code. Put the server setting in `ServerSettings.con` or type it in the server console. A listen
server (a host that also plays) needs both settings on for its own player.

A change takes effect after about 3 seconds (the 90 input lead above), without a jump.

## Console output

The channel writes these lines to stderr: `[openbf2] server handshake` (client got a welcome),
`[openbf2] fine axis steps from input N` (client switch) and `[openbf2.sv] connection N: ...`
(server side per connection).

## How to test

1. Start a server and a client from this branch. Change no setting. Join. Both consoles show the
   handshake and the fine-steps lines.
2. Set a low mouse sensitivity. Move the mouse very slowly on foot. The view follows the movement.
3. Steer a tank and a helicopter. Behaviour is normal, with no jumps.
4. Type `openbf2.fineMouse 0` on the client. After about 3 seconds, slow movement is lost again,
   with no jump. Set it to 1 again and then set `openbf2.sv.fineMouse 0` on the server: the same
   result.
5. Join a retail server with this client. The mouse works as in retail, and there is no fine-steps
   line.
6. Join this server with a retail client. The mouse works as in retail.
7. Change the map and repeat step 2.

## Limits

- Without the handshake there is no fallback other than retail steps: the two peers never guess.
- Not built and not run yet when this guide was written: treat the test list as the first check.

## In bf2cebase

- `openbf2.fineMouse` (client) and `openbf2.sv.fineMouse` (server) are both 1 by default. `openbf2.fineMouse 0` can go in `openbf2-clientsettings.con`; `OPENBF2_FINE_MOUSE=0` turns it off at start (see [the settings tutorial](bf2ce/tutorial-settings-files.md)).
- The HUD pointer is a separate feature. In bf2cebase it is on by default (`openbf2.hud.pointer.perFrame 1`).
