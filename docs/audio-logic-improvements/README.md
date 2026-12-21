# Audio: logic improvements (core/rf/feature/audio-logic-improvements)

This branch improves when and with which voice the game speaks its automatic radio callouts. Weapons can
shout "reloading" when a reload starts, and the medic pack and shock paddle callouts only speak when they
mean something. The comm rose "Spotted" key shouts "incoming grenade" when a live grenade is near your
crosshair. Your own spot shouts, requests, orders and confirms play in your clean voice instead of the filtered
radio file. Bots keep their own sender id, the callouts no longer use up the sender's radio allowance, and a
bot shouts "reloading" at most once per interval. A server can drop a reload shout when no friend is near
(covert reload). It is a retail-friendly (rf) branch: nothing here needs the OpenBF2 channel (event category 7),
and a vanilla client or server keeps working.

Read [TUTORIAL.md](TUTORIAL.md) for the files you need and how to try each feature.

## Console settings

Client settings (`openbf2.*`, set in the in-game console; client only, no save file):

| Command | Default | What it does |
| --- | --- | --- |
| `openbf2.callout.reload 0/1` | 1 | Your own "reloading" shout. |
| `openbf2.callout.reloadLaunchers 0/1` | 0 | The same shout for grenade launchers. |
| `openbf2.callout.reloadMinInterval <s>` | 3 | Seconds between two reload shouts of one weapon (0..60). |
| `openbf2.callout.packOnlyWhenEmpty 0/1` | 1 | "Out of ammo" / "out of medic" only when no further pack can be thrown. |
| `openbf2.callout.recharging 0/1` | 0 | The "recharging" shout of the shock paddles. |
| `openbf2.audio.ownSpotCleanVoice 0/1` | 1 | Your own spot shout in your clean voice. |
| `openbf2.audio.ownRequestCleanVoice 0/1` | 1 | Your own requests, orders and confirms in your clean voice. |
| `openbf2.spot.grenade 0/1` | 1 | Grenade spotting with the comm rose. |
| `openbf2.spot.ownGrenade 0/1` | 1 | Your own grenade can be spotted. The default lets you test alone; use 0 for normal play. |
| `openbf2.spot.grenadeLaunchers 0/1` | 0 | Launcher rounds can be spotted. |
| `openbf2.spot.grenadeRange <m>` | 20 | A grenade must be this close to your eyes (1..100). |

Server settings (dedicated server, `mods/<mod>/openbf2.con`, or rcon):

| Command | Default | What it does |
| --- | --- | --- |
| `openbf2.sv.callout.reload`, `.reloadLaunchers`, `.packOnlyWhenEmpty`, `.recharging` | as the client list | The same four switches, for bots. |
| `openbf2.sv.ai.bot.reloadShoutMinInterval <s>` | 10 | Seconds between two reload shouts of one bot (0..600; 0 = no extra limit). |
| `openbf2.sv.covertreloadshout 0/1` | 0 | The server drops a reload shout unless friends stand near the sender. |
| `openbf2.sv.covertreloadshoutfriendlyradius <m>` | 15 | Radius in metres (0..1000). |
| `openbf2.sv.covertreloadshoutminfriendlies <n>` | 1 | Living team mates needed inside the radius (0..64; 0 = never drops). |

`openbf2.callout.*` and `openbf2.sv.callout.*` change the same internal values. On a client they decide your own
soldier; on a dedicated server they decide the bots.

## What is in this branch

- Code: `RadioGLComp` (reload callout, fail callout switches, bot interval), `VoiceMessages` (clean own voice),
  `BF2HudManagerSpottedTarget` (grenade spot), `GameServer` / `GameClient` (callouts do not use the radio
  allowance, bots keep their sender, covert reload), `OpenBF2ClientConsole.cpp` (the client switches).
- New weapon property `ObjectTemplate.Radio.reloadMessage` ([CHOSEN, not recovered]; retail has none).
- Retail fixes, each with an entry in [docs/retail-fixes.md](../retail-fixes.md): bot radio callouts keep
  their sender; automatic callouts are not radio spam; an empty weapon does not send its use callout.

## Files added as examples

The folder [examples/](examples/) is **added by this branch as examples** so you can see how the files should look.
They are not retail files and the game does not load them from here. Copy what you need into your mod. See the
tutorial for the paths.

| Example | Shows |
| --- | --- |
| `examples/Weapons/common/radio/*.tweak` | Radio component files (`reloadMessage`, `failMessage`, `useMessage`). |
| `examples/Weapons/Handheld/example_rifle.tweak.example` | The one include line a weapon needs. |
| `examples/Sound/VoiceMessages_AutomaticallyTriggered.example.con` | The changed voice lines (own-voice file, text key). |
| `examples/Localization/English/English.utxt.example.txt` | The chat text keys for the grenade callout. |
| `examples/server-openbf2.con.example`, `examples/client-console.example.txt` | Setting lines. |

## Not verified

Nothing was built or run for this branch as published. The notes about vanilla servers are from reading code
(see the tutorial).
