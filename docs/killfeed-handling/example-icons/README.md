# Example kill feed icons

> These icons were **ADDED to the killfeed-handling branch only as examples**, so you can see what the kill feed icons
> look like and use them as a start. They were made by the project owner. The game does not load them from this folder.

Files (under `HUD/Texture/Ingame/Killfeed/`):

| File | Used for |
| --- | --- |
| `icon_headshot.dds` | `#HEADSHOT#` |
| `icon_vehicle_destroyed.dds` | `#VEHICLEICON#` in `HUD_TEXT_KILLFEED_VEHICLE_DESTROYED` and `HUD_CHAT_YOUDESTROYEDAVEHICLE` |
| `icon_vehicle_explosion.dds` | `#VEHICLEEXPLOSION#` / `HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION` |
| `icon_wallbang.dds` | `#WALLBANG#` |
| `icon_ricochet.dds` | `#RICOCHET#` |

All five are 64x64, uncompressed (A8R8G8B8) DDS with a full mipmap chain (7 mips).

## How to use

1. Copy the folder `HUD/Texture/Ingame/Killfeed/` from here into your mod's menu client archive (for example
   `openbf2_menu_client.zip`), keeping the same relative path. Icons are client files: every player needs them.
2. The settings in `Menu/HUD/HudSetup/OpenBF2/Killfeed.con` may name the files with `.tga`
   (for example `Ingame/Killfeed/icon_headshot.tga`); the engine falls back to the `.dds` file of the same name.
3. Check them in game with `openbf2.hud.killfeed.testlines 1`.

## Size advice

48x48 is pixel-sharp at 1440p. 64x64 is recommended if you later use a 16 px font. Keep power-of-two sizes with mipmaps.
