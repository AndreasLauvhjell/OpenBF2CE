// OpenBF2: waves that break on the shore and leave foam (openbf2.gfx.enhanced.waterFoam, off by default). Own code from the usual rule that waves in shallow water move with sqrt(g * depth).
// Include after OpenBF2_WaterMirror.hlsli, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The depth comes from the height map of the level, straight down, so the foam stays where it is when the camera moves. (The depth in OpenBF2_WaterDepth.hlsli is along the view, for the colour.)
// A band of foam runs towards the bank, slower as the water gets shallow. Its front is sharp, and behind it round holes open in the foam until it is gone. Only the colour of the water changes: the
// surface stays as it is, and nothing stands out of the water.
//
//   OBF2WaterFoamMap    texture: y = height of the ground in metres (Geom/EnhancedRealLight.cpp, the map of the fog)
//   OBF2WaterFoam[3]    0: x = metres to a part of the map, y = time 0..1 in 100 seconds, z = strength (0 = off), w = 0 on lakes and rivers, 1 on the sea
//                       1: rgb what the sun adds to a white thing in the picture;  2: rgb the same thing in the shade (with realLight from the calculated light, else the colours of the ground)
//                       1: w = 1 when 2: w is known;  2: w = how much of the sun gets through the clouds, 0..1 (enhancedRealSurfaces)
#ifndef OBF2_WATERFOAM_HLSLI
#define OBF2_WATERFOAM_HLSLI

texture OBF2WaterFoamMap;
sampler OBF2WaterFoamSampler = sampler_state { Texture = (OBF2WaterFoamMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2WaterFoam[3];
static float obf2FoamSea = 0.0;           // 1 = open sea, 0 = lake or river. OBF2_WaterFoamOver finds it for each place: on a level with a sea its rivers have the same water

float2 obf2FoamRandom(float2 cell)
{
	float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return frac((p.xx + p.yz) * p.zy);
}

// Round holes of many sizes: 1 in a hole, 0 between the holes. at = in holes.
float obf2FoamHoles(float2 at)
{
	float2 cell = floor(at), part = at - cell;
	float nearest = 8.0;
	[unroll] for (int y = -1; y <= 1; ++y)
		[unroll] for (int x = -1; x <= 1; ++x)
		{
			float2 away = float2(x, y) + obf2FoamRandom(cell + float2(x, y)) - part;
			nearest = min(nearest, dot(away, away));
		}
	return 1.0 - smoothstep(0.15, 0.60, sqrt(nearest));
}

// Smooth values 0..1, about one hill for each step of `at`.
float obf2FoamHills(float2 at)
{
	float2 cell = floor(at), part = at - cell;
	part = part * part * (3.0 - 2.0 * part);
	float a = obf2FoamRandom(cell).x, b = obf2FoamRandom(cell + float2(1, 0)).x, c = obf2FoamRandom(cell + float2(0, 1)).x, d = obf2FoamRandom(cell + float2(1, 1)).x;
	return lerp(lerp(a, b, part.x), lerp(c, d, part.x), part.y);
}

// Foam in this light. The bubbles throw the light round so often that foam looks white in every light: half of the colour of the light goes away (it was brown in the sun and violet in the shade).
float3 obf2FoamColour(float3 light)
{
	light *= OBF2_FOAM_WHITE;
#if OBF2_REALISM
	light = 0.5 * (light + dot(light, float3(0.299, 0.587, 0.114)));
#endif
	return min(light, 0.92);
}

// How much foam lies at a depth (metres), 0..1, without the holes. place = world x, z.
float obf2FoamAmount(float2 place, float deep)
{
	float sea = obf2FoamSea;
	float reach = lerp(OBF2_FOAM_LAKE, OBF2_FOAM_SEA, sea);
	float way = sqrt(saturate(deep / reach));                                     // even in time, because waves slow down
	float uneven = obf2FoamHills(place * 0.045);                                  // the waves do not come in one straight line
	float turn = way * lerp(1.2, 1.7, sea) + uneven * 1.5 + (obf2FoamHills(place * 0.7 + 7.0) - 0.5) * 0.14 + OBF2WaterFoam[0].y * OBF2_FOAM_WAVES;
	float wave = floor(turn), behind = turn - wave;                               // 0 = the front, 1 = where the next front comes
	wave -= OBF2_FOAM_WAVES * floor(wave / OBF2_FOAM_WAVES);                      // the same number again when the clock starts again
	float size = obf2FoamHills(place * 0.09 + obf2FoamRandom(float2(wave, 3.0)) * 50.0);        // no two waves are the same
	float band = exp(-behind * 4.5) * smoothstep(0.0, 0.03, behind);
	band *= smoothstep(1.0, 0.55, way) * smoothstep(0.15, 0.6, size + 0.25 * sea);
	float edge = exp(-deep * lerp(22.0, 14.0, sea)) * (0.35 + 0.65 * exp(-behind * 2.0));      // the last thin water on the sand
	return saturate(max(band * lerp(0.45, 1.0, sea), edge * lerp(0.12, 0.8, sea)));      // still water leaves hardly any foam on its bank
}

// water = colour and alpha for the usual blending, mapAlpha = how much water the map shows here (the alpha of the original water), world = position of the water, metres = distance from the camera, normal = with ripples, shade = 1 in the sun.
static float obf2FoamBlown = 0.0;      // 0..1: the air of a rotor breaks the waves on the beach (OBF2_WaterAirNormal sets it before)
float4 OBF2_WaterFoamOver(float4 water, float mapAlpha, float3 world, float metres, float3 normal, float shade)
{
	float strength = OBF2WaterFoam[0].z * saturate(2.0 - metres / 150.0) * (1.0 - obf2FoamBlown);
	float2 uv = world.xz * OBF2WaterFoam[0].x + 0.5;
	strength *= saturate((0.499 - max(abs(uv.x - 0.5), abs(uv.y - 0.5))) * 40.0);      // no edge where the map of the foam ends
	[branch] if (strength > 0.0)
	{
		float deep = world.y - tex2Dlod(OBF2WaterFoamSampler, float4(uv, 0, 0)).y;
		[branch] if (deep > -0.3 && deep < OBF2_FOAM_SEA)
		{
			// Waves need room. By the sea nearly half of the places 80 m round here lie in deep water, in a river two of eight at most: up and down the river. (Two lines of foam lay in the narrow river of Clean Sweep. Drawn on the height maps of Clean Sweep, Wake Island, Gulf of Oman and Sharqi: the coasts keep their waves, the rivers have none.)
			obf2FoamSea = OBF2WaterFoam[0].w;
			[branch] if (obf2FoamSea > 0.0)
			{
				const float2 round8[8] = { float2(1, 0), float2(0.71, 0.71), float2(0, 1), float2(-0.71, 0.71), float2(-1, 0), float2(-0.71, -0.71), float2(0, -1), float2(0.71, -0.71) };
				float wet = 0.0;
				[loop] for (int k = 0; k < 8; ++k) wet += saturate(world.y - tex2Dlod(OBF2WaterFoamSampler, float4(uv + round8[k] * 80.0 * OBF2WaterFoam[0].x, 0, 0)).y - 0.5);
				obf2FoamSea *= smoothstep(1.8, 2.8, wet);
			}
			// The height map is coarser than the ground that one sees. Where it lies above the water all of the place had the foam of depth 0: a straight row of white pieces along the bank.
			float amount = obf2FoamAmount(world.xz, max(deep, 0.0)) * smoothstep(-0.12, 0.03, deep);
			float2 at = world.xz + clamp(normal.xz, -1.0, 1.0) * 0.12;            // the ripples carry it
			float2 bend = float2(obf2FoamHills(at * 1.9), obf2FoamHills(at * 1.9 + 31.4)) - 0.5;
			float patches = 0.65 * obf2FoamHills(at * 0.8 + float2(3.0, 9.0)) + 0.35 * (bend.y + 0.5);
			float thick = amount * (0.5 + 0.8 * patches);
			at += bend * 0.5;                                                     // no regular holes
			float holes = max(0.95 * obf2FoamHoles(at * 3.3), 0.8 * obf2FoamHoles(at * 8.1 + 7.7));
			float covers = smoothstep(0.0, 0.85, thick * 1.5 - holes * (1.0 - 0.55 * thick)) * clamp(0.2 + 0.95 * thick, 0.0, 0.9);      // thin foam lets the water show
			covers = lerp(covers, amount * 0.5, saturate(metres / 40.0 - 0.3));   // far away the holes are finer than a pixel
			covers *= strength * saturate(mapAlpha * 8.0);                        // where the map shows no water there is no foam. Not water.a: with waterDepthColor that is nearly 0 in the last clear centimetres
			float3 foam = obf2FoamColour(OBF2WaterFoam[1].rgb * shade + OBF2WaterFoam[2].rgb);
			float alpha = water.a + covers - water.a * covers;
			water = float4((foam * covers + water.rgb * water.a * (1.0 - covers)) / max(alpha, 0.001), alpha);
		}
	}
	return water;
}
#endif
