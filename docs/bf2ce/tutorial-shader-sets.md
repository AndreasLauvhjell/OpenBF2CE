# Tutorial: shader sets and the shader cache of a mod

> Status: written and tested outside the game (choice of the set, reading from real zip files, cache files). Built with MSVC, not run in
> the game yet. `[CHOSEN, not recovered]`: Battlefield 2 has no such feature. Off by default; off = the shaders and the order of today.

A mod can carry several sets of shaders in one zip: one for day, one for night, a default, and as many named sets as it likes. A map can ask for a
set by name. What a set does not have comes from the stock shaders of `mods/bf2` (day) or `mods/xpack` (night). Works with DX9, DX11 and DX12.

Mods that already ship their own shader zip, mounted at `Shaders`, need no change. That zip counts as stock here.

## Make a set

1. Make a zip `ShaderSets_client.zip` in the folder of your mod. Each folder in it is one set. The files have the same names as the stock files.
   Put in only the files that you changed:

   ```
   ShaderSets_client.zip
     day/RaCommon.fx
     day/TerrainShader.fx
     night/RaCommon.fx
     default/RaCommon.fx
     fog/RaCommon.fx
   ```

   A name has the letters a-z, digits, `_` and `-`, and at most 40 characters. No set is required.
2. Mount it in `ClientArchives.con` of the mod:

   ```
   rem Shader sets of this mod: one folder for each set
   fileManager.mountArchive ShaderSets_client.zip ShaderSets
   ```

3. Turn it on in `mods/<mod>/settings/openbf2-clientsettings.con`:

   ```
   rem Shader sets of this mod from ShaderSets_client.zip. 0 = off (default), 1 = on. Used from the next level load.
   openbf2.gfx.useModShaders 1
   ```

4. A map that wants its own set names it in its description file, `Levels/<map>/Info/<map>.desc`, directly below `<map>`, beside `<isnightmap>`:

   ```xml
   <shaderset>fog</shaderset>
   ```

   No line or an empty line means the normal choice. The game passes over the element when it does not know it.

## Which set a map gets

One set for each map. The first one that exists is used:

1. The set that the map names with `<shaderset>`.
2. A set with the name of the map. For a map that you do not want to change, for example the maps of `mods/bf2`.
3. `night` when the map has `<isnightmap> 1 </isnightmap>`, else `day`. With `openbf2.gfx.enhanced.nightShaders 1` and a zip of 2026 a night map gets `day` too.
4. `default`.
5. No set: the stock shaders, as without this feature.

A file that the set does not have comes from the stock shaders, never from another set. An effect of a set that does not compile is built from the stock
shaders. Nothing of this stops the game. The renderer log has one line for each step down (`BF2_RENDDX9_LOG=<file>`):

```
[shader set] map dragon_valley asks for set 'fog', which is not in ShaderSets: the next one is tried
[shader set] map dragon_valley: set 'day', 2 file(s), the rest from bf2
```

## The cache in Documents

Compiled effects are kept for each mod, renderer and set:

```
Documents\Battlefield 2\cache\<mod>\<dx9|dx11|dx12>\<set>\
Documents\Battlefield 2\cache\_shared\<dx11|dx12>\
```

- `<set>` is `day` or `night` for the stock shaders. A named set on a night map gets `-night` behind its name, because the rest comes from other files.
- `_shared` has the compiled shaders of DX11 and DX12 for all mods and sets together. They are found by their text, so two sets with the same shader
  compile it once. A store from before, `dx11-shader-cache` or `dx12-shader-cache` beside the game, is still read.
- The cache is built again when the content of a shader file changes. The date of the zip does not matter.
- The cache of retail in `Documents\Battlefield 2\mods\` is not touched. Everything in `cache` may be deleted; the next start builds it again.

## The content check of a server

- The zip is part of the check, as every mounted zip. Players need the same `ShaderSets_client.zip` as the server's files were made with. Make the
  check files of a mod with the zip mounted.
- All sets are in one zip that is always mounted. So the choice of a set never changes the check, on any map.
- `openbf2-clientsettings.con` and the `.desc` files are not part of the check. A player can turn the sets off.
- The switch cannot be in `Init.con`: the server compares that file.
- Loose folders are not read as sets. The game reads shaders from zips only while it loads a map, and only zips are checked.

## Ship compiled shaders with a mod

The store `cache\_shared\dx11` or `dx12` does not depend on the graphics card or the driver, so it can be copied to another computer. A folder
`dx11-shader-cache` or `dx12-shader-cache` beside the game is read, too. What is missing or does not fit the shader text is compiled as usual. The
effect files (`cache\<mod>\...\*.cfx`) are not worth shipping: they are cheap to make once the store is there. **(unverified)** on a second computer.
DX9 has no such store.
