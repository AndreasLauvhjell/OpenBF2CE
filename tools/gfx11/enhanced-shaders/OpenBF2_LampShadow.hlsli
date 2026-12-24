// OpenBF2: do walls stand between a lamp and this pixel? (openbf2.gfx.enhanced.lampShadow, both versions of 2026). Own code. Include only inside `#if OBF2_SM5`.
// Include after OBF2_FetchLampShadow (OpenBF2_ManyLightsTex.hlsli). The picture of each lamp is made by Geom/EnhancedLampShadow.cpp and openbf2_lampshadow.fx: a block of 3 x 2 sides (+x -x +y / -y +z -z), the way as a share of 256 m.
#ifndef OBF2_LAMPSHADOW_HLSLI
#define OBF2_LAMPSHADOW_HLSLI

texture OBF2LampShadowMap;
sampler OBF2LampShadowSampler = sampler_state { Texture = (OBF2LampShadowMap); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2LampShadowParams;       // x, y = size of one texel in the whole texture, z = texels on a side, w = 1 when there are pictures, 2 = with soft edges (openbf2.gfx.enhanced.lampShadowSoft)

// Metres from the middle to the edge of the light: a fire is wide and gives a soft shadow, a shot a sharp one. The caller sets it before OBF2_LampShadow; 0 = sharp.
static float obf2LampSize = 0.0;

// The mean of `count` places on a disc round `at` (texels of a side). wanted > 0: the mean way of what stands before `limit`, as a share of 256 m, 0 = nothing. Else: the part that the light reaches.
float obf2LampDisc(float2 at, float radius, float2 sideCorner, float limit, float turn, int count, bool wayWanted)
{
	float sum = 0.0, hits = 0.0;
	[loop] for (int i = 0; i < count; ++i)
	{
		float a = turn + i * 2.39996, r = radius * sqrt((i + 0.5) / count);                       // a spiral with even spaces
		float2 texel = clamp(floor(at + r * float2(cos(a), sin(a)) + 0.5), 0.0, OBF2LampShadowParams.z - 1.0);      // never into the next side
		float wall = tex2Dlod(OBF2LampShadowSampler, float4((sideCorner + texel + 0.5) * OBF2LampShadowParams.xy, 0, 0)).r;
		if (wall < limit) { sum += wall; hits += 1.0; }
	}
	if (wayWanted) return hits > 0.0 ? sum / hits : 0.0;
	return 1.0 - hits / count;
}

// 1 = the light reaches the pixel, 0 = something stands between, soft over one texel or more. light = its number in the list.
// List: xyz the place of the picture, w its number (-1 = the light has none), + 0.5 when things that move stand in the light: then some sides have a picture of this frame.
// normal = away from the surface, zero for smoke and air.
float OBF2_LampShadow(float light, float3 worldPos, float3 normal)
{
	float4 lamp = OBF2_FetchLampShadow(light);
	if (lamp.w < -0.5 || OBF2LampShadowParams.w < 0.5) return 1.0;
	float3 way = worldPos - lamp.xyz;
	float size = OBF2LampShadowParams.z;
	float reach = length(way);
	way += normal * (0.02 + reach * 3.0 / size);                 // a texel is 2 / size of the way wide: a surface must not lie in its own shade
	reach = length(way);
	float3 a = abs(way);
	float ahead = max(a.x, max(a.y, a.z));
	if (reach < 0.4) return 1.0;                                  // the glass of a lamp, Slice::own in EnhancedLampShadow.cpp
	// The sides and their axes as in drawSlice of EnhancedLampShadow.cpp
	float side;
	float2 at;
	if (a.x >= ahead) { side = way.x > 0.0 ? 0.0 : 1.0; at = way.zy; }
	else if (a.y >= ahead) { side = way.y > 0.0 ? 2.0 : 3.0; at = way.xz; }
	else { side = way.z > 0.0 ? 4.0 : 5.0; at = way.xy; }
	at = float2(at.x, -at.y) / ahead * (0.5 * (size - 4.0)) + 0.5 * size - 0.5;
	float2 corner = floor(at), part = at - corner;
	float columns = floor(1.0 / (OBF2LampShadowParams.x * 3.0 * size) + 0.01);                   // blocks side by side: columnsOf in EnhancedLampShadow.cpp
	float number = floor(lamp.w);
	[branch] if (lamp.w - number > 0.25)
	{
		float4 sides = OBF2_FetchLampShadow(light + 1024.0);     // two numbers of 12 bits in x, y and z, w = the first block for things that move
		float two = side < 1.5 ? sides.x : side < 3.5 ? sides.y : sides.z;
		float live = fmod(side, 2.0) < 0.5 ? fmod(two, 4096.0) : floor(two / 4096.0);
		if (live > 0.5) { live -= 1.0; number = sides.w + floor(live / 6.0 + 0.01); side = fmod(live + 0.01, 6.0); side = floor(side); }
	}
	float2 block = float2(fmod(number, columns) * 3.0, floor(number / columns + 0.001) * 2.0) + float2(fmod(side, 3.0), floor(side / 3.0));
	[branch] if (OBF2LampShadowParams.w > 1.5 && obf2LampSize > 0.0)
	{
		// The half shade is as wide as the light looks from the wall that stops it. texels = those for a slope of 1 in the picture
		float texels = 0.5 * (size - 4.0), widest = 0.05 * size;
		float search = min(obf2LampSize * texels * 3.0 / reach, widest);                       // finds a wall that stands a quarter of the way from the light, or farther
		if (search > 1.0)
		{
			float turn = 6.2832 * frac(sin(dot(frac(worldPos * 7.31), float3(12.9898, 78.233, 37.719))) * 43758.5453);      // fixed to the place in the world: it does not swim
			float bias = 0.03 + reach * 0.35 / texels;
			float wall = 256.0 * obf2LampDisc(at, search, block * size, (reach - bias * search) / 256.0, turn, 8, true);
			float wide = wall > 0.0 ? min(obf2LampSize * texels * (1.0 / max(wall, 0.1) - 1.0 / reach), widest) : 0.0;
			if (wide > 1.0) return obf2LampDisc(at, wide, block * size, (reach - bias * wide) / 256.0, turn, 16, false);
		}
	}
	float2 uv = (block * size + corner + 0.5) * OBF2LampShadowParams.xy;
	float2 next = OBF2LampShadowParams.xy;
	float4 walls = float4(tex2Dlod(OBF2LampShadowSampler, float4(uv, 0, 0)).r, tex2Dlod(OBF2LampShadowSampler, float4(uv.x + next.x, uv.y, 0, 0)).r,
		tex2Dlod(OBF2LampShadowSampler, float4(uv.x, uv.y + next.y, 0, 0)).r, tex2Dlod(OBF2LampShadowSampler, float4(uv + next, 0, 0)).r);
	float4 lit = step(reach * (1.0 / 256.0) - 0.03 / 256.0, walls);
	return lerp(lerp(lit.x, lit.y, part.x), lerp(lit.z, lit.w, part.x), part.y);
}
#endif
