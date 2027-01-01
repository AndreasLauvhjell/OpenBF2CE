// [CHOSEN, not recovered] "Enhanced" renderer switches (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
// Every new look sits behind one of these. All default to OFF (except radialFog), so the D3D9 look stays 1:1.
// Live: console `openbf2.gfx.enhanced.<name> 0|1` (hook in RendDX9/RendererConsole.cpp). At startup: environment
// BF2_GFX_ENHANCED_<NAME>=1 (names in upper case: MANYLIGHTS, SHADOWTERRAIN, SHADOWOVERGROWTH, SHADOWUNDERGROWTH, SM6, HDR,
// DOF, SOFTPARTICLES, SSAO, WATER, WATERFRESNEL, WATERGLITTER, WATERDEPTHCOLOR, HEATHAZE, HEATHAZEBARREL, POSTPOLISH, EFFECTLIGHTS, LIGHTFALLOFF, BLOOM,
// SHOCKWAVE, MIRROR, GLARE, CLOUDSHADE, SUNHAZE, VOLUMETRICFOG, RADIALFOG, WIND, SURFACE, PARALLAX, SOFTSHADOWS, WATERMIRROR, REALLIGHT, BOUNCELIGHT, EXPOSURE, FLOATSCENE, SUNMAP, TIMING). Header only, so the DLL that includes it owns the one table (all users are in RendDX9).
#pragma once
#include <atomic>
#include <cstdlib>
#include "Switch.h"

namespace bf2gfx11 {
namespace enhanced {

struct Switches {
    struct Defaults {};
    Switches();                            // the start values, with the environment variables
    explicit Switches(Defaults) {}         // the start values alone
    std::atomic<int> manyLights{0};        // more than 6 dynamic lights (tiled forward path)
    std::atomic<int> shadowTerrain{0};     // sun shadow map on terrain receivers
    std::atomic<int> shadowOvergrowth{0};  // ... on overgrowth (trees)
    std::atomic<int> shadowUndergrowth{0}; // ... on undergrowth (grass, bushes)
    std::atomic<int> sm6{1};               // 0: the zip realistic_sm6 draws with shader model 5 too (fx/Sm6Twin.h). No other zip asks
    std::atomic<int> sm6FastMath{1};       // 0: its pixel shaders are compiled with the strict rules of IEEE, as those of shader model 5. Counts for shaders that are made after the change
    std::atomic<int> hdr{0};               // float scene targets + tone mapping
    std::atomic<float> redDotGlass{0.0f};  // 0..1: a red dot sight has real glass: less light and less red come through, a weak mirror picture, a glow round the dot (openbf2_sightglass.fx)
    std::atomic<float> scopeGlass{0.0f};   // 0..1: ... and a scope that magnifies: weak tint, the rim is softer, darker and has coloured edges. The middle and the reticle do not change
    std::atomic<float> sightBlur{0.0f};    // 0..2: while the player aims the weapon gets softer from the front sight to the eye (openbf2_sightblur.fx). 1 = as a real eye
    std::atomic<int> dof{0};               // depth of field (needs depth as texture)
    std::atomic<int> softParticles{0};     // particles fade near opaque depth
    std::atomic<int> ssao{0};              // screen space ambient occlusion
    std::atomic<int> water{0};             // master for the enhanced water file (reserved; the Real-water thread reads it for the redirect order)
    std::atomic<int> waterFresnel{0};      // water: Schlick Fresnel mix (compile define OBF2_WATER_FRESNEL)
    std::atomic<int> waterGlitter{0};      // water: sun glitter on a two-scale normal (OBF2_WATER_GLITTER)
    std::atomic<int> waterDepthColor{0};   // water gets darker with its depth and ends softly on the bank (tier 2020 and up, needs water; OpenBF2_WaterDepth.hlsli)
    std::atomic<int> heatHaze{0};          // local heat haze (post pass over a scene copy)
    std::atomic<int> heatHazeBarrel{0};    // ... over hot weapon barrels (Geom/BarrelSmoke.cpp)
    std::atomic<int> heatHazeExhaust{0};   // ... behind the engines of helicopters, jets and tanks, tier 2020 and up (Geom/EnhancedAirFlow.cpp)
    std::atomic<float> heatHazeStrength{1.6f};  // ... how far all hot air moves the picture, 0.1..4. 1 = 3 pixels at 1080 lines at most
    std::atomic<int> heatHazeScreen{0};    // ... screen-wide desert haze (needs depth as texture: WAITING)
    std::atomic<int> postPolish{0};        // final polish pass over a scene copy: mild sharpen + dither (no depth, no float target needed)
    std::atomic<float> sharpness{0.0f};    // ... 0..1: how much more it sharpens, 0 = as the zip is tuned
    std::atomic<float> colourTone{1.0f};   // ... 0..1: its warm light and cool dark parts and a little more contrast (tier 2026). 0 = the colours as the scene has them
    std::atomic<int> effectLights{0};      // flash lights for explosions (many-lights path)
    std::atomic<int> weaponLights{0};      // light from the shots of ordinary weapons: the largest number at one time, nearest first, 0 = off, 256 = no limit (many-lights path)
    std::atomic<int> tracerLights{0};      // ... and from tracers
    std::atomic<int> lightFalloff{0};      // smooth inverse-square falloff in the many-lights shader
    std::atomic<int> effectLightGlow{0};   // glow sprite at flash lights (WAITING)
    std::atomic<int> lightLimit{1024};     // many lights: most lights the feed publishes (tier: 2015 = 16, 2020 = 32, 2026 = 64 or more; 1024 = no limit, old order)
    std::atomic<int> lightFadeMeters{0};   // many lights: lights fade out between 75 % and 100 % of this distance from the camera (0 = no distance fade)
    std::atomic<int> bloom{0};             // soft bloom in one post pass over a scene copy (tier 2015 and up, no float target needed)
    std::atomic<int> shockwave{0};         // explosion shock wave ring (post pass, tier 2020 and up)
    std::atomic<float> shockwaveStrength{1.6f};  // ... how far it moves the picture, 0.1..4. 1 = 24 times the real bend
    std::atomic<int> mirror{0};            // clearer reflections on vehicles, windows and metal (tier 2020 and up; houses also need manyLights)
    std::atomic<int> cloudShade{0};        // slow shadows of clouds on ground, houses, trees, grass, vehicles, soldiers (tier 2020 and up, not on xpack maps)
    std::atomic<int> sunHaze{0};           // the fog is a little warmer towards the sun and cooler away from it (tier 2020 and up, needs depth as texture)
    std::atomic<int> volumetricFog{0};     // light, shade and beams in the fog; the amount of fog stays (tier 2020 and up, needs depth as texture)
    std::atomic<int> radialFog{1};         // ON by default (owner, 2026-12-23). Fog by the real distance to the camera, so nobody sees farther at the sides of the picture (only with the zips of 2026)
    std::atomic<float> radialFogStrength{1.0f}; // ... 1 = as much fog at the side as in the middle at the same distance, up to 3 = more at the side. The middle of the picture never changes. Not below 1: the fog must not get weaker
    std::atomic<int> lampFog{0};           // lamps, flashes and explosions light the air round them (only with the zip "2026 realistic", needs manyLights and volumetricFog)
    std::atomic<int> wind{0};              // gusts that move over grass and trees; trunks bend with the leaves (tier 2015 and up)
    std::atomic<float> windTime{-1.0f};    // ... shared time in seconds, 0..512, written by the game from the world tick; below 0 = never written
    std::atomic<int> surface{0};           // roughness and metal shape the sun highlight of houses and vehicles (tier 2020 and up)
    std::atomic<float> surfaceRoughness{0.0f};  // ... one value for every material in place of the table (Geom/EnhancedSurface.h), for tests; 0 = use the table
    std::atomic<float> surfaceMetal{0.0f};      // ... 0..1, same
    std::atomic<int> parallax{0};          // depth in flat walls from height maps (tier 2020 and up). The height maps are loaded with a level: turn it on before
    std::atomic<int> roundEnds{0};         // flat ends of sandbag walls get the light of a round sack, from a table in an archive. Read when a level loads
    std::atomic<int> modelNormals{0};      // normal maps for hand weapons and wrecks that do not name one, from a table in an archive. Read when a model loads: turn it on before the level
    std::atomic<float> parallaxStrength{1.0f};  // ... 1 = the height that the table gives, 0..4
    std::atomic<float> parallaxShadow{0.8f};    // ... how dark the small shadows in the relief are, 0..1 (only with the zip "2026 realistic")
    std::atomic<float> groundRelief{0.0f};      // ground and roads: the part of all made-up shape that is shown (height maps, closeDetail, stones lit from the picture, stronger contrast), 0..1. 0 = the plain picture of the game
    std::atomic<int> softShadows{0};       // edges of sun shadows on ground and houses get wider with the distance to the thing that throws them (tier 2020 and up)
    std::atomic<float> softShadowsStrength{1.0f};  // ... 1 = the width in OpenBF2_Strength.fxh, 0..2
    std::atomic<int> waterMirror{0};       // calm water mirrors what stands on its banks and is in the picture (tier 2020 and up, needs water)
    std::atomic<float> waterFoam{0.0f};            // 0..1, waves that break on the shore (needs water 1; OpenBF2_WaterFoam.hlsli)
    std::atomic<float> waterMirrorStrength{1.0f};  // ... 0..1
    std::atomic<int> realLight{0};         // sun and sky light of the real weather of each map (only with the zip "2026 realistic", not on xpack maps)
    std::atomic<float> realLightStrength{1.0f};    // ... 0..1, part of the way from the light of the original game
    std::atomic<float> realLightContrast{1.5f};    // ... from light to picture. 1.0 = the plain eye, 1.8 = slide film; higher = darker shade
    std::atomic<float> crownShade{1.0f};   // ... 0..1: leaves inside and under the crown of a tree are darker than those on the outside
    std::atomic<int> skyDirection{0};      // the sky is not the same on all sides: brighter round the sun, whiter low down (only with realLight 1)
    std::atomic<int> bumpLight{0};         // bricks, vehicles and soldiers in the shade get their light from where it really comes (only with realLight 1 and the .bounce file of the level)
    std::atomic<int> bounceFine{0};        // the light worked out beforehand has points every 0.5 to 1 m near houses (file NAME.bounce2, without it NAME.bounce). Changes at once
    std::atomic<int> bounceSky{0};         // ... with these finer points: a better rule for the light of a sky that is partly hidden (OpenBF2_BounceMap.hlsli). Changes at once
    std::atomic<int> bounceDirections{0};  // ... with these finer points: more numbers for the direction of the light that comes back (file NAME.bounce3 in place of NAME.bounce2). Always uses the rule of bounceSky, the file is fitted to it. Changes at once
    std::atomic<int> compute{0};           // some steps of our passes run as compute shaders: only for speed, the picture stays the same (Direct3D 12 only, zips of 2020 and up; RendDX9/EnhancedCompute.inl). Changes at once
    std::atomic<int> globalLight{1};       // light of sky, ground and walls worked out beforehand (files NAME.bounce, .bounce2, .groundlight and the blue of the new light maps). 0 = these files are not used, for weak cards. Changes at once
    std::atomic<int> groundShadows{0};     // sharp sun shadows of houses and trees on the ground and on what stands there, from a file of the level (only with the zips of 2026)
    std::atomic<int> farShade{0};          // beyond the sun map, plants and things without a light map read NAME.sunshade of the level ("2026 realistic")
    std::atomic<int> objectLight{0};       // new light maps for walls, roofs and bridges, from files of the level (only with the zip "2026 realistic"). Read when a level loads
    std::atomic<int> tracedLamps{0};       // night levels, 2026 realistic: the lamps in those light maps are the traced ones, with their housings. 0 = those of the original light maps
    std::atomic<int> lightMapDetail{0};    // ... and groundShadows: 0 = as in the files, 1 = half and 2 = a quarter of the texels in each direction, so 1/4 and 1/16 of the memory. Walls: read when a level loads
    std::atomic<int> sunMap{0};            // one picture of the still world seen from the sun: sharp sun shadows on walls, floors, ground and things near the camera (only with the zips of 2026)
    std::atomic<int> hillShade{0};         // hills and mountains keep the sun off soldiers, vehicles, aircraft, trees, smoke and fog (only with the zips of 2026)
    std::atomic<int> sunMapSize{4096};     // ... texels on a side: 2048, 4096 or 8192 (9, 5 or 2 cm for each texel)
    std::atomic<int> ownHandShadow{0};     // ... your own hands and weapon in the first-person view throw a shadow in them too. The original game leaves them out
    std::atomic<int> thingShadows{0};      // ... and two more pictures with soldiers and vehicles, made in each frame: handles and hatches throw a shadow on the vehicle itself, 0.6 cm for each texel near the camera
    std::atomic<int> sunMapQuick{1};       // ... only for speed, the picture on the screen stays the same: places with nothing near are found with one read, and only the part with soldiers and vehicles is made new
    std::atomic<int> ownBodyShadow{0};     // ... in the first-person view the whole body of your own soldier throws a shadow in the pictures with soldiers and vehicles (thingShadows 1). Hands and weapon stay out, as ownHandShadow says. The original game leaves your own shadow out
    std::atomic<int> lampShadow{0};        // walls stop the light of lamps and fires: the most lights with a shadow picture, -1 = no limit, 0 = off (only with the zips of 2026, needs manyLights)
    std::atomic<int> lampShadowSoft{0};    // ... 1 = with an edge as soft as the light is wide, 2 = the same with half of the reads, sharp for explosions and shots
    std::atomic<int> lampShadowQuick{0};   // ... explosions, shots, rockets and fires too, at once: the most new pictures in one frame, -1 = no limit, 0 = off (needs lampShadow)
    std::atomic<int> lampShadowMoving{0};  // ... soldiers and vehicles too: the most lights that they throw a shadow of, -1 = no limit, 0 = off
    std::atomic<float> lampContact{0.0f};  // the last half metre of those shadows, from the picture of the frame before: boots, wheels and kerbs (only with a zip of 2026). 0 = off, 1 = full
    std::atomic<int> lampShadowSize{256};  // ... texels on each of the six sides of a picture: 128, 256 or 512
    std::atomic<int> bounceLight{0};       // light from one surface to the next, corners, short sun shadows of grass and small things (only with the zip "2026 realistic" and realLight 1; takes the place of ssao)
    std::atomic<float> bounceLightStrength{1.0f};  // ... 0..1
    std::atomic<int> grassShade{1};        // ssao and bounceLight: 0 = grass throws no shade, 1 = only a short shadow of the sun (bounceLight), 2 = it also darkens the ground as a wall does (dark lines)
    std::atomic<float> waterWake{0.0f};            // 0..1: boats leave foam and bow waves on the water (needs water 1; Geom/EnhancedWake.h, OpenBF2_WaterWake.hlsli)
    std::atomic<int> smokeEffects{1};              // 0/1: one switch for all smoke. 0 = every switch from here to smokeAir that belongs to smoke, and softParticles, counts as off. They keep their values (smokeNow)
    std::atomic<int> smokeLight{1};                // 0/1: smoke and dust are lit as balls by the sun, the sky and the walls round them, with the shade of houses. 0 = the light of the original game
    std::atomic<int> smokeLamps{1};                // 0/1: lamps, fires and explosions light smoke and dust (needs manyLights)
    std::atomic<int> smokeBlown{1};                // 0/1: rotors and jets blow smoke and dust aside, 2026 realistic (needs wind)
    std::atomic<float> wheelDust{0.0f};            // 0..1: dust of wheels and tracks looks like a cloud and not like round pictures, 2026 realistic (OpenBF2_WheelDust.hlsli)
    std::atomic<float> smokeShape{0.0f};           // 0..1: the same for large smoke (smoke grenades, smoke launchers, wrecks). It hides as much as before
    std::atomic<int> smokeLightFast{0};           // 0..2: only for speed. 1 = the light of lamps, fires and explosions on smoke and dust is worked out at five places of each picture (one in "2026 faithful"), not in each pixel. 2 = the
                                                  // shade of houses in the smoke and the light of sky and walls too, "2026 realistic" (else as 1). Needs effects on High
    std::atomic<int> sixWaySmoke{0};              // 0/1: smoke with the light pictures X_6a.dds and X_6b.dds gets light and shade on its lumps from the real direction of the light, 2026 realistic
                                                  // (Geom/ParticleSystem/SixWayPictures.h, tools/gfx11/six-way-smoke). It hides as much as before. Read when a level loads
    std::atomic<float> barrelGlow{0.0f};           // 0..1: the metal of a barrel that is too hot glows dull red in the dark, both zips of 2026 (Geom/BarrelSmoke.h). The original has none
    std::atomic<float> bulletWake{0.0f};           // 0..4: the trail that your own bullets leave in the air for a third of a second, tier 2020+ (Geom/BulletWakes.h, openbf2_air.fx). 1 = as calculated
    std::atomic<float> groundHeat{0.0f};           // 0..4: the air over ground in the sun trembles, by the height of the sun and the clouds of the map. 1 = as calculated: it shows in a scope
    std::atomic<float> heatMirage{0.0f};           // 0..1: hot flat ground far away shows the sky, as water on a road
    std::atomic<float> barrelSmoke{0.0f};          // 0..1: a thin line of smoke from the barrel of an overheated weapon, both zips of 2026 (Geom/BarrelSmoke.h). The original has none
    std::atomic<float> smokeShade{0.0f};           // 0..1: smoke and dust throw a soft shadow of the sun, 2 = as dark as calculated. Part of bounceLight, 2026 realistic (Geom/EnhancedSmokeShade.h)
    std::atomic<float> smokeAir{0.0f};             // 0..1: dark rays in the fog and dust behind smoke, away from the sun. Part of volumetricFog, 2026 realistic (Geom/EnhancedSmokeShade.h)
    // How exactly four costly effects are worked out, only with the zip "2026 realistic" (sunShadowDetail: both of 2026). 0 = cheapest, 1 = cheaper, 2 = as before these switches, 3 = finer, for cards to come.
    std::atomic<int> fogDetail{2};                 // volumetricFog and godRays: steps along the way of the light
    std::atomic<int> bounceDetail{2};              // bounceLight: places that are looked at. 0 also leaves out the shade of grass on the ground close by
    std::atomic<int> sunShadowDetail{2};           // sunMap and thingShadows: 1 = four reads and no wider edge from about 60 m on, 0 = everywhere. 3 = 2
    std::atomic<int> mirrorDetail{2};              // streetMirror and localMirror: steps of the ray and corrections. 0 = also no street in dull surfaces
    std::atomic<float> vehicleShade{0.0f};         // 0..1: the ground under and beside a vehicle gets less light of the sky. Part of bounceLight, 2026 realistic (Geom/EnhancedVehicleShade.h)
    std::atomic<int> grassShape{0};        // grass: eight shapes for each tuft and scattered places, so that no polygons and rows show. The same number of tufts and triangles, the same height (Geom/EnhancedGrass.h)
    std::atomic<int> grassTufts{0};        // grass: free-standing tufts in place of the wide cards. The same area of grass, the same height and places (tier 2020 and up, Geom/EnhancedGrassTufts.h)
    std::atomic<float> grassBlend{0.0f};           // ... the foot of the grass gets the colour of the ground, and its shade goes with the height, not with each card (tier 2020 and up). 0 = off, 1 = full
    std::atomic<int> groundTiling{0};      // the ground without a pattern that repeats: textures of the list common/groundpattern.csv are moved in cells, large light and dark patches, ragged edges between layers (tier 2020 and up)
    std::atomic<float> farRelief{0.0f};            // 0..1: gullies on slopes and mountains far away, also on the hills round the level. Only light (tier 2020 and up)
    std::atomic<float> rockRelief{0.0f};           // 0..2: light and shade on the stones of rock, from the far map of the level. Only light, the shape of the ground stays (tier 2020 and up)
    std::atomic<float> flameLight{0.0f};           // the flames of the map light what is round them and flicker as their pictures do. 1 = the usual strength, 0..4 (only with a zip of 2026, needs manyLights)
    std::atomic<float> realFlash{0.0f};            // shots, explosions and launches give as much light, for as long and in the colour, as real ones (Geom/EnhancedRealFlash.h). 1 = the usual strength, 0..4 (only with a zip of 2026, needs manyLights)
    std::atomic<float> flashFade{1.0f};            // ... the explosion of a wreck (e_vexp_*_2nd) flashes longer, then its light fades slowly. All others keep their times. 0 = this one too, 0..2 (needs realFlash)
    std::atomic<int> fireSize{1};                 // the light of flames, shots and explosions has the size of the flame. 0 = each is a ball of 1 m, to compare (needs flameLight or realFlash)
    std::atomic<int> vanillaLightGlow{1};          // the bright card that the original game (vanilla) hangs at each lamp of the map. 0 = it is not drawn, the light on the walls stays
    std::atomic<float> vanillaLightGlowReach{1.0f};      // ... that card is seen this many times farther away, 1 = as in the original, 1..8
    std::atomic<int> nightShaders{0};      // night levels (Devils Perch, Leviathan, Night Flight) get the shaders of the day, which know the light of a night (only with a zip of 2026, Geom/EnhancedNight.h). Read when a level loads
    std::atomic<float> nightBounce{0.0f};          // night levels, 2026 realistic: light of the lamps that ground and walls throw back (file .bounce2 of the level). It adds at most this many times the light that a place has already, 0 = off
    std::atomic<float> moonLight{0.0f};            // night levels, 2026 realistic: weak light of the moon with shadows, part of what the moon of the level gives (Geom/EnhancedMoon.h). 0 = off, as in the original. Needs sunMap
    std::atomic<float> lampSeen{0.0f};             // night levels, 2026 realistic with lampFog: each lamp has a point of light, and that point and its glow are seen up to this many times the distance of the fog, 1..2. 0 = no point, the glow ends with the fog
    std::atomic<int> lampSilhouettes{0};           // night levels, 2026 realistic with lampFog: a soldier or a vehicle that the fog hides is a dark shape when a lamp shines behind it. 0 = it stays hidden
    std::atomic<float> nightSky{1.0f};             // night levels, 2026 realistic: part of the even light of the sky that is left on all surfaces, and of the sky, the fog and the water, 0.02..1. 1 = as in the original. Not with night vision
    std::atomic<float> backgroundLight{1.0f};      // 2026 realistic: light that comes from nowhere, 0..1. By day the least light in a house, at night the even light that the light maps have where no sky is seen. 0 = only sun, moon, sky, lamps and what they send back. Needs the light files of the level
    std::atomic<int> nightVision{0};               // night vision goggles as real ones are: one colour, halos round lamps, grain in the dark, gain that turns itself down. 1 = green, 2 = white phosphor, 0 = the original (only with a zip of 2026)
    std::atomic<int> lampDirection{0};     // the lamps of the map light forward in a wide cone, farther than in the original, and not the wall behind them (only with a zip of 2026, needs manyLights)
    std::atomic<float> steepColour{0.0f};          // 0..1: the colour map is pulled out on steep ground; there it is read wider along the slope, and the textures draw the rock (tier 2020 and up)
    std::atomic<float> wetGround{0.0f};            // 0..1: puddles mirror the sky and the houses, the mud round them is dark and wet. Ground layers that have an environment map (tier 2020 and up)
    std::atomic<int> exposure{0};          // the eye gets used to dark and bright places (only with the zip "2026 realistic" and realLight 1)
    std::atomic<float> exposureStrength{1.0f};     // ... 0..1
    std::atomic<float> skyShine{0.0f};             // the sky shows in roads, metal and walls at a flat angle (only with realLight). 0 = off, 1 = as in nature
    std::atomic<float> streetMirror{0.0f};         // ... and the houses and things of the street show there too, instead of the sky (needs skyShine). 0 = off, 1 = as in nature
    std::atomic<float> realGloss{0.0f};            // vehicles, weapons and crates have one mirror by their roughness and metal, in place of the picture of the surroundings and skyShine on them (only with the zip "2026 realistic" and realLight 1; surface 1 for the right roughness). 0 = off, 1 = on
    std::atomic<float> specularAA{0.0f};           // no glittering pixels on metal, glass, walls and water far away: where bumps are smaller than a pixel the surface counts as rougher. 0 = off, 1 = full
    std::atomic<int> godRays{0};                   // sun shafts in the dust of the air: finer steps, thicker dust on maps with thick air, stronger in dark places, shade of vehicles. Needs volumetricFog
    std::atomic<int> localMirror{0};               // ... and pictures of the surroundings made beforehand for about a hundred places of the level (Geom/EnhancedMirrors.h)
    std::atomic<int> skyMirror{0};                 // glass, metal, water and puddles mirror the sky with the clouds that stand there now, in place of the reflection maps of the original game (Geom/EnhancedSkyPicture.h)
    std::atomic<float> closeDetail{0.0f};          // walls, ground, vehicles and weapons close to the eye get fine grains where the texture is too coarse for the screen. 0 = off, 1 = full
    std::atomic<float> skyDetail{0.0f};            // the clouds of the sky picture get fine, torn edges. 0 = off, 1 = full
    std::atomic<float> handShade{0.0f};            // the weapon in your hands (or the frame of the cockpit) throws shadows on itself and on the hands (only with the zip "2026 realistic"). 0 = off, 1 = as traced
    std::atomic<float> localExposure{0.0f};        // ... each part of the picture for itself: a dark room and the sunny street outside its door show at the same time. 0 = off, 1 = as tuned
    std::atomic<float> clearAir{0.0f};             // 0..1: 1 = dust in the open air is only as thick as the light of the sun on the level says, no veil over near shade. Needs volumetricFog
    std::atomic<float> localExposureIndoors{0.0f}; // ... 1 = common shade is made lighter only while the player is in a house or in the shade under a roof, 0 = everywhere
    std::atomic<int> glare{0};             // the sun is a real, very bright disc, and light that is too bright for the screen spreads as in the eye (only with the zip "2026 realistic"; takes the place of bloom)
    std::atomic<float> glareStrength{1.0f};        // ... 1 = as measured for the eye, 0..2
    std::atomic<int> depthLift{0};         // less flicker where a window frame, a sign or dirt lies on a wall (tier 2020 and up). Read when a level loads; off works at once
    std::atomic<int> lodFade{0};           // houses and vehicles change softly to their simpler mesh and back, in 0.3 seconds, and keep the same shading at each distance (only with a zip of 2026)
    std::atomic<int> timing{0};            // writes how long the graphics card needs for each pass into the renderer log, once per second
    std::atomic<int> temporalAA{0};        // smooth edges over time (openbf2_taa.fx)
    std::atomic<float> temporalScale{1.0f};     // ... size of the world picture, 0.5..1 of the width and height of the screen. Below 1 the frames together make a full-size picture; HUD and text always have full size
    std::atomic<int> fsr{0};               // smooth edges over time by FSR in place of temporalAA (Platform/Gfx11/d9/D9Upscale.h), DX12 only. In the console: amdFsr and thirdPartyFsr. 0 off, 1 (amdFsr) FSR 4.1 when AMD's library lies beside the game and the card can run it, else FSR 3.1; 2 (thirdPartyFsr) always the built-in FSR 3.1. Needs the 2026 zip (it holds the shaders of 3.1)
    std::atomic<int> fsrMode{1};           // ... size of the world picture that FSR makes the full-size picture from: 0 full size, 1 Quality (67 % of the width and height), 2 Balanced (59 %), 3 Performance (50 %). HUD and text keep full size
    std::atomic<float> fsrTextureDetail{0.0f}; // ... 0..1, for modes 1 to 3: textures sharper by this many steps than at full size. 0 = as at full size; AMD advises 1, which can make leaves and wires flicker
    std::atomic<float> fsrSharpness{0.5f};      // ... 0..1, how much FSR sharpens afterwards
    std::atomic<int> floatScene{0};        // the scene is drawn into a float target, so light above white is not lost before `exposure`. Read when the render path starts: set it at startup
};

inline int envFlag(const char* name) {
    const char* v = std::getenv(name);
    return (v && v[0] && v[0] != '0') ? 1 : 0;
}

inline int envInt(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return (v && v[0]) ? std::atoi(v) : fallback;
}

inline float envFloat(const char* name, float fallback) {
    const char* v = std::getenv(name);
    return (v && v[0]) ? static_cast<float>(std::atof(v)) : fallback;
}

inline Switches::Switches() {
    manyLights = envFlag("BF2_GFX_ENHANCED_MANYLIGHTS");
    shadowTerrain = envFlag("BF2_GFX_ENHANCED_SHADOWTERRAIN");
    shadowOvergrowth = envFlag("BF2_GFX_ENHANCED_SHADOWOVERGROWTH");
    shadowUndergrowth = envFlag("BF2_GFX_ENHANCED_SHADOWUNDERGROWTH");
    sm6 = envInt("BF2_GFX_ENHANCED_SM6", 1) != 0 ? 1 : 0;
    sm6FastMath = envInt("BF2_GFX_ENHANCED_SM6FASTMATH", 1) != 0 ? 1 : 0;
    hdr = envFlag("BF2_GFX_ENHANCED_HDR");
    redDotGlass = envFloat("BF2_GFX_ENHANCED_REDDOTGLASS", 0.0f);
    scopeGlass = envFloat("BF2_GFX_ENHANCED_SCOPEGLASS", 0.0f);
    sightBlur = envFloat("BF2_GFX_ENHANCED_SIGHTBLUR", 0.0f);
    dof = envFlag("BF2_GFX_ENHANCED_DOF");
    softParticles = envFlag("BF2_GFX_ENHANCED_SOFTPARTICLES");
    ssao = envFlag("BF2_GFX_ENHANCED_SSAO");
    water = envFlag("BF2_GFX_ENHANCED_WATER");
    waterFresnel = envFlag("BF2_GFX_ENHANCED_WATERFRESNEL");
    waterGlitter = envFlag("BF2_GFX_ENHANCED_WATERGLITTER");
    waterDepthColor = envFlag("BF2_GFX_ENHANCED_WATERDEPTHCOLOR");
    heatHaze = envFlag("BF2_GFX_ENHANCED_HEATHAZE");
    heatHazeBarrel = envFlag("BF2_GFX_ENHANCED_HEATHAZEBARREL");
    heatHazeExhaust = envFlag("BF2_GFX_ENHANCED_HEATHAZEEXHAUST");
    heatHazeStrength = envFloat("BF2_GFX_ENHANCED_HEATHAZESTRENGTH", 1.6f);
    heatHazeScreen = envFlag("BF2_GFX_ENHANCED_HEATHAZESCREEN");
    postPolish = envFlag("BF2_GFX_ENHANCED_POSTPOLISH");
    sharpness = envFloat("BF2_GFX_ENHANCED_SHARPNESS", 0.0f);
    colourTone = envFloat("BF2_GFX_ENHANCED_COLOURTONE", 1.0f);
    effectLights = envFlag("BF2_GFX_ENHANCED_EFFECTLIGHTS");
    weaponLights = envInt("BF2_GFX_ENHANCED_WEAPONLIGHTS", 0);
    tracerLights = envInt("BF2_GFX_ENHANCED_TRACERLIGHTS", 0);
    lightFalloff = envFlag("BF2_GFX_ENHANCED_LIGHTFALLOFF");
    effectLightGlow = envFlag("BF2_GFX_ENHANCED_EFFECTLIGHTGLOW");
    lightLimit = envInt("BF2_GFX_ENHANCED_LIGHTLIMIT", 1024);
    lightFadeMeters = envInt("BF2_GFX_ENHANCED_LIGHTFADEMETERS", 0);
    shockwave = envFlag("BF2_GFX_ENHANCED_SHOCKWAVE");
    shockwaveStrength = envFloat("BF2_GFX_ENHANCED_SHOCKWAVESTRENGTH", 1.6f);
    mirror = envFlag("BF2_GFX_ENHANCED_MIRROR");
    bloom = envFlag("BF2_GFX_ENHANCED_BLOOM");
    cloudShade = envFlag("BF2_GFX_ENHANCED_CLOUDSHADE");
    sunHaze = envFlag("BF2_GFX_ENHANCED_SUNHAZE");
    volumetricFog = envFlag("BF2_GFX_ENHANCED_VOLUMETRICFOG");
    radialFog = envInt("BF2_GFX_ENHANCED_RADIALFOG", 1);
    radialFogStrength = envFloat("BF2_GFX_ENHANCED_RADIALFOGSTRENGTH", 1.0f);
    lampFog = envFlag("BF2_GFX_ENHANCED_LAMPFOG");
    flameLight = envFloat("BF2_GFX_ENHANCED_FLAMELIGHT", 0.0f);
    vanillaLightGlow = envInt("BF2_GFX_ENHANCED_VANILLALIGHTGLOW", 1);
    vanillaLightGlowReach = envFloat("BF2_GFX_ENHANCED_VANILLALIGHTGLOWREACH", 1.0f);
    realFlash = envFloat("BF2_GFX_ENHANCED_REALFLASH", 0.0f);
    flashFade = envFloat("BF2_GFX_ENHANCED_FLASHFADE", 1.0f);
    fireSize = envInt("BF2_GFX_ENHANCED_FIRESIZE", 1);
    lampDirection = envFlag("BF2_GFX_ENHANCED_LAMPDIRECTION");
    nightShaders = envFlag("BF2_GFX_ENHANCED_NIGHTSHADERS");
    nightBounce = envFloat("BF2_GFX_ENHANCED_NIGHTBOUNCE", 0.0f);
    moonLight = envFloat("BF2_GFX_ENHANCED_MOONLIGHT", 0.0f);
    lampSeen = envFloat("BF2_GFX_ENHANCED_LAMPSEEN", 0.0f);
    lampSilhouettes = envFlag("BF2_GFX_ENHANCED_LAMPSILHOUETTES");
    nightSky = envFloat("BF2_GFX_ENHANCED_NIGHTSKY", 1.0f);
    backgroundLight = envFloat("BF2_GFX_ENHANCED_BACKGROUNDLIGHT", 1.0f);
    nightVision = envInt("BF2_GFX_ENHANCED_NIGHTVISION", 0);
    wind = envFlag("BF2_GFX_ENHANCED_WIND");
    surface = envFlag("BF2_GFX_ENHANCED_SURFACE");
    surfaceRoughness = envFloat("BF2_GFX_ENHANCED_SURFACEROUGHNESS", 0.0f);
    surfaceMetal = envFloat("BF2_GFX_ENHANCED_SURFACEMETAL", 0.0f);
    parallax = envFlag("BF2_GFX_ENHANCED_PARALLAX");
    roundEnds = envFlag("BF2_GFX_ENHANCED_ROUNDENDS");
    modelNormals = envFlag("BF2_GFX_ENHANCED_MODELNORMALS");
    parallaxStrength = envFloat("BF2_GFX_ENHANCED_PARALLAXSTRENGTH", 1.0f);
    parallaxShadow = envFloat("BF2_GFX_ENHANCED_PARALLAXSHADOW", 0.8f);
    groundRelief = envFloat("BF2_GFX_ENHANCED_GROUNDRELIEF", 0.0f);
    softShadows = envFlag("BF2_GFX_ENHANCED_SOFTSHADOWS");
    softShadowsStrength = envFloat("BF2_GFX_ENHANCED_SOFTSHADOWSSTRENGTH", 1.0f);
    waterMirror = envFlag("BF2_GFX_ENHANCED_WATERMIRROR");
    waterFoam = envFloat("BF2_GFX_ENHANCED_WATERFOAM", 0.0f);
    waterMirrorStrength = envFloat("BF2_GFX_ENHANCED_WATERMIRRORSTRENGTH", 1.0f);
    realLight = envFlag("BF2_GFX_ENHANCED_REALLIGHT");
    skyDirection = envFlag("BF2_GFX_ENHANCED_SKYDIRECTION");
    bumpLight = envFlag("BF2_GFX_ENHANCED_BUMPLIGHT");
    bounceFine = envFlag("BF2_GFX_ENHANCED_BOUNCEFINE");
    bounceSky = envFlag("BF2_GFX_ENHANCED_BOUNCESKY");
    bounceDirections = envFlag("BF2_GFX_ENHANCED_BOUNCEDIRECTIONS");
    compute = envFlag("BF2_GFX_ENHANCED_COMPUTE");
    globalLight = envInt("BF2_GFX_ENHANCED_GLOBALLIGHT", 1);
    groundShadows = envFlag("BF2_GFX_ENHANCED_GROUNDSHADOWS");
    farShade = envFlag("BF2_GFX_ENHANCED_FARSHADE");
    objectLight = envFlag("BF2_GFX_ENHANCED_OBJECTLIGHT");
    tracedLamps = envFlag("BF2_GFX_ENHANCED_TRACEDLAMPS");
    lightMapDetail = envInt("BF2_GFX_ENHANCED_LIGHTMAPDETAIL", 0);
    realLightStrength = envFloat("BF2_GFX_ENHANCED_REALLIGHTSTRENGTH", 1.0f);
    realLightContrast = envFloat("BF2_GFX_ENHANCED_REALLIGHTCONTRAST", 1.5f);
    crownShade = envFloat("BF2_GFX_ENHANCED_CROWNSHADE", 1.0f);
    glare = envFlag("BF2_GFX_ENHANCED_GLARE");
    glareStrength = envFloat("BF2_GFX_ENHANCED_GLARESTRENGTH", 1.0f);
    sunMap = envFlag("BF2_GFX_ENHANCED_SUNMAP");
    hillShade = envFlag("BF2_GFX_ENHANCED_HILLSHADE");
    sunMapSize = envInt("BF2_GFX_ENHANCED_SUNMAPSIZE", 4096);
    thingShadows = envFlag("BF2_GFX_ENHANCED_THINGSHADOWS");
    ownHandShadow = envFlag("BF2_GFX_ENHANCED_OWNHANDSHADOW");
    sunMapQuick = envInt("BF2_GFX_ENHANCED_SUNMAPQUICK", 1);
    ownBodyShadow = envFlag("BF2_GFX_ENHANCED_OWNBODYSHADOW");
    lampShadow = envInt("BF2_GFX_ENHANCED_LAMPSHADOW", 0);
    lampShadowSoft = envInt("BF2_GFX_ENHANCED_LAMPSHADOWSOFT", 0);
    lampShadowQuick = envInt("BF2_GFX_ENHANCED_LAMPSHADOWQUICK", 0);
    lampShadowMoving = envInt("BF2_GFX_ENHANCED_LAMPSHADOWMOVING", 0);
    lampContact = envFloat("BF2_GFX_ENHANCED_LAMPCONTACT", 0.0f);
    lampShadowSize = envInt("BF2_GFX_ENHANCED_LAMPSHADOWSIZE", 256);
    bounceLight = envFlag("BF2_GFX_ENHANCED_BOUNCELIGHT");
    bounceLightStrength = envFloat("BF2_GFX_ENHANCED_BOUNCELIGHTSTRENGTH", 1.0f);
    grassShade = envInt("BF2_GFX_ENHANCED_GRASSSHADE", 1);
    waterWake = envFloat("BF2_GFX_ENHANCED_WATERWAKE", 0.0f);
    smokeEffects = envInt("BF2_GFX_ENHANCED_SMOKEEFFECTS", 1);
    smokeLight = envInt("BF2_GFX_ENHANCED_SMOKELIGHT", 1);
    smokeLamps = envInt("BF2_GFX_ENHANCED_SMOKELAMPS", 1);
    smokeBlown = envInt("BF2_GFX_ENHANCED_SMOKEBLOWN", 1);
    wheelDust = envFloat("BF2_GFX_ENHANCED_WHEELDUST", 0.0f);
    smokeShape = envFloat("BF2_GFX_ENHANCED_SMOKESHAPE", 0.0f);
    smokeLightFast = envInt("BF2_GFX_ENHANCED_SMOKELIGHTFAST", 0);
    sixWaySmoke = envInt("BF2_GFX_ENHANCED_SIXWAYSMOKE", 0);
    barrelGlow = envFloat("BF2_GFX_ENHANCED_BARRELGLOW", 0.0f);
    bulletWake = envFloat("BF2_GFX_ENHANCED_BULLETWAKE", 0.0f);
    groundHeat = envFloat("BF2_GFX_ENHANCED_GROUNDHEAT", 0.0f);
    heatMirage = envFloat("BF2_GFX_ENHANCED_HEATMIRAGE", 0.0f);
    barrelSmoke = envFloat("BF2_GFX_ENHANCED_BARRELSMOKE", 0.0f);
    smokeShade = envFloat("BF2_GFX_ENHANCED_SMOKESHADE", 0.0f);
    smokeAir = envFloat("BF2_GFX_ENHANCED_SMOKEAIR", 0.0f);
    fogDetail = envInt("BF2_GFX_ENHANCED_FOGDETAIL", 2);
    bounceDetail = envInt("BF2_GFX_ENHANCED_BOUNCEDETAIL", 2);
    sunShadowDetail = envInt("BF2_GFX_ENHANCED_SUNSHADOWDETAIL", 2);
    mirrorDetail = envInt("BF2_GFX_ENHANCED_MIRRORDETAIL", 2);
    vehicleShade = envFloat("BF2_GFX_ENHANCED_VEHICLESHADE", 0.0f);
    grassShape = envFlag("BF2_GFX_ENHANCED_GRASSSHAPE");
    grassTufts = envFlag("BF2_GFX_ENHANCED_GRASSTUFTS");
    grassBlend = envFloat("BF2_GFX_ENHANCED_GRASSBLEND", 0.0f);
    groundTiling = envFlag("BF2_GFX_ENHANCED_GROUNDTILING");
    farRelief = envFloat("BF2_GFX_ENHANCED_FARRELIEF", 0.0f);
    rockRelief = envFloat("BF2_GFX_ENHANCED_ROCKRELIEF", 0.0f);
    steepColour = envFloat("BF2_GFX_ENHANCED_STEEPCOLOUR", 0.0f);
    wetGround = envFloat("BF2_GFX_ENHANCED_WETGROUND", 0.0f);
    exposure = envFlag("BF2_GFX_ENHANCED_EXPOSURE");
    exposureStrength = envFloat("BF2_GFX_ENHANCED_EXPOSURESTRENGTH", 1.0f);
    skyShine = envFloat("BF2_GFX_ENHANCED_SKYSHINE", 0.0f);
    realGloss = envFloat("BF2_GFX_ENHANCED_REALGLOSS", 0.0f);
    specularAA = envFloat("BF2_GFX_ENHANCED_SPECULARAA", 0.0f);
    godRays = envFlag("BF2_GFX_ENHANCED_GODRAYS");
    streetMirror = envFloat("BF2_GFX_ENHANCED_STREETMIRROR", 0.0f);
    localMirror = envFlag("BF2_GFX_ENHANCED_LOCALMIRROR");
    skyMirror = envFlag("BF2_GFX_ENHANCED_SKYMIRROR");
    closeDetail = envFloat("BF2_GFX_ENHANCED_CLOSEDETAIL", 0.0f);
    skyDetail = envFloat("BF2_GFX_ENHANCED_SKYDETAIL", 0.0f);
    handShade = envFloat("BF2_GFX_ENHANCED_HANDSHADE", 0.0f);
    localExposure = envFloat("BF2_GFX_ENHANCED_LOCALEXPOSURE", 0.0f);
    clearAir = envFloat("BF2_GFX_ENHANCED_CLEARAIR", 0.0f);
    localExposureIndoors = envFloat("BF2_GFX_ENHANCED_LOCALEXPOSUREINDOORS", 0.0f);
    depthLift = envFlag("BF2_GFX_ENHANCED_DEPTHLIFT");
    lodFade = envFlag("BF2_GFX_ENHANCED_LODFADE");
    timing = envFlag("BF2_GFX_ENHANCED_TIMING");
    temporalAA = envFlag("BF2_GFX_ENHANCED_TEMPORALAA");
    temporalScale = envFloat("BF2_GFX_ENHANCED_TEMPORALSCALE", 1.0f);
    fsr = envInt("BF2_GFX_ENHANCED_FSR", 0);
    fsrMode = envInt("BF2_GFX_ENHANCED_FSRMODE", 1);
    fsrTextureDetail = envFloat("BF2_GFX_ENHANCED_FSRTEXTUREDETAIL", 0.0f);
    fsrSharpness = envFloat("BF2_GFX_ENHANCED_FSRSHARPNESS", 0.5f);
    floatScene = envFlag("BF2_GFX_ENHANCED_FLOATSCENE");
}

// What the console and the settings files wrote. For the console only: everything that draws asks get().
inline Switches& settings() {
    static Switches s;
    return s;
}

// The switches as they count now. With Direct3D 9 none of them does anything: a settings file of the 2026 shaders sets many of them, and the picture must stay the one of the original game. (shadowOvergrowth emptied
// the distant trees there, 2026-12-25.) The same holds for Direct3D 11 and 12 with the original shaders (the 2005 zip or none, stockShaders): the switches cost time there and showed little or nothing.
// The settings themselves are kept, so the console still shows them. `timing`, `sm6` and `sm6FastMath` are tools and no effects: they ask settings() and work with every zip.
inline std::atomic<bool>& stockShaders() {          // Geom/EnhancedShaderRedirect.cpp sets it, once, when it has looked for the zip
    static std::atomic<bool> stock{false};
    return stock;
}
inline const Switches& get() {
    static const Switches none{Switches::Defaults()};
    return active() && !stockShaders().load(std::memory_order_relaxed) ? settings() : none;
}

// A switch that belongs to smoke, as it counts now: its value, or 0 while smokeEffects is off. All that draws smoke asks this and not get().
template <class T> inline T smokeNow(std::atomic<T> Switches::* which) {
    const Switches& s = get();
    return s.smokeEffects.load(std::memory_order_relaxed) ? (s.*which).load(std::memory_order_relaxed) : T();
}

// 0 = radialFog is off, else its strength: the w that the shaders read (OBF2_RADIAL_WAY in OpenBF2_Strength.fxh).
inline float radialFogNow() {
    const Switches& s = get();
    if (!s.radialFog.load(std::memory_order_relaxed)) return 0.0f;
    const float strength = s.radialFogStrength.load(std::memory_order_relaxed);
    return strength > 1.0f ? (strength < 3.0f ? strength : 3.0f) : 1.0f;
}

// Whether FSR can run on this device and in this build. EnhancedDepthEffects.cpp asks the layer at the start of each frame in which `fsr` is on.
inline std::atomic<bool>& upscalerReady() {
    static std::atomic<bool> ready{false};
    return ready;
}
inline bool fsrOn() { return get().fsr.load(std::memory_order_relaxed) != 0 && upscalerReady().load(std::memory_order_relaxed); }
// Width of the finished picture / width of the world picture that FSR asks for. The steps are AMD's.
inline float fsrStretch()
{
    const int mode = get().fsrMode.load(std::memory_order_relaxed);
    return mode == 1 ? 1.5f : mode == 2 ? 1.7f : mode == 3 ? 2.0f : 1.0f;
}
// The frames are put together over time, by temporalAA or by FSR: the world is drawn with a small shift, and patterns may differ from frame to frame.
inline bool temporalOn() { return get().temporalAA.load(std::memory_order_relaxed) != 0 || fsrOn(); }

} // namespace enhanced
} // namespace bf2gfx11
