// OpenBF2: do walls stand between a lamp and this pixel? (openbf2.gfx.enhanced.lampShadow, both versions of 2026). Own code. Include only inside `#if OBF2_SM5`.
// Include after OBF2_FetchLampShadow (OpenBF2_ManyLightsTex.hlsli). The picture of each lamp is made by Geom/EnhancedLampShadow.cpp and openbf2_lampshadow.fx: a block of 3 x 2 sides (+x -x +y / -y +z -z), the way as a share of 256 m.
#ifndef OBF2_LAMPSHADOW_HLSLI
#define OBF2_LAMPSHADOW_HLSLI

texture OBF2LampShadowMap;
sampler OBF2LampShadowSampler = sampler_state { Texture = (OBF2LampShadowMap); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2LampShadowParams;       // x, y = size of one texel in the whole texture, z = texels on a side, w = 1 when there are pictures, 2 = with soft edges (openbf2.gfx.enhanced.lampShadowSoft)

// Metres from the middle to the edge of the light: a fire is wide and gives a soft shadow, a shot a sharp one. The caller sets it before OBF2_LampShadow; 0 = sharp.
static float obf2LampSize = 0.0;

// Metres before a leaf or a trunk that throw no shadow on it: its own crown, which moves in the wind while the picture stands still. The caller sets it for plants, 0 = a surface.
static float obf2LampLift = 0.0;

// Metres that the mesh on the screen can lie inside the one in the picture: that is the finest one, and a round tank farther away has flat sides. The caller sets it from the distance to the camera.
static float obf2LampSimpler = 0.0;
float obf2SimplerAt(float metres) { return 0.12 * smoothstep(12.0, 45.0, metres); }       // as obf2SunMapSimpler

static float3 obf2LampPlane = float3(0, 0, 0);     // the normal of the surface along the axes of the side: right, up, ahead. All zero = no surface
static float obf2LampDepth = 0.0;                  // normal . way from the lamp, below 0

// How far the light has to get in these four texels (each one inside the side) to reach the surface. The surface is a plane, so each texel has its own way to it: walls get no stripes, and a wall right before
// a floor still counts. All the maths of a texel stands here once, for four texels at a time: written per texel, the compiler took seconds longer for each shader.
float4 obf2LampLimit(float4 x, float4 y, float reach)
{
	float size = OBF2LampShadowParams.z;
	float4 right = (x - 0.5 * size + 0.5) / (0.5 * (size - 4.0)), up = (0.5 * size - 0.5 - y) / (0.5 * (size - 4.0));
	float4 down = obf2LampPlane.x * right + obf2LampPlane.y * up + obf2LampPlane.z;
	float4 limit = obf2LampDepth < 0.0 && down < -1e-4 ? clamp(obf2LampDepth * sqrt(1.0 + right * right + up * up) / min(down, -1e-4), 0.5 * reach, 1.5 * reach) : reach;
	return limit - (0.03 + reach * 0.001 + obf2LampLift);                                      // 0.001: the picture has 11 bits
}

// Metres to the first thing in this texel
float obf2LampAt(float2 texel, float2 sideCorner) { return tex2Dlod(OBF2LampShadowSampler, float4((sideCorner + texel + 0.5) * OBF2LampShadowParams.xy, 0, 0)).r * 256.0; }

// `count` places on a disc round `at` (texels of a side). x = the part that the light reaches, y = the mean way in metres of what stands before the surface, 0 = nothing
float2 obf2LampDisc(float2 at, float radius, float2 sideCorner, float reach, float turn, int count)
{
	float way = 0.0, hits = 0.0;
	[loop] for (int i = 0; i < count; ++i)
	{
		float a = turn + i * 2.39996, r = radius * sqrt((i + 0.5) / count);                       // a spiral with even spaces
		float2 texel = clamp(floor(at + r * float2(cos(a), sin(a)) + 0.5), 0.0, OBF2LampShadowParams.z - 1.0);
		float there = obf2LampAt(texel, sideCorner);
		if (there < obf2LampLimit(texel.x, texel.y, reach).x) { way += there; hits += 1.0; }
	}
	return float2(1.0 - hits / count, hits > 0.0 ? way / hits : 0.0);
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
	bool surface = dot(normal, normal) > 0.01 && obf2LampLift <= 0.0;
	float front = 1.0;
	if (surface)
	{
		// The back of a wall gets no light through the wall, also not the little that the soft shading of the lights gives there. A wide fire reaches a little round the edge.
		front = saturate((obf2LampSize - dot(normal, way)) / max(reach, 0.05) * 25.0);
		if (front <= 0.0) return 0.0;
		way += normal * (0.02 + reach * 1.5 / size + obf2LampSimpler);             // a texel is 2 / size of the way wide: a surface must not lie in its own shade
		reach = length(way);
	}
	float3 a = abs(way);
	float ahead = max(a.x, max(a.y, a.z));
	if (reach < 0.12) return front;                               // the light itself
	// The sides and their axes as in drawSlice of EnhancedLampShadow.cpp
	float side;
	float2 at;
	if (a.x >= ahead) { side = way.x > 0.0 ? 0.0 : 1.0; at = way.zy; obf2LampPlane = float3(normal.z, normal.y, way.x > 0.0 ? normal.x : -normal.x); }
	else if (a.y >= ahead) { side = way.y > 0.0 ? 2.0 : 3.0; at = way.xz; obf2LampPlane = float3(normal.x, normal.z, way.y > 0.0 ? normal.y : -normal.y); }
	else { side = way.z > 0.0 ? 4.0 : 5.0; at = way.xy; obf2LampPlane = float3(normal.x, normal.y, way.z > 0.0 ? normal.z : -normal.z); }
	if (!surface) obf2LampPlane = float3(0, 0, 0);
	obf2LampDepth = dot(normal, way);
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
			float wide = search, soft = -1.0;
			[loop] for (int turnNo = 0; turnNo < 2; ++turnNo)                                        // first 8 places to find the wall, then 16 in the width of the half shade
			{
				float2 found = obf2LampDisc(at, wide, block * size, reach, turn, turnNo ? 16 : 8);
				if (turnNo) { soft = found.x; break; }
				wide = found.y > 0.0 ? min(obf2LampSize * texels * (1.0 / max(found.y, 0.1) - 1.0 / reach), widest) : 0.0;
				if (wide <= 1.0) break;
			}
			if (soft >= 0.0) return front * soft;
		}
	}
	float2 low = block * size;
	float4 x = clamp(corner.x + float4(0, 1, 0, 1), 0.0, size - 1.0), y = clamp(corner.y + float4(0, 0, 1, 1), 0.0, size - 1.0);      // never into the next side
	float4 there = float4(obf2LampAt(float2(x.x, y.x), low), obf2LampAt(float2(x.y, y.y), low), obf2LampAt(float2(x.z, y.z), low), obf2LampAt(float2(x.w, y.w), low));
	float4 open = there < obf2LampLimit(x, y, reach) ? 0.0 : 1.0;
	open.xy = lerp(open.xz, open.yw, part.x);
	return front * lerp(open.x, open.y, part.y);
}
#endif
