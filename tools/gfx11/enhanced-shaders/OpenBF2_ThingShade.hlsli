// OpenBF2: the sun on soldiers, vehicles and weapons (both versions of 2026). Own code. Include after OpenBF2_CloudShade.hlsli (it uses OBF2ClipToWorld), in "2026 realistic" also after
// OpenBF2_RealLight.hlsli, inside `#if OBF2_SHARP_SUN && OBF2_SM5`. "2026 faithful" takes the shade of the level only: the light of the sky stays, so a full shade is as bright as in the original game.
//
// The original game darkens the whole thing when it stands in a shade. Here the shade of a house or a tree falls over it where it really falls: the edge that lies on the ground runs on over the legs
// of a soldier and the side of a tank. The light of the sun has two values that a sun does not need. Geom/EnhancedStand.h puts this into them:
//   Lights[0].pos           ground under the thing: height = y + x * (x of the world) + z * (z of the world). Far below everything when it stands on an object or flies
//   Lights[0].attenuation   what the colour of the sun was multiplied with for the shade of the whole thing
//   Lights[0].specularColor.w   where the shade of a mountain ends at this thing (OpenBF2_HillShade.hlsli)
#ifndef OBF2_THINGSHADE_HLSLI
#define OBF2_THINGSHADE_HLSLI
#include "shaders/OpenBF2_GroundShadow.hlsli"
#if OBF2_REALISM
#include "shaders/OpenBF2_HandShade.hlsli"
#endif

float4 OBF2SunDirection;       // from the sun to the scene, world space

float OBF2_SunHeld(float held) { return held >= 0.0009 && held <= 1.0 ? held : 1.0; }          // a program without this feature leaves any number here

float obf2ThingShadowAt(float2 place)
{
	float2 uv = (place - OBF2GroundShadow[0].xy) * OBF2GroundShadow[0].zw;
	return all(abs(uv - 0.5) < 0.5) ? obf2GroundShadowNear(uv * OBF2GroundShadow[1].xy) : 1.0;
}

// Share of the sun at this pixel from the shades of the level. stock = the same from the original game. ground = Lights[0].pos, clip = the interpolated clip position.
float obf2ThingSunLevel(float4 clip, float3 ground, float stock)
{
#if OBF2_REALISM
	if (OBF2GroundShadow[1].z <= 0.0 && OBF2RealLight[0].w <= 0.0 && !OBF2_SunMapOn()) return stock;
#else
	if (OBF2GroundShadow[1].z <= 0.0 && !OBF2_SunMapOn()) return stock;
#endif
	float3 place = OBF2_SunMapWorld(clip);
	float above = place.y - ground.y - dot(ground.xz, place.xz);
	bool onObject = above > 1.0e5;                                                             // it stands on an object: nothing is known of the ground
	float share = onObject ? stock : lerp(stock, 1.0, smoothstep(12.0, 30.0, above));           // a helicopter in the air has the sun, also over a forest
	float near = onObject || OBF2GroundShadow[1].w > 0.0 ? 0.0 : OBF2GroundShadow[1].z * saturate(2.0 - above / 3.0);     // the map holds the ground: good for things up to 3 m, not used above 6 m
	[branch] if (near > 0.0)
	{
		// The ray of the sun through this pixel meets the ground behind the thing. Where the ground there has the sun, the pixel has it too. The ground right below is the second witness: a wall
		// behind a soldier must not make him dark.
		float3 toSun = -OBF2SunDirection.xyz;
		float2 behind = place.xz - toSun.xz * (above / max(toSun.y - dot(ground.xz, toSun.xz), 0.15));
		float lit = obf2ThingShadowAt(behind);
		[branch] if (lit < 0.99) lit = max(lit, obf2ThingShadowAt(place.xz));
		share = lerp(share, lit, near);
	}
	// The sun map (switch sunMap) knows the shadows of houses at each height. A dark value from the ground under the thing does not count then, when a house gave it.
	return OBF2_SunMapThing(share, place, float3(place.x, place.y - (onObject ? 0.0 : clamp(above, 0.0, 30.0)), place.z), 1.0);
}

// Share of the sun at this pixel, without the shadow that the thing throws on itself in the shadow map of the game. Call it before OBF2_RealLight: the weapon in your hands also hides the sky from its own
// parts and from the hands (switch handShade), and that goes into obf2Relief.
// asked = false: the sun gives this pixel nothing (it looks away from the sun and has no highlight), so the answer does not matter: only what goes into obf2Relief is worked out.
float OBF2_ThingSun(float4 clip, float3 ground, float stock, float hillEdge, bool asked)
{
	float hill = OBF2_HillThing(OBF2_SunMapWorld(clip), hillEdge);
	float own = 1.0, level = 0.0;
#if OBF2_REALISM
	float2 hand = OBF2_HandShade(clip, -OBF2SunDirection.xyz, asked);
	obf2Relief *= hand.y;
	own = hand.x;
#endif
	[branch] if (asked && own * hill > 0.0) level = obf2ThingSunLevel(clip, ground, stock);      // behind a mountain or in the shade of the weapon itself no search
	return own * min(level, hill);
}
#endif
