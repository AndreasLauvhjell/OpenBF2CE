# Tutorial: audio logic improvements

This branch is code. Some features need small data files in your mod. The files in [examples/](examples/) were
**added by this branch as examples** so you can see how they should look. They are not retail files. Nothing
is loaded from this folder.

## 1. What works with unmodified retail data

| Feature | Needs data? |
| --- | --- |
| Your own spot shout in your clean voice (`openbf2.audio.ownSpotCleanVoice`) | No. Code only. |
| Your own requests, orders and confirms in your clean voice (`openbf2.audio.ownRequestCleanVoice`) | No. Code only. The clean `No_filter` files are in the retail archives. |
| Grenade spot, sound ("incoming grenade") | No. The message `AUTO_MOODGP_incominggrenade` and its files are retail. |
| Grenade spot, chat text | Yes: the localization keys (section 4). Without them there is no text line. |
| Reload callout ("reloading") | Yes: a Radio component with `reloadMessage` on the weapon (section 2). Retail weapons have none. For your own voice also an own-voice file in the voice message file (section 3). |
| "Out of ammo" / "out of medic" on the ammo bag and medic bag | Retail ammo kit and medic kit already have `failMessage`. The bag weapons need the component files (section 2). |
| "Recharging" at the shock paddles | No. Retail has `failMessage recharging`. Off by default (`openbf2.callout.recharging`). |
| Bots keep their sender; automatic callouts are not radio spam; empty weapon sends no use callout | No. Code only (see docs/retail-fixes.md). |
| Covert reload shout (server) | The shout itself is the reload callout, so it needs section 2. The three `covertreloadshout*` settings are code only. |

## 2. Radio component files (weapons)

A weapon speaks through its `Radio` component. The component lives in a small `.tweak` file and a weapon
includes it with one line. The branch adds no data of its own; look at the example files:

- `examples/Weapons/common/radio/reload.tweak` sets `ObjectTemplate.Radio.reloadMessage AUTO_MOODGP_reloading`.
  This property exists only with this branch ([CHOSEN, not recovered]). A weapon that sets it speaks when a reload
  starts: automatic reload, reload key, or a press on an empty magazine. Each weapon speaks at most once per
  `openbf2.callout.reloadMinInterval` seconds.
- `examples/Weapons/common/radio/ammobag.tweak` and `medkit.tweak` set `failMessage` (`out_of_ammo`,
  `out_of_heal`) and `useMessage` for the packs.
- `grenade.tweak` and `smoke.tweak` set the `useMessage` of grenade weapons.
- `examples/Weapons/Handheld/example_rifle.tweak.example` shows the include line: `include ../../common/radio/reload.tweak`.

Where the files go: text files (`.con`, `.tweak`) belong in a **server** archive, such as
`openbf2_weapons_server.zip` in your mod folder, mounted after the retail `Objects_server.zip`
(client archives should hold assets only; text in a server archive wins over a client copy). Add the new
archive to your mod's `ServerArchives.con`.

## 3. Voice message file

`Sound/VoiceMessages_AutomaticallyTriggered.con` is part of retail `Common_server.zip`. The example
`examples/Sound/VoiceMessages_AutomaticallyTriggered.example.con` shows two blocks of the changed file:

- For "reloading" the second field of each `addRadioVoice` line holds the clean own-voice file. Retail leaves it
  empty, so without this change you hear the filtered radio voice for your own reload shout.
- For "incoming grenade" the third field holds the chat text key.

Copy the retail file, change the lines, and ship the copy in a server archive mounted after `Common_server.zip`.
Message order must stay the same as in the retail file, because message ids are the position in the file. Do not
add or remove messages in the middle.

## 4. Localization

`examples/Localization/English/English.utxt.example.txt` shows the three keys for the grenade callout text.
Put them in `Localization/English/English.utxt` of your mod (key, TAB, text).

## 5. Where to set the switches

- Client switches (`openbf2.callout.*`, `openbf2.audio.own*CleanVoice`, `openbf2.spot.*`): type them in the
  in-game console. They are client-local and are not saved by the game. See `examples/client-console.example.txt`.
  Whether a console script file of your own is run at client start is not verified here.
- Server switches (`openbf2.sv.*`): put them in `mods/<mod>/openbf2.con` of the dedicated server. It runs
  before Python starts. They also work over rcon after `rcon login <password>`. See `examples/server-openbf2.con.example`.

## 6. Try it

1. Add the files from section 2 to a server archive and start a server with the mod.
2. Join, take a rifle and empty the magazine. You hear "reloading" once. Type `openbf2.callout.reload 0`
   in the console, repeat: you hear nothing.
3. Press the comm rose "Spotted" key with a live grenade in front of you (`openbf2.spot.ownGrenade 1`
   lets you spot your own throw). You hear "incoming grenade". `openbf2.spot.grenadeRange 5` shortens the range.
4. On a server, `openbf2.sv.covertreloadshout 1` makes the server drop a reload shout when no friend is within
   `openbf2.sv.covertreloadshoutfriendlyradius` metres.

## 7. Vanilla servers and MD5 (read from code; not run)

- Nothing in this branch sends a new network message. The game sends no OpenBF2 channel data. A
  vanilla server sees only normal radio messages.
- A server checks content only if it has the four files `std_archive.md5`, `std_archive_mod.md5`,
  `bst_archive.md5` and `bst_archive_mod.md5`. The client then sends the MD5 of `ClientArchives.con`,
  `ServerArchives.con`, `Init.con` and `GameLogicInit.con`, and a hash over every mounted archive. A mismatch gives
  "kicking client ... for using modified data".
- Code only, with an untouched retail mod: the hashes match. The game executable itself is not hashed.
- With extra archives (sections 2 to 4) or a changed `ServerArchives.con`: a checking server kicks you.
  Servers without the md5 files do not check.
- The grenade callout uses the retail message `AUTO_MOODGP_incominggrenade`. The reload callout and the
  own-voice changes need the data above to be heard.
