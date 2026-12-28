// bf2ce-enhanced: ALL strengths of the enhanced shaders, one line each. This is the only file to change when a picture is too strong or too weak.
// Included by the generated OpenBF2_Tier.fxh, so every shader that knows the tier knows these names. One column per tier; the 2005 column means "off" (stock look).
//
// Two versions of 2026 (OBF2_REALISM, set by the zip in OpenBF2_Tier.fxh):
//   0 = "2026 faithful":  the AVERAGE brightness and colour of the scene stay within a few percent of the stock game. Each effect moves light around (lighter here, darker there) or adds
//       light only in small places (gloss, bloom). A new line needs a sentence that says how its average stays. The same rule holds for the tiers 2010 to 2020 (on hold).
//   1 = "2026 realistic": the main version. Light behaves as in nature, and a place may be darker or lighter than in the stock game. Tier 2005 is the one that matches the stock picture.
//       OBF2_REAL(a, b) gives the two values of a line. What still holds: the AMOUNT of fog and the alpha of plants follow the stock game, so nobody sees farther than the others.
// Checked offline on stock textures of dragon_valley (note 15): ground contrast 1.35 + relief 0.020 change the average by less than 0.1 %.
// Soldiers have no line here on purpose: nobody may become easier or harder to see. Grass changes only its light, never its alpha.
#ifndef OBF2_STRENGTH_FXH
#define OBF2_STRENGTH_FXH

#if OBF2_TIER >= 2026
	#define OBF2_PICK(t2005, t2010, t2015, t2020, t2026) t2026
#elif OBF2_TIER >= 2020
	#define OBF2_PICK(t2005, t2010, t2015, t2020, t2026) t2020
#elif OBF2_TIER >= 2015
	#define OBF2_PICK(t2005, t2010, t2015, t2020, t2026) t2015
#elif OBF2_TIER >= 2010
	#define OBF2_PICK(t2005, t2010, t2015, t2020, t2026) t2010
#else
	#define OBF2_PICK(t2005, t2010, t2015, t2020, t2026) t2005
#endif

#ifndef OBF2_REALISM
	#define OBF2_REALISM 0
#endif
#if OBF2_REALISM
	#define OBF2_REAL(faithful, realistic) realistic
#else
	#define OBF2_REAL(faithful, realistic) faithful
#endif

// Sharp sun shadows (switches sunMap and groundShadows): in both versions of 2026. They put a sharp edge where the light maps of the level have a smeared one, and change no light beside it.
#if OBF2_TIER >= 2026
	#define OBF2_SHARP_SUN 1
#else
	#define OBF2_SHARP_SUN 0
#endif

// ---- ground (TerrainShader_Hi, RoadCompiled) ----                 2005   2010   2015   2020   2026
#define OBF2_GROUND_CONTRAST     OBF2_PICK(  1.00,  1.00,  1.00,  1.15,  1.25  )   // contrast of the SHAPES in the detail texture (2 pixels up to 17 cm). 1.35 on everything gave black and white grain (seen 2026-12-22)
#define OBF2_GROUND_RELIEF       OBF2_PICK(  0.0,   0.0,   0.0,   0.009, 0.014 )   // height of the ground detail (in texture widths) for the sun side / shadow side of every stone
#define OBF2_GROUND_RELIEF_STEP  0.006                                             // distance of the two height samples (3 texels of a 512 texture)
#define OBF2_GROUND_MICRO        OBF2_PICK(  0.0,   0.0,   0.0,   0.35,  0.50  )   // fine grain within 3 m of the camera
#define OBF2_GROUND_MACRO        OBF2_PICK(  0.0,   0.35,  0.45,  0.50,  0.55  )   // large light and dark patches that hide the repeating texture (18 % at most: they are a trick, not light)
#define OBF2_GROUND_SIDES        OBF2_PICK(  0.0,   0.0,   0.0,   1.00,  1.00  )   // steep ground: detail texture from the sides, so stones are not pulled out into stripes. 0 = only from above (stock). Same texture, so the average stays
#define OBF2_GROUND_SOFT         OBF2_PICK(  0.0,   0.0,   0.0,   2.0,   3.0   )   // near the camera the low-detail map is read 2^this texels wide, so it gives soft patches and not long streaks. A filter keeps the average
#define OBF2_LAYER_GRAIN         0.35                                              // switch groundTiling: where two layers of the ground meet, metres of the smallest bays of the edge
#define OBF2_LAYER_EDGE          0.90                                              // ... how ragged the edge is, 0 = the soft fade of the original
#define OBF2_WET_FROM            0.06                                              // switch wetGround: alpha of a ground texture with an environment map where the water of a puddle starts ...
#define OBF2_WET_TO              0.17                                              // ... and where it is all water. The puddles of the game have an alpha of 0.18 (Kubra Dam), 0.24 (Daqing) or 0.35 (Zatar) at most
#define OBF2_WET_MUD             0.25                                              // ... how wet the ground of such a layer is far from its puddles, 1 = as beside the water
#define OBF2_WET_MUD_SHINE       0.25                                              // ... how much of the mirror of water is left on wet mud
#define OBF2_WET_BOTTOM          0.73                                              // ... brightness of the mud under the water of a puddle, against the mean of the texture: half of the light, on the curve of the screen (0.55 was a quarter: black pools from above)
#define OBF2_WET_STEPS           20                                                // ... steps of the mirrored ray, each 1.35 times the one before: 45 metres. Behind that only the direction counts
#define OBF2_ROCK_HEIGHT         0.7                                               // switch rockRelief: metres of height between the darkest and the lightest place of the rock on the far map
#define OBF2_ROCK_MOST           0.4                                               // ... and the most that it takes from the sun or gives to it
#define OBF2_FAR_SIZE            46.0                                              // switch farRelief: metres from one large gully to the next; two smaller sizes follow
#define OBF2_FAR_HEIGHT          0.36                                              // ... steepness of their sides, metres for each metre
#define OBF2_FAR_MOST            0.9                                               // ... the most that they take from the sun or give to it
#define OBF2_FAR_BRANCH          1.2                                               // ... how much a small gully turns with the side of the large one
#define OBF2_FAR_BOTTOM          0.22                                              // ... less light of the sky at the bottom of a gully, more on the ridge between two
#define OBF2_FAR_SOIL            0.6                                               // ... strength on soil and grass, 1 = as on rock
#define OBF2_FAR_FLAT            0.18                                              // ... ground that is flatter than this (metres for each metre) has none ...
#define OBF2_FAR_STEEP           0.60                                              // ... and ground from here on has all of it
#define OBF2_FAR_NEAR            120.0                                             // ... metres from the camera where it starts ...
#define OBF2_FAR_FULL            350.0                                             // ... and where all of it is there
#define OBF2_FAR_RING_SUN        0.65                                              // ... hills round the level: share of the sun in their painted light
#define OBF2_ROAD_CONTRAST       OBF2_PICK(  1.00,  1.00,  1.00,  1.15,  1.25  )   // roads: as OBF2_GROUND_CONTRAST

// ---- houses and other static meshes (RaShaderSTM) ----            2005   2010   2015   2020   2026
#define OBF2_WALL_BUMP           OBF2_PICK(  1.00,  1.00,  1.00,  1.40,  1.75  )   // steepness of small bumps (z is kept, so the average of N.L stays); the stock maps are nearly flat: average slope 0.04. 3.00 gave waves on plaster (seen 2026-12-22)
#define OBF2_WALL_GLOSS          OBF2_PICK(  1.00,  1.00,  1.00,  1.30,  1.80  )   // sun gloss
#define OBF2_WALL_GRAZING        OBF2_PICK(  0.0,   1.0,   2.0,   2.0,   3.0   )   // extra sun gloss at flat angles
#define OBF2_WALL_CAVITY         OBF2_PICK(  0.0,   0.0,   0.0,   0.50,  0.75  )   // slopes of the normal map a little darker, flat parts a little lighter
#define OBF2_WALL_SKY_DEPTH      OBF2_PICK(  0.0,   0.0,   0.0,   0.35,  0.70  )   // contact shade: more contrast in the baked sky light (under roofs, in corners)
#define OBF2_WALL_MIRROR         OBF2_PICK(  0.0,   0.0,   0.0,   0.50,  1.00  )   // as OBF2_METAL_REFLECTION, for windows and metal of houses (switches mirror and manyLights)
#define OBF2_WALL_SKY_CENTRE     0.80                                              // baked sky value that keeps its brightness (measured on the object light maps of dragon_valley)

// ---- vehicles, weapons, crates (RaShaderBM) ----                  2005   2010   2015   2020   2026
#define OBF2_METAL_BUMP          OBF2_PICK(  1.00,  1.00,  1.00,  1.45,  1.90  )   // as OBF2_WALL_BUMP
#define OBF2_METAL_GLOSS         OBF2_PICK(  1.00,  1.00,  1.00,  1.30,  1.70  )   // sun gloss
#define OBF2_METAL_REFLECTION    OBF2_PICK(  0.0,   0.0,   0.0,   0.50,  1.00  )   // how clearly the surroundings show in shiny parts, most at flat angles (switch mirror). Sharp picture minus its own blur: the average stays, see OpenBF2_Mirror.hlsli

// ---- leaves of trees (RaShaderLeaf) ----                          2005   2010   2015   2020   2026
// ---- wind (switch wind). Average movement 0, so no plant leans for good ----
#define OBF2_WIND_GRASS_CIRCLE   0.60                                              // part of the circle of the original game that stays
#define OBF2_WIND_GRASS_SWING    1.00                                              // swing along the wind, in circle radii. 0.6^2 + 1.0^2 * 0.19 (mean square of the gust) = 0.55: less movement than before on average, but all plants lean the same way
#define OBF2_WIND_TREE_BEND      0.055                                             // bend at the top in parts of the tree size: 12 m = 66 cm in a full gust, about 2 cm at 2 m height. 0.020 moved a trunk 20 m away by less than one pixel (measured 2026-12-23)
#define OBF2_WIND_LEAF           0.045                                             // flutter of the leaves in metres
#define OBF2_WIND_PUSH_GRASS     1.5                                              // push of an explosion or a helicopter on grass, in circle radii (0.03 m for low grass, 0.15 m for normal, 0.45 m for thick grass)
#define OBF2_WIND_PUSH_TREE      1.5                                              // ... on trees, in full gusts

// ---- real materials (switch surface): the shape of the sun highlight from roughness and metal ----
#define OBF2_PARALLAX_STEPS      OBF2_PICK(  0,     0,     0,     12,    28    )   // most steps of the ray through the height map of a wall
#define OBF2_PARALLAX_GROUND_STEPS OBF2_PICK(0,     0,     0,     8,     16    )   // ... of the ground: three reads per step
#define OBF2_PARALLAX_FLATTEST   0.25                                              // walls seen flatter than this (75 degrees) get no more depth
#define OBF2_PARALLAX_ROAD_HIGHEST 0.08                                            // roads: greatest height of the relief in metres
#define OBF2_PARALLAX_SUN_STEPS  8                                                 // 2026 realistic: reads from a point of the relief towards the sun, for its small shadows
#define OBF2_PARALLAX_SUN_EDGE   7.0                                               // ... hardness of their edges
#define OBF2_PARALLAX_SOIL_EDGE  4.0                                               // ... hardness of their edges on the ground
#define OBF2_PARALLAX_SOIL       0.55                                              // ... darkness on the ground: its pictures hold dark hollows already, and a slope in a low sun was black and yellow (Strike at Karkand)
#define OBF2_PARALLAX_SUN_FLATTEST 0.20                                            // ... a sun flatter than this (78 degrees) gives no longer shadows
#define OBF2_PARALLAX_SKY        2.5                                               // 2026 realistic: how narrow the joints are (height of the relief / width of a joint). Higher = darker joints
#define OBF2_SURFACE_SMOOTHEST   0.22                                              // no surface is smoother: 0.22 is a highlight 5 degrees wide. The sun is 0.5 degrees wide, but such a small spot would flicker
#define OBF2_SURFACE_PEAK        OBF2_PICK(  1.00,  1.00,  1.00,  3.0,   5.0   )   // a smooth surface gets a peak this much brighter at most. The light in all stays, or gets less
#define OBF2_SPECAA_MOST         0.18                                              // switch specularAA: most that a pixel adds to the roughness to the power of 4. A mirror gets the roughness 0.65 at most
#define OBF2_SPECAA_NOISE        0.04                                              // ... so much shorter than 1 a normal is by the compression of its texture alone
#define OBF2_LEAF_SUN            OBF2_PICK(  0.0,   0.0,   0.55,  0.80,  1.30  )   // sunlight through the leaves, seen towards the sun
#define OBF2_CLOTH_THROUGH        0.40                                              // 2026 realistic: part of the sunlight that comes through a flag and shows on its other side
#define OBF2_CLOTH_FOLD           0.50                                              // ... at night, lamps: a fold that is seen edge-on to a lamp keeps this part of it, because light spreads inside the cloth. Without it such folds are black
#define OBF2_LEAF_SUN_FAR        0.35                                              // part of it that is left from 100 m on (full up to 30 m); distant trees use the same curve
#define OBF2_LEAF_SUN_KNEE       0.45                                              // brightest channel of a leaf up to here: as it comes. Above it the leaf bends softly ...
#define OBF2_LEAF_SUN_TOP        0.80                                              // ... towards this, so a leaf glows green and never turns white
#define OBF2_LEAF_CENTRE         0.05                                              // sun factor that keeps the stock brightness (0.1 = average over all directions; 0.05: leaves with the sun behind you lose 6 % at most)

// ---- grass and bushes (Undergrowth); the alpha is never touched ----  2005   2010   2015   2020   2026
#define OBF2_LEAF_HUE            0.5                                               // leaves (2026 realistic): how much of the hue of the light of the original game they keep
#define OBF2_GRASS_ROOT          OBF2_PICK(  0.0,   0.0,   0.0,   0.05,  0.30  )   // roots this much darker, tips a third of it lighter (obf2GrassShade). On a straight line 0.28 made the low grass of Dragon Valley 12 % darker than the ground round it (run 27), and 0.08 was seen as flat (pictures of 2026-12-24)
#define OBF2_GRASS_HEIGHT        0.22                                              // metres where the tip light is reached
#define OBF2_GRASS_SUN           OBF2_PICK(  0.0,   0.0,   0.0,   0.35,  0.60  )   // sunlight through the blades, seen towards the sun

// ---- light of explosions and fires (OpenBF2_ManyLightsTex.hlsli, switches manyLights and effectLights) ----
#define OBF2_FLASH_LIMIT         0.70                                              // all flash lights of one place together never give more than this (0.5 = about the direct sun on the ground). Small amounts pass unchanged, so far light stays; near an explosion the ground gets bright, not white
#define OBF2_LAMP_LIGHT          OBF2_REAL(28.0, 8.0)                              // lamps of the maps (switch lampDirection): 1 = as a real lamp of 15 000 lumen, which one hardly sees by day; more = brighter. faithful: with 28 a room with lamps stays as bright on average as with the light that the original game has in the light map (calculated, within about 6 percent)
#define OBF2_FLAME_LIGHT         3.0                                               // flames of the maps (switch flameLight): 1 = as bright as the flame on the screen makes it, more = brighter

// ---- cloud shadows (OpenBF2_CloudShade.hlsli, switch cloudShade) ----  2005   2010   2015   2020   2026
#define OBF2_CLOUD_SHADE         OBF2_PICK(  0.0,   0.0,   0.0,   0.12,  0.16  )   // the SUN light goes this much up and down. As much area gets lighter as darker, so the average stays. Same factor for ground and soldiers
#define OBF2_CLOUD_SIZE          140.0                                             // metres of one noise cell; a light or dark area is about 150 to 300 m wide
#define OBF2_CLOUD_EDGE          0.45                                              // softness of the edges: smaller = harder

// ---- warm haze (openbf2_sunhaze, switch sunHaze) ----              2005   2010   2015   2020   2026
#define OBF2_HAZE_TINT           OBF2_PICK(  0.0,   0.0,   0.0,   0.09,  0.13  )   // colour of the fog: warmer towards the sun, cooler away from it. No brightness of its own; 0 on average round the horizon
#define OBF2_HAZE_HEIGHT         0.35                                              // the tint ends at this height in the sky (sine of the angle: 20 degrees)

// ---- volumetric fog (openbf2_fogvolume, switch volumetricFog) ----  2005   2010   2015   2020   2026
// All in shares of the light that the fog of the map has. The amount of fog never changes, see the head of openbf2_fogvolume.fx.
#define OBF2_FOG_TOWARDS         OBF2_PICK(  0.0,   0.0,   0.0,   0.12,  0.10  )   // faithful only: brighter towards the sun, darker away from it; 0 on average round the horizon
#define OBF2_FOG_SHADE           OBF2_PICK(  0.0,   0.0,   0.0,   0.20,  0.40  )   // faithful only: darker where trees and houses keep the sun away
#define OBF2_FOG_SHADE_USUAL     OBF2_PICK(  0.25,  0.25,  0.25,  0.25,  0.06  )   // faithful only: share of shaded fog that keeps the average: open fog gets a little lighter, shaded fog darker
#define OBF2_FOG_BEAMS           OBF2_PICK(  0.0,   0.0,   0.0,   0.10,  0.0   )   // faithful only: beams of light along the rays of the sun; 0 on average. 0.22 in 2026 until 25 December 2026: beams that nothing makes, long slanted stripes over the whole open sky (Fushe Pass). The shade of real trees and houses (line above) still makes beams
#define OBF2_FOG_BEAM_SIZE       OBF2_PICK(  11.0,  11.0,  11.0,  11.0,  16.0  )   // metres between two beams, about
#define OBF2_FOG_MOST            OBF2_PICK(  0.60,  0.60,  0.60,  0.60,  0.70  )   // largest value the half-size target can hold; must be above the sum of the strengths

// "2026 realistic" (OBF2_REALISM 1) has its own light model for the fog; the lines above are not used there.
// The distance that counts for the fog: ahead = straight ahead, real = to the camera, range = FogRange of calcFog, strength = switch radialFogStrength. With 1 the fog is a circle round the camera: turning a
// little to the side shows nothing more (order of the owner, 2026-12-24). With more, the sides of the picture get more fog than the middle has at the same distance. The middle never changes, and the fog
// straight ahead is complete at the same distance as in the original game.
#define OBF2_RADIAL_WAY(ahead, real, range, strength) min((ahead) + (strength) * ((real) - (ahead)), max((ahead), (1.0 - (range).z) / max((range).x, 1e-6)))
#define OBF2_FOGR_GLOW           0.30                                              // most light that the fog gets on top of its own colour towards the sun, 0..1 on the screen
#define OBF2_FOGR_SKY_LESS       0.70                                              // ... the part of it that is gone 14 degrees over the horizon, so clouds towards the sun keep their shape
#define OBF2_FOGR_SHADE          0.70                                              // least light of fog in the shade, as a part of the fog colour of the map. Less made dark leaves of palms before a bright sky
#define OBF2_FOGR_BEHIND         0.85                                              // how far complete haze over the horizon goes to the colour of the sky behind it (switches volumetricFog and skyMirror)
#define OBF2_SKY_DEPTH           (1.0 - 4e-7)                                      // depth of the sky dome in "2026 realistic" (obf2_bf2_SkyDome.fx)
#define OBF2_IS_SKY(raw)         ((raw) > 1.0 - 1e-6)                              // raw = depth as it is stored. Also true where nothing is drawn
#define OBF2_FOGR_MIST           0.04                                              // mist on low ground: extra fog within the reach of the fog of the map, only on maps with fog closer than 600 m. More fog, never less
#define OBF2_FOGR_MIST_HEIGHT    2.5                                               // ... metres over the ground where it is down to a third
#define OBF2_FOGR_MIST_SIZE      28.0                                              // ... metres of one thicker or thinner place
#define OBF2_DUST_REACH          60.0                                              // dust that shows the rays of the sun: metres until it counts only a third. The amount for each map: column dust of realistic-maps.csv
#define OBF2_DUST_HEIGHT         25.0                                              // ... metres over the ground where it is down to a third
#define OBF2_DUST_MOST           0.20                                              // ... most light that it adds to a pixel, 0..1 on the screen
#define OBF2_DUST_SKY            0.35                                              // ... the part of it that the painted sky gets
#define OBF2_LAMP_AIR            1.00                                              // lamps, flashes and explosions in fog (OpenBF2_LampAir.hlsli): 1 = as much as the fog of the map gives, more = thicker glow
#define OBF2_NIGHT_LAMP_AIR      2.00                                              // ... the lamps of a night level: a glow round the lamp, no grey air far from it
#define OBF2_LAMP_POINT_LIGHT    0.90                                              // ... the bulb or the glass of such a lamp (switch lampSeen), 1 = white
#define OBF2_LAMP_AIR_MOST       0.30                                              // ... most light that they add to a pixel, 0..1 on the screen
#define OBF2_DUST_FORWARD        0.60                                              // ... how much of the light goes straight on: 0 = the same to all sides, 0.8 = a bright glow round the sun only
#define OBF2_RAYS_INSIDE         3.50                                              // ... switch godRays: how much stronger a beam is in a dark place of a few metres (house, hangar, wood). 1 = no difference
// Sun and sky (OpenBF2_RealLight.hlsli, switch realLight). The values of each map: realistic-maps.csv.
#define OBF2_REAL_INSIDE         0.10                                              // smallest part of the sky light in a house. 0.02 is real; this is for a picture without eye adaptation
#define OBF2_REAL_INSIDE_EYE     0.04                                              // ... with the switch exposure: after a few seconds a house looks about as bright as in the original game
#define OBF2_REAL_FILE_HOLD      1.6                                               // houses: the bounce light file of the level can be this much brighter or darker than the light map of the house says
#define OBF2_REAL_RELIEF         0.7                                               // how much the bumps of a wall show in the light of the sky. 1.0 = as in the original game, 0 = flat in the shade
#define OBF2_REAL_SHADE_SKY      0.13                                              // part of a clear sky's light that ground in the shade loses, since the bright sky round the sun is hidden there too
#define OBF2_REAL_BUMPS          1.0                                               // ribs and joints: 1 = never weaker than in the original game, 0 = as the real light shows them
// The sky that shows in a surface (OpenBF2_SkyShine.hlsli, switch skyShine)
#define OBF2_SHINE_ROUGH         0.85                                              // roughness of a wall without a known material: plaster and concrete
#define OBF2_SHINE_ASPHALT       0.72                                              // ... of a grey road
#define OBF2_SHINE_PAINT         0.50                                              // ... of painted steel: vehicles and weapons without a known material
// ... one mirror for vehicles, weapons and houses (OpenBF2_RealGloss.hlsli, switch realGloss)
#define OBF2_GLOSS_PLAIN         0.04                                              // part of the light that paint, plastic and rubber mirror at a straight look
#define OBF2_GLOSS_LEAST         0.40                                              // ... strength where the gloss of the texture is 0. From a gloss of 0.25 on it is 1. Metal is always 1
#define OBF2_GLOSS_PAINTED       0.60                                              // ... part of the straight look that the painted colour holds already. Higher = darker vehicles, most of all dark ones in shade
#define OBF2_GLOSS_ROUGH         0.95                                              // ... how much the gloss picture moves the roughness (0.10 for the usual spread of such a picture) ...
#define OBF2_GLOSS_ROUGH_MOST    0.15                                              // ... and the most it moves it
#define OBF2_GLOSS_WALL          0.65                                              // ... houses: paint and stone outside are never smoother than this
#define OBF2_GLOSS_STEEL        0.58                                              // ... and their sheet steel and beams neither
#define OBF2_GLOSS_BUMPS         0.25                                              // ... houses: most that the bumps of a wall add to the roughness to the power of 4. Steel of 0.5 gets 0.75 at most
#define OBF2_GLOSS_SHEET         0.30                                              // ... houses: how much of the metal in the table counts. Sheet steel on buildings is painted, zinc-grey or rusty, not bare. 1 = all
#define OBF2_RUST_ROUGH          0.80                                              // ... least roughness of rust on sheet steel of houses
#define OBF2_GLOSS_LIMIT         0.50                                              // ... houses: from this roughness on the mirror in a room is never lighter than the light that reaches the wall
#define OBF2_GLOSS_OUTSIDE       4.00                                              // ... ... and so many times lighter it may be in the open, where the low sky is lighter than the mean
#define OBF2_GLOSS_BLUR          6.0                                               // ... level of the picture of the surroundings that counts as its mean: 2 x 2 texels for each side of the cube
#define OBF2_STREET_STEPS        32                                                // houses that show in windows, paint and roads (switch streetMirror): steps of the ray through the picture, each longer than the one before
#define OBF2_STREET_FIRST        1.5                                               // ... length of the first one in texels
#define OBF2_STREET_GROW         1.25                                              // ... how much longer each one is
#define OBF2_STREET_WIDEST       0.025                                             // ... the longest one, in widths of the picture. Longer ones jump over the top of a wall
#define OBF2_STREET_REACH        70.0                                              // ... metres
#define OBF2_STREET_THICK        0.5                                               // ... a thing in the picture is taken for so many metres thick
#define OBF2_STREET_CLEAN        0.35                                              // ... houses and vehicles: from this roughness on the pictures of the level (switch localMirror) take its place, up to all of it at 0.15 more. They have no grain
#define OBF2_CLOSE_WARP          0.20                                              // grains close to the eye (switch closeDetail): move of the textures, in texels for a slope of 1
#define OBF2_CLOSE_STEEP         0.6                                               // ... 0 = a straight line from one texel to the next, 1 = a smooth step
#define OBF2_CLOSE_TONE          0.02                                              // ... lighter and darker grains
#define OBF2_CLOSE_WALL          0.05                                              // ... slope of the grains in the light: walls
#define OBF2_CLOSE_GROUND        0.06                                              // ... ground
#define OBF2_CLOSE_THING         0.03                                              // ... vehicles and weapons
#define OBF2_SKY_EDDY            0.33                                              // clouds with fine edges (switch skyDetail): largest eddy, in parts of 1 / texel
#define OBF2_SKY_TEAR            0.32                                              // ... how far the picture moves, in texels for a slope of 1
#define OBF2_SHINE_PALE          0.35                                              // the sky at the horizon: 0 = as blue as the mean of the sky, 1 = grey
#define OBF2_REAL_OWN_SHADE      0.6                                               // part of the ground before a wall that lies in the shadow of the wall, when it looks away from the sun
#define OBF2_REAL_EVENING        1.30                                              // how much yellow the sun of an evening keeps on walls and things, 0 = as white as on the ground. 1.30 = six tenths of the hue of the original game in the picture
#define OBF2_REAL_EVENING_SLOPE  0.85                                              // ... and hills that look at a low sun: part of the hue of the original game, 0 = as white as level ground
#define OBF2_REAL_GROUND         float3(1.10, 1.00, 0.76)                          // colour of soil and grass for the light that they throw back: less blue. Brightness 1

// Light that bounces, corners and short shadows of the sun (openbf2_bounce.fx, switch bounceLight), realistic only. Tuned on a made-up street against a path traced picture.
#define OBF2_BOUNCE_REACH        8.0                                               // metres that light travels from one thing to the next. Only what is in the picture counts
#define OBF2_BOUNCE_STRENGTH     1.20                                              // ... its amount. Above 1, because half of the things that throw light are outside the picture
#define OBF2_BOUNCE_THICK        1.00                                              // ... how thick things are taken to be, in metres: the picture shows only their front
#define OBF2_BOUNCE_SHADE        0.80                                              // corners: metres round a point that take sky light away. Larger shade is in the light maps already
#define OBF2_BOUNCE_AO           0.50                                              // ... its amount
#define OBF2_BOUNCE_AO_GREY      0.80                                              // ... its amount under a grey sky
#define OBF2_VEHICLE_SHADE       0.95                                              // vehicleShade: most of the light of the sky that a vehicle takes from the ground under it
#define OBF2_VEHICLE_INSIDE      0.40                                              // ... metres above the bottom of its box: what lies higher and in the box is the vehicle itself
#define OBF2_VEHICLE_UNDER       0.60                                              // ... right under it, the part of the other light that goes too
#define OBF2_SMOKE_SHADE         0.85                                              // smokeShade: most of the sun that thick smoke takes. The rest comes through it or is thrown down by it
#define OBF2_BOUNCE_KNOWN        0.80                                              // levels with a file of light worked out beforehand: share of the light from near things that this pass leaves to it. Walls with new light maps (objectLight) leave the same share of the corners too
#define OBF2_BOUNCE_SUN          2.00                                              // short shadows of grass, bushes, stones and boxes: longest way towards the sun, in metres
#define OBF2_BOUNCE_GRASS        0.40                                              // ... part of it that grass throws (grassShade 1): its strips are solid at the foot, real tufts let light through
#define OBF2_BOUNCE_SUN_THICK    0.10                                              // ... thickness of what throws them. More = fuller shadows of boxes, but grass gets broad spots
#define OBF2_BOUNCE_TEXTURE      0.50                                              // brightness of a usual texture, to tell light from texture

// The eye gets used to the light (openbf2_exposure.fx, switch exposure), realistic only.
#define OBF2_EXPOSURE_FROM       0.40                                              // the darkest 40 % of the picture do not count: sandbags before the eye must not make the sunny ground behind them white
#define OBF2_EXPOSURE_TO         0.95                                              // the brightest 5 % do not count either: the sun, a lamp, a glint
#define OBF2_EXPOSURE_TOP        0.75                                              // from here to OBF2_EXPOSURE_TO is the bright part of the picture
#define OBF2_EXPOSURE_BRIGHT     0.32                                              // ... the eye opens little further than up to this mean brightness (light, not gamma) of it
#define OBF2_EXPOSURE_MIDDLE     0.27                                              // mean brightness (light, not gamma) of the part that counts, in a picture that stays as it is: an open sunny place
#define OBF2_EXPOSURE_POWER      0.60                                              // how far the eye closes in a brighter picture: 0 = no change, 1 = every place gets the same brightness
#define OBF2_EXPOSURE_SHADE      0.30                                              // ... how far it opens in a darker one. A dark place must stay darker than the street
#define OBF2_EXPOSURE_HOUSE      0.050                                             // mean brightness where a dark place begins to count as the inside of a house
#define OBF2_EXPOSURE_ROOM       0.012                                             // ... and where the eye opens as far as it can
#define OBF2_EXPOSURE_LEAST      0.80                                              // most that the eye closes (needs the float scene). Fog and snow are meant to be bright: with 0.65 fog in the sun was grey
#define OBF2_EXPOSURE_MOST       3.00                                              // most that it opens
#define OBF2_GLARE_SHARE         0.0210                                            // part of the light that goes into each of the five rings (Stiles and Holladay, CIE)
#define OBF2_FIRE_TOP            1.30                                              // brightness (gamma) of the brightest parts of fire with the switch glare: 1.8 times the light of white. With 1.70 the pictures of a flame that lie one on the other were a flat white area
#define OBF2_GLARE_FROM          0.75                                              // brightness (light, not gamma) from which light spreads: 1 = the white of the screen
// ... each part of the picture for itself (switch localExposure). Stops: 1 = twice the light. Tuned on pictures of the game: a shed with its door open, a shaded meadow before a sunny hill.
#define OBF2_LOCAL_BRIGHT_FROM   (-6.0)                                            // stops of the scene, white = 0: darker surroundings keep all that the opened eye gave them
#define OBF2_LOCAL_BRIGHT_TO     (-2.5)                                            // ... sunny ground and brighter: most of it is taken back
#define OBF2_LOCAL_BRIGHT        0.75                                              // ... this part of it: the street seen through the door of a dark shed
#define OBF2_LOCAL_DARK_FROM     2.00                                              // up to this many stops below nothing changes either: the shade in the street keeps its mood
#define OBF2_LOCAL_DARK_OPEN     4.00                                              // ... the same while the player stands in the open (localExposureIndoors 1): shade under a balcony or a vehicle lies about 3 stops below, a room behind an open door 4 and more
#define OBF2_LOCAL_DARK          0.45                                              // ... of what is below it, this part is given back
#define OBF2_LOCAL_DARK_MOST     1.50                                              // ... but never more than this many stops
#define OBF2_LOCAL_DEEP_FROM     5.00                                              // a garage or a shed with a wide door: the door keeps the eye of the whole picture closed, and the room was half as bright as in the original game (13 of 255). From this many stops below
#define OBF2_LOCAL_DEEP          0.60                                              // ... this part is given back. With 1.30 the garage on Mashtuur was as bright as in the original game, 1.6 stops above the calculated light (2026-12-24)
#define OBF2_LOCAL_DEEP_MOST     1.20                                              // ... but never more than this many stops
#define OBF2_EXPOSURE_KNEE       0.80                                              // brightness (gamma) where bright colours start to bend towards white

// Smooth edges over time (openbf2_taa.fx, switch temporalAA). Tuned on a made-up yard with leaves, wires and a running soldier against pictures with 64 samples per pixel.
#define OBF2_TAA_FILTER          4.0                                               // how narrow the filter of the new picture is. Higher = sharper, but more flicker
#define OBF2_TAA_SPREAD          1.00                                              // how far an old colour may lie from the colours round the pixel now. Lower = less trail, more flicker
#define OBF2_TAA_NEW             0.12                                             // share of the new picture in a still view
#define OBF2_TAA_NEW_MOVING      0.20                                             // ... when the view moves
#define OBF2_TAA_NEW_WRONG       0.70                                              // ... where the old picture did not fit
#define OBF2_TAA_WRONG           0.05                                              // difference in brightness that counts as "did not fit at all"
#define OBF2_TAA_MOVED           0.02                                              // search for the movement of soldiers, vehicles and leaves where the old picture is off by this much brightness
#define OBF2_TAA_SURE            0.70                                              // ... and believe the result only when it fits this much better than "nothing moved"
#define OBF2_TAA_EDGE            0.30                                              // share of the edge smoothing of the polish pass that stays on top. More = softer texture
#define OBF2_TAA_SAMPLED         4.0                                               // smaller scene (temporalScale) only: how much a sample near the middle of the pixel is worth. Lower = steadier, but slower to get sharp
#define OBF2_TAA_USUAL           0.75                                              // ... how much of the usual change of a place is allowed before old colours are limited. More = steadier wires, longer trails
#define OBF2_TAA_USUAL_NEW       0.10                                              // ... and how fast that usual change is learned
#define OBF2_TAA_AGAIN           0.02                                              // still view: a pixel shows the same as 8 frames ago when its brightness differs by less than this
#define OBF2_TAA_AGAIN_DARK      0.05                                              // ... and by less than this part of its brightness, so that a soldier in the shade does not count as the wall behind him
#define OBF2_TAA_AGAIN_PART      0.25                                              // ... plus this part of the distance to the old picture. More = also steady in moving smoke, but longer trails
#define OBF2_TAA_THIN            0.02                                              // ... and it is steadied where its brightness differs by more than this within the 8 frames. Less = also flat walls, which then follow the light late
#define OBF2_TAA_SHARPEN         0.80                                             // sharpness given back afterwards. No rims: the result stays within the range of its neighbours

// ---- sky (SkyDome) ----                                           2005   2010   2015   2020   2026
#define OBF2_SKY_HALO            OBF2_PICK(  0.0,   0.0,   0.0,   0.10,  0.16  )   // soft bright area around the sun (needs manyLights 1: it uses the same camera values)
#define OBF2_SKY_SMOOTH          24.0                                              // smooths the compression squares of the sky picture (2020 and 2026): steps up to 1/24 of full brightness; higher = less smoothing

// ---- smoke, dust, fire (Particles) ----                           2005   2010   2015   2020   2026
#define OBF2_SMOKE_SUN           OBF2_PICK(  0.0,   0.0,   0.0,   0.30,  0.50  )   // each puff is lit like a ball: lighter on the side of the sun, darker on the other side. The average over the puff is taken out, the alpha is never touched
#define OBF2_SMOKE_BALL          0.80                                              // realistic only: how much each puff is a ball of its own. 0 = one light for the whole cloud, by the angle to the sun
#define OBF2_SMOKE_SIX           4.5                                               // realistic only, switch sixWaySmoke: brightness of the light pictures (white wall = 1) to the unit of the ball, so that the mean stays
#define OBF2_SMOKE_PAINTED       0.60                                              // ... how much of the light that is painted into the smoke pictures of the game goes away where there are light pictures
#define OBF2_SMOKE_SUN_MOST      2.20                                              // realistic only: brightest edge of smoke against the sun (1 = smoke in full sun seen from the side)
#define OBF2_CLOUD_DUST          0.60                                              // realistic only, switch wheelDust: how much thicker and thinner the billows in the dust of wheels are. The mean stays
#define OBF2_CLOUD_SMOKE         0.40                                              // ... switch smokeShape: the same for large smoke. Less than in dust: a thin place is a place to look through
#define OBF2_CLOUD_LIGHT         0.32                                              // ... light on the side of a billow to the sun and shade on the other side. 0 on average
#define OBF2_CLOUD_ROLL_DUST     2.0                                               // ... how often the billows of dust change in the life of a picture
#define OBF2_SMOKE_AIR           1.2                                               // seconds: smoke and dust stand as far away as the air of a rotor or a jet carries them in this time (switch wind)
#define OBF2_SMOKE_AIR_COVER     0.4                                               // ... large smoke moves at most this part of half its width, so it hides the same things as before
#define OBF2_CLOUD_ROLL_SMOKE    5.0                                               // ... and of smoke, which lives longer
#define OBF2_BARREL_ALPHA        0.22                                              // smoke of an overheated barrel (switch barrelSmoke): the most that it hides
#define OBF2_BARREL_WHITE        0.55                                              // ... how light it is
#define OBF2_BARREL_GLOW         float3(0.30, 0.045, 0.010)                        // metal of a barrel that is too hot (switch barrelGlow): what is added on black. About 550 degrees: dull red, seen only in the dark
#define OBF2_BARREL_GLOW_THICK   0.030                                             // ... metres round the line of the barrel that glow. Thicker parts are a handguard or a hand
#define OBF2_SMOKE_SOFT_RANGE    0.40                                              // metres over which a particle fades out in front of solid things (switch softParticles)

// ---- post passes (openbf2_bloom, openbf2_polish) ----             2005   2010   2015   2020   2026
// Cost switches (whole numbers): the light versions look the same in the offline checks. Set 1 to compare them in the game.
#define OBF2_SHADOW_SUN          OBF2_PICK(  0.0,   0.0,   0.0,   0.03,  0.035 )   // soft sun shadows (off by default): metres of softness per metre between the thing and its shadow. The real sun gives 0.009
#define OBF2_SHADOW_WIDEST       OBF2_PICK(  0.0,   0.0,   0.0,   0.20,  0.30  )   // ... and never softer than this radius in metres
#define OBF2_SHADOW_SEARCH       OBF2_PICK(  0,     0,     0,     6,     8     )   // ... reads that look for what stands in the light. A place without any shadow near it needs only these
#define OBF2_SHADOW_TAPS         OBF2_PICK(  0,     0,     0,     10,    16    )   // ... reads for the edge itself
#define OBF2_SHADOW_CONE         1.0                                               // ... slope of the surface that is allowed for (1 = 45 degrees), against spots on slopes
#define OBF2_MIRROR_STEPS        OBF2_PICK(  0,     0,     0,     18,    22    )   // calm water mirrors its banks (off by default): steps of the ray, each longer than the one before
#define OBF2_MIRROR_GROW         OBF2_PICK(  1.0,   1.0,   1.0,   1.42,  1.35  )   // ... how much longer. 18 steps reach 155 m, 22 steps reach 218 m
#define OBF2_MIRROR_RIPPLE       OBF2_PICK(  0.0,   0.0,   0.0,   0.15,  0.15  )   // ... share of the ripples that bend the mirrored picture
#define OBF2_WATER_FINE          0.45                                              // ... slope of the short ripples, of the slope of the normal map. More breaks the mirrored bank into dots
#define OBF2_MIRROR_FAR          0.45                                              // ... how much of the mirrored bank is left on water at 150 metres and more: ripples smaller than a pixel break it
#define OBF2_LOCAL_BORDER 0.15     // localMirror: width of the soft border between two cells of the list, on each side, as part of a cell of 8 m
#define OBF2_MARK_DEPTH          0.10                                              // bullet holes (2026 realistic, switches realLight and parallax): depth of a black place, as a part of the size of the mark
#define OBF2_WATER_CLEAR         3.0                                               // colour by depth (off by default): metres of water where 1/10 of the bottom is left. The light maps of the original game end there too
#define OBF2_WATER_BEND          0.25                                              // ... how far a slope of the surface moves what is 1 metre under it: 1 - 1 / 1.33
#define OBF2_WATER_RIPPLE        1.00                                              // ... share of the ripples that do it. Measured: the normal map of the original water is calm, slope 0.07 (a light wind has 0.12), so all of it
#if OBF2_REALISM
#define OBF2_WATER_SKY           0.22                                              // ... light of the sky in deep water, seen from above. The original game: 0.4 at every angle
#define OBF2_WATER_SKY_SHADE     0.70                                              // ... and what is left of it where the sun does not reach the water
#else
#define OBF2_WATER_SKY           0.40
#define OBF2_WATER_SKY_SHADE     0.40
#endif
#define OBF2_WATER_SHADE_MIRROR  0.20                                              // ... how much of the original loss of the mirror in the shade stays where no picture of the level is near (2026 realistic, switch skyMirror)
#define OBF2_WATER_BODY_SHADE    0.65                                              // ... how much of the sun its own colour loses in the shade (2026 realistic), 1 = as much as murky water of that colour. The maps have brighter water than a real harbour, so not all
#define OBF2_WATER_SHINE_SIDE    0.35                                              // ... what is left of the wide original shine of the sun beside its middle (2026 realistic)
#define OBF2_WATER_SLOPE_NEAR    0.05                                              // how much the water mirrors (switch waterFresnel): slope of the ripples that the normal map does not show, beside the player ...
#define OBF2_WATER_SLOPE_FAR     0.15                                              // ... and at 150 metres. 0.12 to 0.15 is a light wind
#define OBF2_WATER_SUNLINES      0.60                                              // ... strength of the bright lines on a shallow bottom (2026 realistic)
#define OBF2_WATER_MURKY         0.40                                              // ... where the map lets less than this of the bottom show, the bottom goes away
#define OBF2_WATER_THINNEST      0.05                                              // ... metres on the bottom for two pixels where these lines start to go away
#define OBF2_FOAM_SEA            1.4                                               // waves that break on the shore (off by default): metres of water where they begin to break on the sea ...
#define OBF2_FOAM_LAKE           0.35                                              // ... and on lakes and rivers
#define OBF2_FOAM_WAVES          16.0                                              // ... waves in the 100 seconds of the clock (Geom/EnhancedRealLight.cpp). A whole number, or they jump when it starts again
#define OBF2_SHORE_DARK          0.70                                              // ... wet sand beside the water: what is left of its brightness. Half of the light, on the curve of the screen
#define OBF2_WAKE_LIFE           14.0                                              // wake of boats (switch waterWake): seconds until it is gone. The same number as kLife in Geom/EnhancedWake.cpp
#define OBF2_WAKE_STEEP          0.30                                              // ... steepest slope of the bow waves beside a fast boat
#define OBF2_WAKE_MILK           0.35                                              // ... how much the bubbles under the surface lighten the water behind the stern
#if OBF2_REALISM
#define OBF2_FOAM_WHITE          1.10                                              // ... how white foam is, for the light on open ground. On the beach of Wake Island 0.70 was only half as bright as the sand beside it
#else
#define OBF2_FOAM_WHITE          0.70
#endif
#define OBF2_CONTACT_FULL        OBF2_PICK(  0,     0,     0,     0,     0     )   // contact shadow: 1 = worked out at full size (75 reads per pixel), 0 = at half size (35). The picture itself always stays at full size
#define OBF2_BLOOM_FULL          OBF2_PICK(  1,     1,     1,     1,     0     )   // bloom and sun rays: 1 = every read (2026: 61), 0 = fewer reads in better places (19 to 47, about 33)
#define OBF2_BLOOM_STRENGTH      OBF2_PICK(  0.60,  0.60,  0.60,  0.70,  0.90  )   // light that bright spots give to the darker pixels around them (an evenly bright sky stays)
#define OBF2_BLOOM_THRESHOLD     OBF2_PICK(  0.85,  0.85,  0.85,  0.85,  0.82  )   // brightness where bloom starts (0..1)
#define OBF2_BLOOM_KNEE          0.10                                              // softness of that start
#define OBF2_BLOOM_INNER         0.012                                             // radius of the inner ring, in picture heights
#define OBF2_BLOOM_OUTER         OBF2_PICK(  0.035, 0.035, 0.035, 0.035, 0.045 )   // radius of the outer ring
#define OBF2_SHAFTS              OBF2_PICK(  0.0,   0.0,   0.0,   0.22,  0.35  )   // sun rays between leaves and houses while the sun is in or near the picture (part of bloom); adds light only around the sun
#define OBF2_SHAFT_LENGTH        0.55                                              // part of the way to the sun that is searched for bright sky
#define OBF2_BLOOM_TINT          0.70                                              // 0 = white bloom, 1 = bloom keeps the colour of the bright spot
#define OBF2_SHARPEN             OBF2_PICK(  0.11,  0.11,  0.08,  0.03,  0.0   )   // sharpening of single pixels. Low on purpose: many players let the graphics driver sharpen too, and both together give leaves and grass black dots
#define OBF2_EDGE_SMOOTH         OBF2_PICK(  0.0,   0.0,   0.0,   0.70,  0.85  )   // smooth edges of leaves, fences and roofs (part of postPolish)
#define OBF2_CLARITY             OBF2_PICK(  0.0,   0.0,   0.0,   0.10,  0.14  )   // local contrast: difference to the average of the surroundings
#define OBF2_CLARITY_RADIUS      0.030                                             // size of the surroundings, in picture heights (32 pixels at 1080): shapes, not grain
#define OBF2_CLARITY_LIMIT       0.030                                             // most that local contrast may change a pixel (0..1), against bright edges around dark objects
// Colour of the finished picture (part of postPolish), one tone for all maps. Both parts are 0 in black and white. OBF2_GRADE_TINT 0 and OBF2_GRADE_CONTRAST 0 = no change
#define OBF2_GRADE_TINT          OBF2_PICK(  0.0,   0.0,   0.0,   0.0,   OBF2_REAL(0.012, 0.030)  )   // light parts warmer, dark parts cooler, never brighter: the brightness of the tint is 0. faithful: about 1/255
#define OBF2_GRADE_CONTRAST      OBF2_PICK(  0.0,   0.0,   0.0,   0.0,   OBF2_REAL(0.0,   0.10 )  )   // light parts lighter, dark parts darker by half as much, so nobody vanishes in the shade
#define OBF2_GRADE_MIDDLE        0.42                                              // brightness that stays as it is

// ---- pixel shader profiles of the overrides ----
// The DX11/DX12 layer compiles every profile as shader model 5. From 2026-12-22 on it refuses HLSL text under ps_1_x when the compiler of Direct3D 9 would refuse it, and our versions are far
// over those limits: smoke, sky, roads and grass would lose their technique. So on that layer the overrides of the shader manager ask for ps_2_0. Not for the Ra effects (PSVERSION is defined):
// there the profile also chooses the light units (see obf2_bf2_RaShaderLeaf.fx). A file with asm blocks defines OBF2_KEEP_PS1 first, because the macros would change the version line of the asm too.
#if OBF2_SM5 && OBF2_TIER > 2005 && !defined(PSVERSION)
	#undef LOWPSMODEL
	#define LOWPSMODEL ps_2_0
	#define OBF2_PS14 ps_2_0
	#ifndef OBF2_KEEP_PS1
		#define ps_1_1 ps_2_0
		#define ps_1_3 ps_2_0
		#define ps_1_4 ps_2_0
	#endif
#else
	#define OBF2_PS14 ps_1_4
#endif

#endif
