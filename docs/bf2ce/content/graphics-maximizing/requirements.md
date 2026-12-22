# Content requirements: graphics maximizing

Collection: `experimental/ce/graphics-settings-expanded` (graphics settings expanded; source branch `ce/feature/graphics-maximizing`). Built on `bf2cebase-mt` (multithreading, DX9 renderer). **Not compiled or tested yet.**

## What you need

- A working BF2 1.50 install and a mod folder you start with `+modPath` (for example `mods/bf2ce-base`).
- No new game file, zip or map. Nothing is added to a zip.
- One optional text file: `mods/<mod>/settings/openbf2-graphics.con`. The example is
  [openbf2-graphics.con.example](openbf2-graphics.con.example) in this folder. Copy it, remove `.example`, set the values you want.

## Where the file goes and when it is read

- Path: `<game>/mods/<mod>/settings/openbf2-graphics.con` (the mod you start, `GSModDirectory`).
- Read at the first use and again after every level load. Console commands `openbf2.gfx.*` also work at any time.
- This is the one agreed exception to the usual two settings files (`openbf2-clientsettings.con` / `openbf2-serversettings.con`):
  graphics has its own file because the owner asked for it.
- The reader log is `openbf2-gfx.log` (in the working folder of the game, normally the game folder; environment variable `BF2_GFX_LOG` sets another path).

## What works without the file

- Everything. A missing file is not an error. With no file, or with `openbf2.gfx.enabled 0`, the game behaves exactly like vanilla.
- The file is client only. The dedicated server does not read it.

## What the file can also hold

Lines `openbf2.shadows.*` and `openbf2.physics.*` are passed to the console commands of other branches (see the example).
They do nothing when those branches are not in the build.
