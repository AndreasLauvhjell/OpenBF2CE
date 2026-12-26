# Picture-in-picture sniper scope (`openbf2.renderer.pipScope*`)

`[CHOSEN, not recovered]` Experimental. Not in retail Battlefield 2.

Retail zooms the whole screen when you aim down a scope. With the picture-in-picture (PiP) scope, only the lens zooms.
The world outside the scope stays at your normal field of view, and the weapon stays in your hands. The engine draws the
world a second time with a narrow camera into a square picture, and puts that picture on a disc where the scope's
eyepiece is. Each weapon that should get a lens is named in one console list. Every other weapon zooms as in retail.

Step by step: [tutorial](tutorial-pip-scope.md). Example files: [examples/pip-scope/](../examples/pip-scope/README.md).

## Multithreading is required

**The PiP scope is only playable with `openbf2.mt.*` on, which is the default.** The lens is a second picture of the world: a second cull, a second object pass and a second set of draw
calls in every frame where it shows. On one thread that cost is paid in full in the same frame as the main view.

Two switches connect the lens to the threading:

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.mt.lensRing` | 1 | The game thread culls the lens right after the main view, on the same job workers. The lens gets its own visible set, render queues, entry pool and packet, so the draw thread only draws it. This is the fast path. |
| `openbf2.mt.lensSerial` | 1 | The safe fallback. When `lensRing` cannot be used, the game thread waits for the draw while a lens shows (as `openbf2.mt.render 2`), because the lens then reads game objects inside the draw. |

`lensRing` falls back to `lensSerial` with `pipScopeCheapMain 1`, with `pipScopeMainInterval` above 1, in the expansion
pack, and when one of the `openbf2.mt` switches it needs is off. Do not set both to 0 while `openbf2.mt.render` is above
2: the lens would then read objects that the game thread is changing. `openbf2.mt.listAhead` is held at 0 while a lens
shows, because it would record the lists of the next frame while the lens has its own targets selected.

Measured with the Direct3D 9 renderer on a test build of the same code (64 bots, 2560x1440, a fixed camera, a lens with a
15 degree field of view all the time):

| Map | No lens | Lens, `lensRing` | Lens, `lensSerial` only |
| --- | --- | --- | --- |
| Fushe Pass | 1.36 ms (737 fps) | 1.73 ms (577 fps) | 4.46 ms (224 fps) |
| Dragon Valley | 1.48 ms (675 fps) | 1.92 ms (520 fps) | 4.52 ms (221 fps) |

So with threading the lens costs about 0.4 ms per frame. Without it, the frame takes about three times as long while the
lens shows. `pipScopeInterval 2` (lens picture every second frame) brought Fushe Pass from 1.73 ms to 1.65 ms.

## Direct3D 11 and 12

The lens is drawn after the world and the post-production step and before the first-person weapon. In the DX11 and DX12
renderers:

- The lens has its own colour and depth pictures, both of the lens size. The depth picture can be read by shaders. With
  the Direct3D 9 runtime the depth surface has the size of the screen, as before.
- The draw lists of the lens use the same drawing contexts as the world (`openbf2.mt.drawContexts`). The lens waits for the
  world lists that still use these contexts. The terrain, the meshes, and the water and transparent queues are split.
- `hideCovered` and `smokeLayers` work on the main view only.
- The effects of the enhanced shaders work in the lens too. Which ones do, and which are left out:
  [the lens in the page of these effects](bf2ce/dx12-enhanced.md#the-lens-of-a-picture-in-picture-scope).
- While no lens shows, no target is made, no list is added and no wait is done. The Direct3D calls of a frame are the same
  as without this feature.

`pipScopeInLens()` (`RendDX9/PipScope.h`) tells a pass whether the calling thread works on the lens. `pipScopeDisc()` gives
the place of the disc in pixels.

## Status

- Built with MSVC (x64) on 2026-12-26 with the DX11 and DX12 renderers. No result from the game with them yet. The drawing pattern (a second view with its own
  depth, lists on several contexts) is compared in a small test program: the same picture with one and with several threads.
- Client only. Nothing is sent over the network. Other players see nothing of it, and it works on any server.
- Off by default. With `openbf2.renderer.pipScope 0` the zoom is the retail one.
- Free aim, the held-breath zoom of weapon sway and suppression are not on this base. The switches that work with them
  (`pipScopeFollowAim`, `pipScopeHoldBreathZoom`, `pipScopeSuppression`) exist but have no effect here.

## Switches

All are client console commands on the `openbf2` object. They take effect at once. You can put them in
`mods/<mod>/settings/openbf2-clientsettings.con`, one per line (see the [client settings file](bf2ce/client-settings-file.md)).

### Turning it on

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScope` | 0 | 1 = a lens while you zoom with a listed weapon. 0 = retail zoom. |
| `openbf2.renderer.pipScopeWeapons` | `sasrif_fn2000=0.3` | The weapons that get a lens. Comma separated, no spaces: `name[=radius][/lod0]`. `radius` is the lens radius for that weapon as a fraction of the screen height. `/lod0` keeps the weapon's 3D model instead of its zoom model. Example: `sasrif_fn2000=0.3,usrif_m24=0.25/lod0`. |
| `openbf2.renderer.pipScopeRadius` | 0.18 | Lens radius for a listed weapon without its own radius. |
| `openbf2.renderer.pipScopeMainFov` | 0 | Field of view of the world outside the lens while zoomed, in degrees. 0 = the camera's normal one. |
| `openbf2.renderer.pipScopeMaxSize` | 2048 | Largest side of the lens picture in pixels. |
| `openbf2.renderer.pipScopeOverWeapon` | 0 | 1 = draw the lens on top of the weapon, for a scope model with opaque glass. 0 = draw it behind the weapon, so the scope tube frames it. |

### Where the lens sits

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScopeFollowModel` | 1 | 1 = the lens moves with the scope in the weapon's animations, such as firing. 0 = it stays in the middle. |
| `openbf2.renderer.pipScopeFollowDistance` | 0.1 | Metres from the eye to the eyepiece, 0.03 to 0.5. Smaller moves the lens more for the same animation. |
| `openbf2.renderer.pipScopeFollowAim` | 1 | With free aim: the lens sits where the aim is. No effect on this base. |
| `openbf2.renderer.pipScopeHoldBreathZoom` | 2 | Extra zoom of a held breath: 0 none, 1 only the lens, 2 the whole view. No effect on this base. |

### Scope shadow

A dark band at the rim of the lens that moves against your turns and steps, like the eye moving behind a real scope.

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScopeShadow` | 0 | 1 = on. |
| `openbf2.renderer.pipScopeShadowStrength` | 1 | Darkness at the rim, 0 to 1. |
| `openbf2.renderer.pipScopeShadowSize` | 0.5 | How far the band reaches in, in lens radii, 0.05 to 1. |
| `openbf2.renderer.pipScopeShadowHardness` | 0.5 | 0 = soft, 1 = hard edge. |
| `openbf2.renderer.pipScopeShadowSway` | 0.15 | Shift per turn speed (lens radii per rad/s), 0 to 2. |
| `openbf2.renderer.pipScopeShadowWalk` | 0.2 | Shift at walking speed, in lens radii, 0 to 1. |

### Lens filter

How real glass changes the picture. One small pixel shader on the lens picture. It runs only while a value is not "off".

| Switch | Off value | Range | What |
| --- | --- | --- | --- |
| `openbf2.renderer.pipScopeLensPreset` | 0 | 0 to 4 | Sets all eight below at once: 1 clean modern optic, 2 budget or old optic, 3 hazy or dusk, 4 strong (for testing). A single switch set afterwards overrides its value. |
| `openbf2.renderer.pipScopeTransmission` | 1 | 0.5 to 1 | Less light through the glass: a darker picture. |
| `openbf2.renderer.pipScopeHaze` | 0 | 0 to 0.5 | Glare: blacks turn grey. |
| `openbf2.renderer.pipScopeSaturation` | 1 | 0 to 1 | Paler colours. |
| `openbf2.renderer.pipScopeContrast` | 1 | 0.5 to 1 | A flatter picture. |
| `openbf2.renderer.pipScopeTint` | `1 1 1` | r g b | Colour cast of the coatings. |
| `openbf2.renderer.pipScopeFringe` | 0 | 0 to 3 | Colour fringes towards the rim. |
| `openbf2.renderer.pipScopeVignette` | 0 | 0 to 1 | A darker rim. |
| `openbf2.renderer.pipScopeDusk` | 0 | 0 to 1 | Darker the higher the magnification. |

### Nametags

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScopeTags` | 0 | 0 = tags stay where the normal view has them. 1 = soldier nametags over the lens move to where the lens shows the soldier, or hide when the lens does not show him. 2 = the same for every nametag and 3D icon (flags, vehicles, orders). 3 = the lens leaves the tags alone, for nametag code that draws its own copy in the lens. |

Tags keep their normal pixel size in every mode, as with the retail zoom. A tag is never drawn twice.

### Frame rate

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScopeInterval` | 1 | Draw the lens picture every Nth frame, 1 to 4. In between, the last picture is turned with the camera. |
| `openbf2.renderer.pipScopeMainInterval` | 1 | Draw the world outside the lens every Nth frame, 1 to 4. The lens, the weapon and the HUD are drawn every frame. Turns `lensRing` off. |
| `openbf2.renderer.pipScopeCheapMain` | 0 | 1 = less detail outside the lens while it shows. Turns `lensRing` off. |
| `openbf2.renderer.pipScopeCheapMainDetail` | 0.5 | With `pipScopeCheapMain`: detail and draw distance outside, 0.25 to 1. |
| `openbf2.renderer.pipScopeCheapMainGrass` | 0 | With `pipScopeCheapMain`: 1 = grass outside the lens. |
| `openbf2.renderer.pipScopeTreeDetail` | 0 | 0 = trees in the lens use the main view's near/far split, so no view rebuilds them every frame. 1 = their own split: more tree detail far away in the lens, at a large cost (Dragon Valley fell to about 28 fps in a test). |

### The world outside the lens

| Switch | Default | What |
| --- | --- | --- |
| `openbf2.renderer.pipScopeOuterBlur` | 0 | Blur outside the lens, 0 to 1. |
| `openbf2.renderer.pipScopeOuterBlurSize` | 2 | Width of that blur, 1 to 3. |
| `openbf2.renderer.pipScopeOuterDark` | 0 | Darkness outside the lens, 0 to 1. |
| `openbf2.renderer.pipScopeSuppression` | 1 | How much suppression adds. No effect on this base. |

### Written by the game

`openbf2.renderer.pipScopeZoomFov` and `openbf2.renderer.pipScopeLensRadius` are set by the game every time you zoom.
Do not set them yourself.

## The weapon

The lens only shows where the scope model lets it show. It is drawn behind the first-person weapon, so the glass of the
scope must be open (no lens texture), or you must use `pipScopeOverWeapon 1`. The F2000 (`sasrif_fn2000`) works with its
retail zoom model and is the default entry in `pipScopeWeapons`. The [example files](../examples/pip-scope/README.md) show
the zoom block of its `.tweak` file and which archive it belongs in.

## For mod and engine developers

- Game side: `Code/BF2/Game/Main/BF2Render.cpp`, `Code/BF2/Game/Main/PipScopeLink.h`,
  `Code/BF2/Game/Objects/Weapons/ZoomComponents/DefaultZoomComp.cpp` (every zoom change is reported).
- Renderer side: `Code/BF2/RendDX9/PipScope.cpp/.h` (settings, scope target, composite, lens filter),
  `Code/BF2/RendDX9/BF2Render.cpp` (`Renderer::renderPipScope`), `Code/BF2/RendDX9/RenderQueues.cpp` (lens queues and
  packet), `Code/BF2/Core/Mt/MtSwitches.h` (`lensSerial`, `lensRing`).
- Nametags: `Code/BF2/Geom/NametagManagerUpdate.inl` calls `pipScopeMapTag`. Other code can read the lens with
  `pipScopeGetLens` and the tag mode with `pipScopeGetTagsMode` (`RendDX9/PipScope.h`).
