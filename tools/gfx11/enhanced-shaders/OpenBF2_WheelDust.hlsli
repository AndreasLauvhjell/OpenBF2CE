// OpenBF2: dust of wheels and tracks, and large smoke, look like a cloud and not like round pictures that lie over each other ("2026 realistic", switches openbf2.gfx.enhanced.wheelDust and
// openbf2.gfx.enhanced.smokeShape, both off by default). Own code. Include inside `#if OBF2_REALISM && OBF2_SM5`, after OpenBF2_Strength.fxh.
//
// Each picture gets billows: thick and thin places that roll while the picture gets older, and that are lit from the side of the sun. The picture of the game stays under them.
//
// Smoke is cover, so a cloud must hide exactly as much as before. The billows change the alpha of a pixel by a factor whose mean over the billows is 1, and the swing gets smaller where the factor
// would go over the top. So the mean alpha of a picture stays, and because each picture has billows of its own, the mean of what one sees through many of them stays too. Size, number and life of the
// pictures come from the game and are not touched. Test: test-cloud-cover.py.
//
// The renderer writes the strength below zero into the light colour of the template, which no shader reads (Geom/ParticleSystem/ParticleRendererGpu.inl, psmMarkClouds).
#ifndef OBF2_WHEELDUST_HLSLI
#define OBF2_WHEELDUST_HLSLI

// Vertex shader: x = strength of the dust, y = strength of the smoke, from the parameters of the template.
float2 OBF2_CloudKind(float4 lightColour) { return saturate(-lightColour.xy); }

float obf2CloudRandom(float3 cell)
{
	float3 p = frac(cell * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return frac((p.x + p.y) * p.z);
}

// Smooth values, mean 0, about -1..1. at.z = time
float obf2CloudHills(float3 at)
{
	float3 cell = floor(at), part = at - cell;
	part = part * part * (3.0 - 2.0 * part);
	float4 low, high;
	low.x = obf2CloudRandom(cell);                     low.y = obf2CloudRandom(cell + float3(1, 0, 0));
	low.z = obf2CloudRandom(cell + float3(0, 1, 0));   low.w = obf2CloudRandom(cell + float3(1, 1, 0));
	high.x = obf2CloudRandom(cell + float3(0, 0, 1));  high.y = obf2CloudRandom(cell + float3(1, 0, 1));
	high.z = obf2CloudRandom(cell + float3(0, 1, 1));  high.w = obf2CloudRandom(cell + float3(1, 1, 1));
	float4 now = lerp(low, high, part.z);
	float2 line2 = lerp(now.xz, now.yw, part.x);
	return lerp(line2.x, line2.y, part.y) * 2.0 - 1.0;
}

float obf2CloudBillows(float3 at)
{
	return obf2CloudHills(at) + 0.5 * obf2CloudHills(at * float3(2.1, 2.1, 1.6) + 17.3) + 0.25 * obf2CloudHills(at * float3(4.3, 4.3, 2.4) + 41.9);
}

// ball = place on the picture (-1..1, does not turn with the texture), toSun = direction to the sun in the same axes, kind = OBF2_CloudKind, age = 0..1, own = another number 0..1 for each picture that
// stays the same all its life, size = half a side in metres. Changes colour and alpha of the finished picture.
void OBF2_CloudShape(inout float4 colour, float2 ball, float2 toSun, float2 kind, float age, float own, float size)
{
	float strength = max(kind.x, kind.y);
	[branch] if (strength > 0.0 && colour.a > 0.002)
	{
		float dusty = kind.x > 0.0 ? 1.0 : 0.0;
		// A billow is about a third of the picture, but never larger than 1.5 m. It gets larger with the picture, as in a real cloud.
		float3 at = float3(ball * max(1.5, size / 1.5) + float2(own * 61.0, own * 37.0), own * 53.0 + age * lerp(OBF2_CLOUD_ROLL_SMOKE, OBF2_CLOUD_ROLL_DUST, dusty));
		at.y -= age * 1.5;                                                    // it rolls upwards
		float thick = obf2CloudBillows(at);
		float swing = strength * lerp(OBF2_CLOUD_SMOKE, OBF2_CLOUD_DUST, dusty) * lerp(0.6, 1.0, age);
		float room = min(1.0, (1.0 - colour.a) / colour.a);                   // up to alpha 1 and down to 0 the same way: the mean stays
		float side = thick - obf2CloudBillows(at + float3(toSun * 0.35, 0.0));      // above zero where a billow looks to the sun
		colour.a *= 1.0 + clamp(thick * swing, -1.0, 1.0) * room;
		colour.rgb *= 1.0 + clamp(side * strength * OBF2_CLOUD_LIGHT, -0.5, 0.5);
	}
}
#endif
