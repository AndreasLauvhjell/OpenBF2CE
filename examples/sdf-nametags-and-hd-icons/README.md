# Example files: SDF name tags and HD 3D icons

**These files were added to this branch only as a reference, so you can see how the art is meant to look.** The build
does not use them, the game does not read them from this folder, and nothing wires them in. To use them, put them into
your own mod's client zips as described in
[docs/sdf-nametags-and-hd-icons.md](../../docs/sdf-nametags-and-hd-icons.md).

| File | What it is | Goes in (client zip, mounted as) |
| --- | --- | --- |
| `Menu/Nametag/Objects.dds` | the 64 pixel 3D icons: 32 cells of 64 x 64 pixels (2048 x 64), shown at 16 units | `Menu` |
| `Menu/Nametag/Objects2.dds` | squad leader icons for squads 7 to 9 (1024 x 64, cells 0 to 2) | `Menu` |
| `Menu/Nametag/openbf2_ranks.dds` | the HD rank strip (2048 x 64, 12 mips) | `Menu` |
| `Shaders/openbf2_nametag.fx` | the SDF name tag shader | `Shaders` |
| `preview-*.png` | the three strips on a grey background, for a quick look | not used by the game |

Rules from the tutorial that apply here: art goes into client zips only, never a `.con` in a client zip, and one path
never lives in two zips.

## Not included

- **The SDF font files** (`ingameChatFontSdf_8/_12/_16`, `.dif` and `.dds`) and the server file
  `HudElementsChat.con` are not in this folder. The glyphs of those fonts are rasterised from commercial typefaces and
  from the layout of the retail fonts, so they are not published here. The tutorial explains how to make your own.
- No retail Battlefield 2 files.

The icons and strips in this folder were drawn for this mod by its author.
