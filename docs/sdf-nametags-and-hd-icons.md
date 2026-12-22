# SDF name tags and HD 3D icons: tutorial

This branch (`delta/ce/feature/sdf-font-adoption`) is a mod feature, not a recovered retail behaviour.
Everything it adds is marked `[CHOSEN, not recovered]` in the source. It is a client feature; the dedicated server is
only involved through one `.con` file (see "Server file" below).

> **Example files.** The folder [`examples/sdf-nametags-and-hd-icons/`](../examples/sdf-nametags-and-hd-icons/README.md)
> was added to this branch **only as a reference**, so you can see how the art is meant to look. Nothing in the build or
> the game loads it from there. To use it, put the files into your own client zips as described in "Files the game
> needs". Retail art and the source typefaces are not included.

## What it does

- **SDF text.** Name tags, the distance under a control point flag, the chat list and the chat input are drawn with a
  signed-distance-field font. The text stays sharp at every resolution and gets its outline from a shader, not from
  extra glyph copies.
- **Three lanes.** Names that would cover each other move to three lanes; the farthest hide when the lanes are full.
- **Font sizes 8, 12 and 16.** Chat, kill feed and name tags can use three sizes. The rank icon in front of a name
  follows the size (units 12, 16 and 24 at 720p).
- **HD icons.** The 3D icons (soldier, vehicle, squad leader, flags, kit icons) and the rank icons can be drawn from
  64 pixel cells instead of 16 pixel cells. The shown size does not change; only the sharpness.
- **World icon scales.** All 3D icons, the flag icon, the kit icons and the markers can be scaled live, or follow the
  HUD size. Rotated icons keep their shape on screens that are not 4:3.
- **More than 64 players** can have a name tag. The flag icon stands over the highest point of the flag.
- **Squad leader icons for squads 7 to 9** come from a second strip (`Objects2.dds`).
- **Commander tag.** A friendly commander's name is yellow. When a yellow tag flashes (radio message, help call), it flashes blue instead of yellow, so the flash stays visible.

## Console commands

All commands are live and client only. Put the lines in `Settings/openbf2-clientsettings.con` of the mod to keep them.
Bool values are 0 or 1.

### Name tags: `openbf2.hud.3d.nametag.*`

| Command | Values | Meaning |
| --- | --- | --- |
| `openbf2.hud.3d.nametag.sdf` | 0 / 1 (1) | 1 = SDF name tags, 0 = the retail name tags |
| `openbf2.hud.3d.nametag.sdfFont` | path | free font override, for example `Fonts/ingameChatFontSdf_12.dif` |
| `openbf2.hud.3d.nametag.fontSize` | 8 / 12 / 16 | loads `Fonts/ingameChatFontSdf_<n>.dif` |
| `openbf2.hud.3d.nametag.textScale` | float (1) | scale of the name text with its rank icon, and of the health, armour and ammo bars |
| `openbf2.hud.3d.nametag.rankIconSize` | float | rank icon size in HUD units; 0 follows the font size |
| `openbf2.hud.3d.nametag.rankIconSquadColor` | 0 / 1 (1) | 1 = the rank icon of a squad member takes the squad colour |
| `openbf2.hud.3d.nametag.heightOffset` | float (6) | row pixels: how far the name stands above the retail place (SDF names only) |
| `openbf2.hud.3d.nametag.lanes` | 0 to 3 | 0 = off, every tag on the retail place; 1 = three lanes, a tag without a free lane is hidden; 2 = three lanes, nothing hidden, tags may overlap; 3 = no lanes, of two covering tags the farther is hidden |
| `openbf2.hud.3d.nametag.laneStep` | float | vertical distance between lanes |
| `openbf2.hud.3d.nametag.laneScaleNear` / `laneScaleMid` / `laneScaleFar` | float | name scale per distance band |
| `openbf2.hud.3d.nametag.laneHold` / `laneDwell` / `laneMargin` | float | how long a name keeps its lane, and the gap between names |

### Switches for the mod's tag changes

All four are 0/1, default 1 (the mod's look). 0 gives the retail behaviour.

| Command | 1 (default) | 0 |
| --- | --- | --- |
| `openbf2.hud.3d.nametag.commanderYellow` | the friendly commander's tag, its name in the score list and its name in the squad list are yellow | retail colours. Chat is not covered: that is `openbf2.hud.chat.commanderOnlyYellow` (hud-extras branch) |
| `openbf2.hud.3d.nametag.commanderFlashBlue` | a yellow tag flashes blue on radio and help calls | retail: flashes yellow, white if already yellow |
| `openbf2.hud.3d.nametag.extraSquadIcons` | squads 7 to 9 have their own leader icons | retail ids (squad 7 shows the vehicle drop icon, 8 and 9 none) |
| `openbf2.hud.3d.flag.heightFix` | the flag icon stands over the highest flag point; read again every 0.5 s | retail: pole height + 1 m, read once when the tag is made (applies to new tags, for example after a map change) |

Always on, no switch: the rotated icon shape on screens that are not 4:3 and the Latin-1 character lookup
are retail fixes (see [retail-fixes.md](retail-fixes.md)); the tags of more than 64 players are needed for such games.

### Icons and flags

| Command | Meaning |
| --- | --- |
| `openbf2.hud.3d.iconScale <f>` | scale of every 3D icon (1 = normal) |
| `openbf2.hud.3d.iconFollowHud <0/1>` | 1 = icons follow the HUD size when the resolution changes |
| `openbf2.hud.3d.flag.scale <f>` | scale of the flag icon |
| `openbf2.hud.3d.flag.distanceFontSize <n>` | size of the distance under a flag; 0 follows the name font, otherwise 4 to 64 |
| `openbf2.hud.3d.flag.distanceCenter <0/1>` | 1 (default) centres the distance under the flag |
| `openbf2.hud.3d.miscicons.kitScale <f>` | scale of the kit icons |
| `openbf2.hud.3d.miscicons.markerScale <f>` | scale of the markers |

### Chat and kill feed text

| Command | Meaning |
| --- | --- |
| `openbf2.hud.chatFontSize <8/12/16>` | chat list, chat input and kill feed font size (default 12) |
| `openbf2.hud.chatFontFiles <a,b,...>` | font files that have size variants |
| `openbf2.hud.font.*` | live outline and fill tuning of the SDF text (`RendDX9/RendererConsole.cpp`) |

### Relation to the PiP scope

If the PiP scope code is present, its switch `openbf2.renderer.pipScopeTags` decides how tags behave inside the scope
lens. This branch does not read it; nothing here depends on the PiP scope.

## Files the game needs

Art goes into **client** zips only. The text files go into a **server** zip. Do not put one path into two zips.
Mount each zip in `mods/<yourmod>/ClientArchives.con`, before the lines that mount the stock zips:

```
fileManager.mountArchive openbf2_nametag_shader_client.zip Shaders
fileManager.mountArchive openbf2_nametag_ranks_client.zip Menu
fileManager.mountArchive openbf2_objects_hd_client.zip Menu
fileManager.mountArchive openbf2_fonts_client.zip Fonts
```

| Zip (client unless noted) | Mounted as | Content | Needed |
| --- | --- | --- | --- |
| `openbf2_nametag_shader_client.zip` | `Shaders` | `openbf2_nametag.fx` | yes, or the name tags fall back to the retail path |
| `openbf2_fonts_client.zip` | `Fonts` | `ingameChatFontSdf_8/_12/_16.dif` and `.dds` | yes (the `_12` file is the default) |
| `openbf2_nametag_ranks_client.zip` | `Menu` | `Nametag/openbf2_ranks.dds` | optional; without it the retail rank art is used |
| `openbf2_objects_hd_client.zip` | `Menu` | `Nametag/Objects.dds` (64 pixel cells) | optional HD 3D icons |
| `openbf2_objects2_menu_client.zip` | `Menu` | `Nametag/Objects2.dds` | only for squad leader icons 7 to 9 |
| `openbf2_sdffonts_menu_server.zip` (server) | `Menu` | `HUD/HudSetup/Communication/HudElementsChat.con` | for SDF chat text |

The log shows what was found, for example `nametag-sdf: rank strip Menu/Nametag/openbf2_ranks.dds, 2048x64, 12 mips`,
or `nametag-sdf: ... missing` when the name tags fall back.

## Server file

Text files (`.con`, `.tweak`) belong to the server archive in this engine. `HudElementsChat.con` chooses the chat
fonts. The client never needs it in a client zip, and a `.con` must not be in a client zip.

## How the art is built

### Icon strips (`Objects.dds`, `Objects2.dds`)

- The layout is the retail layout: 32 cells in a row, each **16 units** wide and high (`Nametags.setTexture 32
  Menu/Nametag/Objects 0 0 16 16` in `nametags.con`).
- An HD strip keeps the same row of cells, in bigger cells. The code reads the texel scale **k = texture height /
  cell height** from the texture, so a 2048 x 64 strip has k = 4: 64 pixel cells, 16 units on screen. Use a width of
  32 x (16 x k). Other k work (2, 4, 8); keep the width exactly 32 cells.
- Cell 10 is the on-foot soldier icon, cell 0 is the bridge icon. If every soldier shows the bridge, the icon
  technique is not set (see Troubleshooting).
- `Objects2.dds` continues the same grid; squads 7, 8 and 9 use cells 0, 1 and 2.

### Rank strip (`openbf2_ranks.dds`)

- Same cell order as the retail `ranks.dds`, in bigger cells, A8R8G8B8 with a full mip chain (12 mips for 2048 x 64).
  The mips matter: the icon is shown at 12, 16 or 24 units, and without mips it shimmers.
- **Per-size rule.** The icon size follows the font size: font 8 shows the rank at 12 units, font 12 at 16 units, font 16
  at 24 units at 720p, times the screen height / 720 and `textScale`. `rankIconSize` overrides it.

### SDF fonts (`ingameChatFontSdf_<size>`)

- Each font is a pair: `.dif` (glyph table, in 1x units) plus `.dds` (the atlas, 4x bigger than the `.dif` says).
  The atlas stores a signed distance field in its alpha channel; the shader makes fill and outline from it.
- The size is the number after `Sdf_`: `_8`, `_12`, `_16`. A name that ends in `Sdf_<digits>.dif` is treated as SDF.
- Generate your own fonts with a distance-field generator: rasterise the typeface at 4x, convert each glyph to a
  distance field with a spread of a few pixels, write a `.dif` that keeps the 1x glyph boxes and metrics and a `.dds`
  with the field in alpha. Keep the typeface's licence in mind: the fonts shipped by the author of this branch are
  not included, because their glyphs come from commercial typefaces (see the example folder).

## Troubleshooting

| Symptom | Likely cause |
| --- | --- |
| Every soldier shows the bridge icon | the `nametag_vehicleIcons` technique is not selected before `drawIcons` draws |
| Name tags look like retail | `openbf2_nametag.fx` or the font is missing; look for `nametag-sdf: ... missing` in the log |
| Blocky or blurry rank icons | the strip has no mips, or its height is not a multiple of 16 |
| Chat text has no outline | `HudElementsChat.con` (server zip) is not loaded, or the font names do not end in `Sdf_<n>` |
| The chat is empty after a size change | normal: a size change rebuilds the chat rows once |
| Icons too big or too small | `openbf2.hud.3d.iconScale`, `openbf2.hud.3d.iconFollowHud` |
| Squad leader 7 to 9 shows a vehicle drop icon | `Objects2.dds` is not mounted |

## Where the code is

`Code/BF2/Geom/NameTagRenderer*.{cpp,h,inl}`, `NametagManager*.{cpp,h,inl}`, `Menu/ChatFontSize.*`,
`Menu/Font.*`, `Menu/DifFontMetadata.*`, `GeomMisc/MenuRend/QuadDrawer.cpp`, `RendDX9/Effect.cpp`. The retail fix for
rotated icons on non-4:3 screens is in [retail-fixes.md](retail-fixes.md).
