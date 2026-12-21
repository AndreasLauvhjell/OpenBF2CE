# Tutorial: the picture-in-picture sniper scope

Experimental. All switches and defaults: [PiP scope](pip-scope.md).

**Example files are included:** [examples/pip-scope/](../examples/pip-scope/README.md). They hold a client settings file
with the PiP switches and the zoom block of the F2000's `.tweak` file. They are documentation, not part of the build.

**You need the multithreading base.** This branch is built on `bf2ce-base`, which has it, and its `openbf2.mt.*`
switches are on by default. Keep them on. Without them the frame takes about three times as long while the lens shows.

## 1. Build and start

1. Build the client from this branch as any `bf2ce-base` client (see [building](building.md)).
2. Start the game and join a server or start a local game. The PiP scope is client only and works on any server.

## 2. Turn the lens on

1. Open the console.
2. Type `openbf2.renderer.pipScope 1` and press Enter.
3. Pick a kit with the F2000 (`sasrif_fn2000`). It is in the default weapon list.
4. Aim down the scope. The world outside stays at your normal view. Only the lens zooms.
5. To compare, type `openbf2.renderer.pipScope 0` and zoom again: that is the retail zoom.

## 3. Add a weapon

1. Find the weapon's template name, for example `usrif_m24`.
2. Type `openbf2.renderer.pipScopeWeapons sasrif_fn2000=0.3,usrif_m24=0.25` and press Enter.
   The number is the lens radius as a fraction of the screen height.
3. If the scope's glass is opaque, so the lens is hidden behind the weapon, try `openbf2.renderer.pipScopeOverWeapon 1`,
   or add `/lod0` after the radius to keep the weapon's 3D model while zoomed.

## 4. Make it look like a real scope

1. Type `openbf2.renderer.pipScopeShadow 1`. A dark band now moves at the rim when you turn and walk.
2. Type `openbf2.renderer.pipScopeLensPreset 1` for a clean modern optic, or `openbf2.renderer.pipScopeLensPreset 2` for an
   old one. `openbf2.renderer.pipScopeLensPreset 0` turns the filter off.
3. Type `openbf2.renderer.pipScopeOuterBlur 0.5` to blur the world outside the lens a little.

## 5. Nametags

1. Zoom on a friendly soldier. His nametag is over him in the lens, once.
2. Type `openbf2.renderer.pipScopeTags 0` to see the tag where the normal view has it, and `openbf2.renderer.pipScopeTags 1`
   to go back.
3. Type `openbf2.renderer.pipScopeTags 2` if flag and vehicle icons should follow the lens too.

## 6. If the frame rate drops

1. Check that threading is on: `openbf2.mt.render` should be 6 and `openbf2.mt.lensRing` 1.
2. Type `openbf2.renderer.pipScopeInterval 2`. The lens picture is then drawn every second frame.
3. Keep `openbf2.renderer.pipScopeTreeDetail 0` on maps with many trees.

## 7. Keep your settings

Put the lines you like in `mods/<mod>/settings/openbf2-clientsettings.con`, one command per line. The
[example file](../examples/pip-scope/openbf2-clientsettings.con) is a starting point.
