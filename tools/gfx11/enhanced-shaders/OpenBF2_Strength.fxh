// bf2ce-pimped: ALL strengths of the pimped shaders, one line each. This is the only file to change when a picture is too strong or too weak.
// Included by the generated OpenBF2_Tier.fxh, so every shader that knows the tier knows these names. One column per tier; the 2005 column means "off" (stock look).
//
// Rule for every number: the AVERAGE brightness and colour of the scene must stay within a few percent of the stock game. So each effect moves light around (lighter
// here, darker there) or adds light only in small places (gloss, bloom). A new line needs a sentence that says how its average stays.
// Checked offline on stock textures of dragon_valley (note 15): ground contrast 1.35 + relief 0.020 change the average by less than 0.1 %.
// Soldiers, grass and bushes have no line here on purpose: nobody may become easier or harder to see.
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

// ---- ground (TerrainShader_Hi, RoadCompiled) ----                 2005   2010   2015   2020   2026
#define OBF2_GROUND_CONTRAST     OBF2_PICK(  1.00,  1.00,  1.00,  1.20,  1.35  )   // contrast of the detail texture around its own local average
#define OBF2_GROUND_RELIEF       OBF2_PICK(  0.0,   0.0,   0.0,   0.012, 0.020 )   // height of the ground detail (in texture widths) for the sun side / shadow side of every stone
#define OBF2_GROUND_RELIEF_STEP  0.006                                             // distance of the two height samples (3 texels of a 512 texture)
#define OBF2_GROUND_MICRO        OBF2_PICK(  0.0,   0.0,   0.0,   0.60,  0.80  )   // fine grain within a few metres of the camera
#define OBF2_GROUND_MACRO        OBF2_PICK(  0.0,   0.40,  0.55,  0.65,  0.80  )   // large light and dark patches that hide the repeating texture
#define OBF2_ROAD_CONTRAST       OBF2_PICK(  1.00,  1.00,  1.00,  1.15,  1.30  )   // roads: as OBF2_GROUND_CONTRAST

// ---- houses and other static meshes (RaShaderSTM) ----            2005   2010   2015   2020   2026
#define OBF2_WALL_BUMP           OBF2_PICK(  1.00,  1.00,  1.00,  1.80,  3.00  )   // steepness of small bumps (z is kept, so the average of N.L stays); the stock maps are nearly flat: average slope 0.04
#define OBF2_WALL_GLOSS          OBF2_PICK(  1.00,  1.00,  1.00,  1.30,  1.80  )   // sun gloss
#define OBF2_WALL_GRAZING        OBF2_PICK(  0.0,   1.0,   2.0,   2.0,   3.0   )   // extra sun gloss at flat angles
#define OBF2_WALL_CAVITY         OBF2_PICK(  0.0,   0.0,   0.0,   0.60,  1.00  )   // slopes of the normal map a little darker, flat parts a little lighter
#define OBF2_WALL_SKY_DEPTH      OBF2_PICK(  0.0,   0.0,   0.0,   0.35,  0.70  )   // contact shade: more contrast in the baked sky light (under roofs, in corners)
#define OBF2_WALL_SKY_CENTRE     0.80                                              // baked sky value that keeps its brightness (measured on the object light maps of dragon_valley)

// ---- vehicles, weapons, crates (RaShaderBM) ----                  2005   2010   2015   2020   2026
#define OBF2_METAL_BUMP          OBF2_PICK(  1.00,  1.00,  1.00,  1.50,  2.20  )   // as OBF2_WALL_BUMP
#define OBF2_METAL_GLOSS         OBF2_PICK(  1.00,  1.00,  1.00,  1.30,  1.70  )   // sun gloss
#define OBF2_METAL_REFLECTION    OBF2_PICK(  0.0,   0.0,   0.0,   0.50,  1.00  )   // extra reflection of the surroundings at flat angles (only where the vehicle has a reflection map)

// ---- leaves of trees (RaShaderLeaf) ----                          2005   2010   2015   2020   2026
#define OBF2_LEAF_SUN            OBF2_PICK(  0.0,   0.0,   0.55,  0.80,  1.30  )   // sunlight through the leaves, seen towards the sun
#define OBF2_LEAF_CENTRE         0.05                                              // sun factor that keeps the stock brightness (0.1 = average over all directions; 0.05: leaves with the sun behind you lose 6 % at most)

// ---- sky (SkyDome) ----                                           2005   2010   2015   2020   2026
#define OBF2_SKY_HALO            OBF2_PICK(  0.0,   0.0,   0.0,   0.10,  0.16  )   // soft bright area around the sun (needs manyLights 1: it uses the same camera values)

// ---- post passes (openbf2_bloom, openbf2_polish) ----             2005   2010   2015   2020   2026
#define OBF2_BLOOM_STRENGTH      OBF2_PICK(  0.60,  0.60,  0.60,  0.70,  0.90  )   // light that bright spots give to the darker pixels around them (an evenly bright sky stays)
#define OBF2_BLOOM_THRESHOLD     OBF2_PICK(  0.85,  0.85,  0.85,  0.85,  0.82  )   // brightness where bloom starts (0..1)
#define OBF2_BLOOM_KNEE          0.10                                              // softness of that start
#define OBF2_BLOOM_INNER         0.012                                             // radius of the inner ring, in picture heights
#define OBF2_BLOOM_OUTER         OBF2_PICK(  0.035, 0.035, 0.035, 0.035, 0.045 )   // radius of the outer ring
#define OBF2_BLOOM_TINT          0.70                                              // 0 = white bloom, 1 = bloom keeps the colour of the bright spot
#define OBF2_SHARPEN             OBF2_PICK(  0.11,  0.11,  0.11,  0.11,  0.13  )   // sharpening of single pixels
#define OBF2_CLARITY             OBF2_PICK(  0.0,   0.0,   0.0,   0.18,  0.35  )   // local contrast: difference to the average of the surroundings
#define OBF2_CLARITY_RADIUS      0.014                                             // size of the surroundings, in picture heights (15 pixels at 1080)
#define OBF2_CLARITY_LIMIT       0.050                                             // most that local contrast may change a pixel (0..1), against bright edges around dark objects

#endif
