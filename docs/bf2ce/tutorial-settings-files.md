# Tutorial: the settings files

bf2cebase has two optional settings files. Both are loose text files inside your mod folder. Each line is a
console command. Lines that start with `rem` are comments. Retail Battlefield 2 does not read them.

| File | Read by | When |
| --- | --- | --- |
| `mods/<mod>/settings/openbf2-serversettings.con` | dedicated server | at start, after `ServerSettings.con` |
| `mods/<mod>/settings/openbf2-clientsettings.con` | client | after `Init.con`, and again after every level load |

`<mod>` is the folder you start with `+modPath`, for example `bf2ce-base`. The files in
`mods/bf2ce-base/settings/` are examples with every line commented out except the two server lines below.
The client file wins over values typed in the console and over the `OPENBF2_*` environment variables.
A missing file is not an error. The files are not in a zip, so the content check does not see them.

## Client file: `openbf2-clientsettings.con`

Put it in the `settings` folder of the mod you start. Remove `rem ` in front of a line to use it. The value
shown is the default.

| Command | Default | What it does |
| --- | --- | --- |
| `openbf2.fineMouse 0\|1` | 1 | Finer mouse steps (1/2048). Needs a server that offers them. 0 forces the retail steps of 0.01. |
| `openbf2.rawMouse 0\|1` | 0 | Raw Input mouse instead of DirectInput. Applied at the next focus change or level load. |
| `openbf2.hud.pointer.perFrame 0\|1` | 1 | The HUD pointer moves every frame. 0 = retail, once per tick. |
| `openbf2.hud.pointer.screenPixels 0\|1` | 1 | One mouse count moves the pointer one screen pixel. 0 keeps the retail travel. |
| `openbf2.hud.pointer.speed <f>` | 1.0 | Pointer speed. |
| `openbf2.effects.bloodSync 0\|1\|2` | 2 | Blood and flinch for your hits. 0 retail (at once, on the tick position). 1 at once, on the drawn model. 2 wait for the server. |
| `openbf2.audio.directChannels 0\|1` | 1 | Music and 2D sounds skip HRTF (OpenAL Soft only). |
| `openbf2.anim.proneTransitionFix 0\|1` | 1 | No pose flash when getting up from prone. |
| `openbf2.gfx.useModShaders 0\|1` | 0 | Shader sets of the mod: day, night, or one named by the map. See [shader sets](tutorial-shader-sets.md). Used from the next level load. |
| `openbf2.gfx.lowLatency 0\|1` | 0 | Less delay from the mouse to the picture when the graphics card is the slow part (DX12). |
| `openbf2.gfx.coarseShading 0-3`, `coarseSmoke 0-3`, `coarseWater 0-3` | 0 | Coarser shading where it is hard to see (DX12, a card with variable rate shading tier 2). |
| `openbf2.gfx.hdr 0\|1` | 0 | HDR10 on a screen that has it (DX12). HDR must be on in Windows. |
| `openbf2.gfx.hdrWhite <nits>`, `hdrBrightest <nits>` | 0 | With `hdr 1`: the brightness of white and of the brightest light. 0 = what Windows and the screen say. |
| `openbf2.gfx.smokeLayers 0\|1` | 0 | No light for smoke that is hidden behind smoke (DX11, DX12, shaders of 2020 and later). |
| `openbf2.gfx.smokeCorners 0\|1` | 0 | The same smoke with less work for the card: the empty corners are not drawn. Set it before the map loads. |
| `openbf2.gfx.smokeLightMap 0\|1` | 0 | The same smoke with much less work for the card: its light is worked out once for each picture (DX11, DX12, realistic shaders of 2026). |
| `openbf2.gfx.particleFast 0\|1` | 0 | The same smoke with less work for the processor. |
| `openbf2.gfx.particleRoom 1-16` | 1 | Room for so many times more smoke in a level. Set it before the map loads. All players of a server should have the same value. |
| `openbf2.gfx.lodSteady 0\|1` | 0 | No flicker of a thing that stands exactly at a limit between two models. |
| `openbf2.gfx.hideCovered 0\|1` | 0 | Objects behind houses and hills are not drawn (DX11, DX12). |
| `openbf2.gfx.depthFirst 0\|1` | 0 | Less work for a slow graphics card with the shaders of 2026: it does not shade what is covered later. Costs a little time of the processor (DX11, DX12). Set it before the map loads. |
| `openbf2.gfx.bindless 0\|1\|2` | 0 | New, not tried in the game yet. Does something only with DX12, the speed set (`+dx12 2`) and a shader set for shader model 6: less work for the processor, same picture. 1 = textures by number, 2 = also many draws in one command. Set it before the map loads; then 1 and 2 can be changed at any time. |
| `openbf2.gfx.steadyShaders 0\|1` | 0 | 9 to 11 percent more FPS in tests on three levels. The settings file of 2026 Realistic sets 1. Does something only with DX12 and a shader set for shader model 6: less work for the graphics card, same picture. The game makes extra shaders in the background, so the gain comes after a minute or more the first time on a level. |
| `openbf2.gfx.drawLater 0\|1` | 0 | Only with DX12. 1: the game does not stop while the driver prepares a new shader. The thing is left out and appears when it is ready, so something can be missing for a moment after a level load. |
| `openbf2.gfx.autoLod 0-16` | 0 | Lighter lists for heavy models; the number is the largest error in pixels, 0.5 is good. Set it before the map loads. |
| `openbf2.gfx.autoLodTriangles <n>` | 2000 | From how many triangles a material counts as heavy. |
| `openbf2.gfx.textureFit 0\|1` | 0 | Very large textures start one step smaller when they do not fit into the memory of the card. 64 and more = this many MB, for tests. Set it before the map loads. |
| `openbf2.gfx.dx12Textures 0\|1` | 1 | DX11 and DX12 take `<texture>_dx12.dds` (BC7 and other [new formats](dx12-textures.md)) when it lies beside a texture. Set it before the map loads. |
| `openbf2.gfx.heightMaps 0\|1` | 0 | Height maps beside the textures are loaded for shaders that read them (DX11, DX12). Set it before the map loads. |
| `openbf2.renderer.pipScope 0\|1` | 0 | Only the lens of a scope zooms, not the whole screen. The weapons and the other switches: [PiP scope](../pip-scope.md). |
| `openbf2.input.spreadMouseTicks 0\|1` | 1 | Spreads mouse movement evenly over ticks. Not in the example file; the command exists. |

## Server file: `openbf2-serversettings.con`

The shipped file has two active lines:

```
openbf2.sv.netProfile openbf2
openbf2.sv.tickRate 120
```

| Command | Default (retail / openbf2 profile) | What it does |
| --- | --- | --- |
| `openbf2.sv.netProfile retail\|openbf2` | retail | Presets the values below. Retail clients can join both. |
| `openbf2.sv.tickRate 30\|60\|120` | 30 | Simulation rate. Read at start only; restart to change. Above 30, retail clients cannot join. |
| `openbf2.sv.netUpdateRate <n>` | table / 30 | Packets per second to each client. |
| `openbf2.sv.netPacketSize <bytes>` | table / 1400 | Packet size, at most 1458. |
| `openbf2.sv.netGhostsPerPacket <n>` | 40 / 255 | Objects per packet. |
| `openbf2.sv.netMaxGhosts <n>` | 1023 / 4096 | Objects per client. |
| `openbf2.sv.netScopeBudget <n>` | 20 / 0 | 0 = automatic. |
| `openbf2.sv.netViewDistanceMargin <percent>` | 0 / 0 | Extra send range. |
| `openbf2.sv.highResTimer 0\|1` | 0 / 1 | Precise Windows timer. |
| `openbf2.sv.explosionLatencyCompSoldiers 0\|1` | 0 / 1 | Lag compensation for explosions. |
| `openbf2.sv.botInputIndex 0\|1` | 0 / 1 | Spread seed of bot shots. 1 = tick * 37 + player id (each bot its own value, the client can reproduce it). 0 = retail: every bot uses the last human player's old input index. Fixes client/server disagreement on bot bullets. |
| `openbf2.sv.hitConfirmDetails 0\|1` | 0 / 1 | Hit details to the shooter. |
| `openbf2.sv.hitDetailsToOthers 0\|1` | 0 / 1 | Hit details to the other OpenBF2 clients. |
| `openbf2.sv.realShots 0\|1` | 0 / 1 | Send the server's final shot position and velocity (after spread) for ALL other shooters, players and bots, to nearby OpenBF2 clients. Fixes ghost hits from bot shots. |
| `openbf2.sv.realShotsRange <m>` | 1000 | 0 = any distance. |
| `openbf2.sv.interpMin <n>` | 0 | Floor for the client interpolation time the server rewinds to. 0 = retail. |
| `openbf2.sv.latencyCompMax <s>` | 0.3 | Longest rewind. |
| `openbf2.sv.latencyCompExtra <s>` | 0 / automatic | Seconds added to the rewind. -1 = automatic. |
| `openbf2.sv.fineMouse 0\|1` | 1 | Finer mouse steps. 0 forces the retail steps for all players. |
| `openbf2.sv.anim.proneTransitionFix 0\|1` | 0 | Prone get-up fix on the server (hit-test pose). |
| `openbf2.sv.ai.bot.reenterDelay <s>` | 15 | Seconds a bot skips the seat it just left. 0 = retail. |
| `openbf2.sv.ai.bot.weaponKeyOnce 0\|1` | 1 | A held weapon key counts once for bots. 0 = retail. |

The `openbf2` profile also sets `latencyCompExtra` automatically and the latency compensation defaults.
The table is taken from comments in the shipped file and from the code; values marked "table" depend on the
retail connection table **(unverified in play)**. The server prints each applied value to its log.

## Console commands

The same commands work in the in-game console (client) and in the server console or rcon, with the exception
that `sv.*` commands exist only in the dedicated server. Type the full name with the value.
Commands typed in the console are not saved; put them in the file.

## Environment variables and start options

| Name | Where | Effect |
| --- | --- | --- |
| `OPENBF2_FINE_MOUSE=0` | client, server | Turns finer mouse steps off at start. |
| `OPENBF2_HUD_POINTER=0` | client | Starts the client with the per-frame HUD pointer off (the default in bf2cebase is on; any other value keeps it on). |
| `OPENBF2_DIRECT_CHANNELS=0` | client | Turns direct channels off for the audio DLL. The console command sets it for you. |
| `BF2_MT=name=value,...` | client, server | Start values of `openbf2.mt.*`. See the [multithreading tutorial](tutorial-multithreading.md). |
| `ALSOFT_CONF=<path>` | client | OpenAL Soft settings file. See the [HRTF tutorial](tutorial-hrtf.md). |
| `BF2_PLUGIN_OPT=/Od` | build | Builds the x64 plugin DLLs without optimization, for debugging. The default is `/O2`. |
| `+rawMouse 1` | client start option | Raw Input mouse. The console command `openbf2.rawMouse 1` and the line in `openbf2-clientsettings.con` do the same (applied at the next focus change or level load). |
