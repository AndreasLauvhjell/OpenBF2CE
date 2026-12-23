// OpenBF2: waves that break on the shore and leave foam (openbf2.gfx.enhanced.waterFoam, off by default). Own code from the usual rule that waves in shallow water move with sqrt(g * depth).
// Include after OpenBF2_WaterMirror.hlsli, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The depth comes from the height map of the level, straight down, so the foam stays where it is when the camera moves. (The depth in OpenBF2_WaterDepth.hlsli is along the view, for the colour.)
// A band of foam runs towards the bank, slower as the water gets shallow. Its front is sharp, and behind it the foam breaks up into a net and goes away. Only the colour of the water changes: the
// surface stays as it is, and nothing stands out of the water.
//
//   OBF2WaterFoamMap    texture: y = height of the ground in metres (Geom/EnhancedRealLight.cpp, the map of the fog)
//   OBF2WaterFoam[3]    0: x = metres to a part of the map, y = time 0..1 in 100 seconds, z = strength (0 = off), w = 0 on lakes and rivers, 1 on the sea;  1: rgb light of the sun;  2: rgb light of the sky
#ifndef OBF2_WATERFOAM_HLSLI
#define OBF2_WATERFOAM_HLSLI

texture OBF2WaterFoamMap;
sampler OBF2WaterFoamSampler = sampler_state { Texture = (OBF2WaterFoamMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2WaterFoam[3];

float2 obf2FoamRandom(float2 cell)
{
	float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return frac((p.xx + p.yz) * p.zy);
}

// 0 in the middle of a hole, about 1 on the lines between the holes: foam on water is a net. at = in holes.
float obf2FoamNet(float2 at)
{
	float2 cell = floor(at), part = at - cell;
	float near1 = 8.0, near2 = 8.0;
	[unroll] for (int y = -1; y <= 1; ++y)
		[unroll] for (int x = -1; x <= 1; ++x)
		{
			float2 away = float2(x, y) + obf2FoamRandom(cell + float2(x, y)) - part;
			float d = dot(away, away);
			near2 = min(near2, max(near1, d));
			near1 = min(near1, d);
		}
	return 1.0 - saturate((sqrt(near2) - sqrt(near1)) * 2.2);
}

// Smooth values 0..1, about one hill for each step of `at`.
float obf2FoamHills(float2 at)
{
	float2 cell = floor(at), part = at - cell;
	part = part * part * (3.0 - 2.0 * part);
	float a = obf2FoamRandom(cell).x, b = obf2FoamRandom(cell + float2(1, 0)).x, c = obf2FoamRandom(cell + float2(0, 1)).x, d = obf2FoamRandom(cell + float2(1, 1)).x;
	return lerp(lerp(a, b, part.x), lerp(c, d, part.x), part.y);
}

// How much foam lies at a depth (metres), 0..1, without the net. place = world x, z.
float obf2FoamAmount(float2 place, float deep)
{
	float sea = OBF2WaterFoam[0].w;
	float reach = lerp(OBF2_FOAM_LAKE, OBF2_FOAM_SEA, sea);
	float way = sqrt(saturate(deep / reach));                                     // even in time, because waves slow down
	float uneven = obf2FoamHills(place * 0.045);                                  // the waves do not come in one straight line
	float turn = way * lerp(1.2, 1.7, sea) + uneven * 1.5 + OBF2WaterFoam[0].y * OBF2_FOAM_WAVES;
	float wave = floor(turn), behind = turn - wave;                               // 0 = the front, 1 = where the next front comes
	wave -= OBF2_FOAM_WAVES * floor(wave / OBF2_FOAM_WAVES);                      // the same number again when the clock starts again
	float size = obf2FoamHills(place * 0.09 + obf2FoamRandom(float2(wave, 3.0)) * 50.0);        // no two waves are the same
	float band = exp(-behind * 4.5) * smoothstep(0.0, 0.03, behind);
	band *= smoothstep(1.0, 0.55, way) * smoothstep(0.15, 0.6, size + 0.25 * sea);
	float edge = exp(-deep * lerp(22.0, 14.0, sea)) * (0.35 + 0.65 * exp(-behind * 2.0));      // the last thin water on the sand
	return saturate(max(band * lerp(0.45, 1.0, sea), edge * lerp(0.4, 0.8, sea)));
}

// water = colour and alpha for the usual blending, mapAlpha = how much water the map shows here (the alpha of the original water), world = position of the water, metres = distance from the camera, normal = with ripples, shade = 1 in the sun.
float4 OBF2_WaterFoamOver(float4 water, float mapAlpha, float3 world, float metres, float3 normal, float shade)
{
	float strength = OBF2WaterFoam[0].z * saturate(2.0 - metres / 150.0);
	float2 uv = world.xz * OBF2WaterFoam[0].x + 0.5;
	strength *= saturate((0.499 - max(abs(uv.x - 0.5), abs(uv.y - 0.5))) * 40.0);      // no edge where the map of the foam ends
	[branch] if (strength > 0.0)
	{
		float deep = world.y - tex2Dlod(OBF2WaterFoamSampler, float4(uv, 0, 0)).y;
		[branch] if (deep > -0.3 && deep < OBF2_FOAM_SEA)
		{
			float amount = obf2FoamAmount(world.xz, max(deep, 0.0));
			float2 at = world.xz + clamp(normal.xz, -1.0, 1.0) * 0.12;            // the ripples carry it
			at += float2(obf2FoamHills(at * 1.9), obf2FoamHills(at * 1.9 + 31.4)) * 0.7;      // no straight lines
			float net = max(obf2FoamNet(at * 2.3), 0.8 * obf2FoamNet(at * 6.1 + 7.7));
			float covers = smoothstep(1.0 - amount, 1.45 - amount, net + 0.15);
			covers = lerp(covers * saturate(amount * 5.0 - 0.3), amount * 0.55, saturate(metres / 40.0 - 0.3));  // far away the net is finer than a pixel
			covers *= strength * saturate(mapAlpha * 8.0);                        // where the map shows no water there is no foam. Not water.a: with waterDepthColor that is nearly 0 in the last clear centimetres
			float3 foam = min(OBF2_FOAM_WHITE * (OBF2WaterFoam[1].rgb * shade + OBF2WaterFoam[2].rgb), 0.92);
			float alpha = water.a + covers - water.a * covers;
			water = float4((foam * covers + water.rgb * water.a * (1.0 - covers)) / max(alpha, 0.001), alpha);
		}
	}
	return water;
}
#endif
