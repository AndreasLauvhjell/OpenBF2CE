// OpenBF2: smoke with light pictures from six sides ("2026 realistic", switch openbf2.gfx.enhanced.sixWaySmoke, off by default). Own code. Include after OpenBF2_SmokeLight.hlsli, only where the
// engine sets the three parameters below (Particles.fx).
//
// A smoke picture X.dds can have two more pictures beside it, X_6a.dds and X_6b.dds. They hold how bright each pixel is when light comes from the right, the left, above, below, behind and in front,
// traced through a cloud with the opacity of X.dds. So each lump of the smoke gets its own light and shade from the real direction of the sun, the sky and the lamps. The opacity is not touched, and
// where a picture has no light pictures the ball of OpenBF2_SmokeLight.hlsli stays. Format: tools/gfx11/six-way-smoke/README.md.
#ifndef OBF2_SIXWAYSMOKE_HLSLI
#define OBF2_SIXWAYSMOKE_HLSLI

texture OBF2SixA : OBF2SixA;        // light from the right, above, behind the smoke
texture OBF2SixB : OBF2SixB;        // light from the left, below, the camera; alpha 1 = this pixel has light pictures
float OBF2SixOn : OBF2SixOn;        // 1 = they belong to the texture that is set now

sampler obf2SixASampler = sampler_state
{
	Texture = <OBF2SixA>;
	MinFilter = Linear;
	MagFilter = Linear;
	MipFilter = FILTER_PARTICLE_MIP;
	AddressU = Clamp;
	AddressV = Clamp;
};

sampler obf2SixBSampler = sampler_state
{
	Texture = <OBF2SixB>;
	MinFilter = Linear;
	MagFilter = Linear;
	MipFilter = FILTER_PARTICLE_MIP;
	AddressU = Clamp;
	AddressV = Clamp;
};

// Brightness for light from one direction, 1 = a white wall that the same light meets straight on. to = direction to the light, length 1: x and y as the picture, z = away from the camera.
float obf2SixLight(float3 to, float3 plus, float3 minus)
{
	return dot(to * to, to > 0.0 ? plus : minus);
}

// Call it between OBF2_SmokeBall and OBF2_SmokeRoom. place, next = where the two frames lie in the picture book, slope = ddx and ddy of place, blend = share of the second frame, turn = sine and
// cosine by which the vertex shader turned the picture. toSun, up: as in OBF2_SmokeBall. colour = colour of the smoke from X.dds. ball = place on the picture; comes back as the side that this lump
// shows, for the light of walls and lamps.
void OBF2_SixWaySmoke(float2 place, float2 next, float4 slope, float blend, float2 turn, float3 toSun, float up, inout float3 colour, inout float2 ball)
{
	float4 a = lerp(tex2Dgrad(obf2SixASampler, place, slope.xy, slope.zw), tex2Dgrad(obf2SixASampler, next, slope.xy, slope.zw), blend);
	float4 b = lerp(tex2Dgrad(obf2SixBSampler, place, slope.xy, slope.zw), tex2Dgrad(obf2SixBSampler, next, slope.xy, slope.zw), blend);
	float share = b.a;
	float3 plus = 2.0 * a.rgb * a.rgb, minus = 2.0 * b.rgb * b.rgb;

	// The picture turns and the light does not: directions go into the axes of the picture.
	float3 sun = float3(toSun.x * turn.y - toSun.y * turn.x, toSun.x * turn.x + toSun.y * turn.y, toSun.z);
	float level = sqrt(saturate(1.0 - up * up));
	float3 sky = float3(-level * turn.x, level * turn.y, up);

	float lit = min(obf2SixLight(sun, plus, minus) * OBF2_SMOKE_SIX, OBF2_SMOKE_SUN_MOST);
	obf2SmokeLit = lerp(obf2SmokeLit, lerp(obf2SmokeSeen, obf2SmokeShare, OBF2_SMOKE_BALL) * lit, share);

	// The sky is a half ball of light, the ground the other half.
	float high = dot(1.0 + sky, plus) + dot(1.0 - sky, minus), low = dot(1.0 - sky, plus) + dot(1.0 + sky, minus);
	obf2SmokeSky = lerp(obf2SmokeSky, high / max(high + low, 1e-3), share);
	obf2SmokeOpen = lerp(1.0, (high + low) * 0.3333, share);

	// Which way this lump looks, back in the axes of the screen
	float2 side = (plus.xy - minus.xy) / max(plus.xy + minus.xy, 1e-3);
	ball = lerp(ball, float2(side.x * turn.y + side.y * turn.x, side.y * turn.y - side.x * turn.x), share);

	// The picture of the game has light from above painted in: with the light pictures it would count twice.
	float3 plain = lerp(tex2Dlod(diffuseSampler, float4(place, 0.0, 4.0)).rgb, tex2Dlod(diffuseSampler, float4(next, 0.0, 4.0)).rgb, blend);
	colour = lerp(colour, plain, OBF2_SMOKE_PAINTED * share);
}
#endif
