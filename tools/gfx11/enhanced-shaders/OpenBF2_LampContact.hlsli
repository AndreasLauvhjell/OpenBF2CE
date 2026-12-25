// OpenBF2: the last half metre between a thing and the light of a lamp, a fire or an explosion (switch openbf2.gfx.enhanced.lampContact, both zips of 2026, needs manyLights). Own code, the usual method of
// contact shadows from the picture. Include only from OpenBF2_ManyLightsTex.hlsli.
//
// The shadow pictures of the lamps (OpenBF2_LampShadow.hlsli) have texels of 5 to 20 cm, and a surface is moved by more than that before it asks, or it would lie in its own shade. So a boot, a wheel, a
// kerb or a crate has no shadow where it touches the ground, and a lamp without a picture has none at all. Here a short ray goes from the pixel towards the lamp, through the picture of the frame before.
//   * The two lamps that give most at this pixel get a ray. The shares of all others stay.
//   * It only takes away light of that lamp that has come this far. The sun, the sky and the light maps do not change: the sun has its own short shadow (openbf2_bounce.fx).
//   * A thing that has moved since the last frame, and the weapon in your hands, do not lie in the picture where they are now. They get no shadow from this, not a wrong one.
// Soldiers do not get it (they do throw it): nobody hides better than before.
#ifndef OBF2_LAMPCONTACT_HLSLI
#define OBF2_LAMPCONTACT_HLSLI
#include "shaders/OpenBF2_ScreenPicture.hlsli"

#define OBF2_CONTACT_REACH 0.5           // metres
#define OBF2_CONTACT_FAR float2(18.0, 28.0)      // metres from the camera: here it fades. There a pixel is as wide as the shadow
#define OBF2_CONTACT_STEPS 10

// 1 = the light of the lamp arrives. normal = away from the surface, dir = to the lamp, way = metres to it, noise = 0..1
float obf2LampContact(float3 place, float3 normal, float3 dir, float way, float noise)
{
	const float2 fade = OBF2_CONTACT_FAR;
	float3 own = obf2PictureClip(place);
	float reach = min(OBF2_CONTACT_REACH, way - 0.5);                       // not into the body of the lamp
	if (own.z < 0.3 || own.z > fade.y || reach < 0.05) return 1.0;
	float texel = 2.0 * own.z / (length(OBF2StreetMirror[0].xyz) * OBF2StreetMirror[3].y);      // metres that a texel of the picture covers here
	float2 at = obf2PictureAt(own);
	if (any(abs(at - 0.5) > 0.5)) return 1.0;
	// Is this the surface that the picture has here? A texel holds the nearest of four pixels, so on a flat surface it lies up to one and a half texels nearer.
	float3 toEye = -normalize(OBF2StreetMirror[2].xyz);
	float slope = min(1.0 / max(abs(dot(normal, toEye)), 0.05), 12.0);
	float noisy = 0.004 + own.z * 0.0015;                                   // steps of the distance in the picture
	if (abs(tex2Dlod(OBF2StreetSampler, float4(at, 0, 0)).a - own.z) > 0.02 + noisy + 2.0 * texel * slope) return 1.0;

	place += normal * (0.004 + 0.75 * texel);
	float3 start = obf2PictureClip(place), along = obf2PictureWay(dir) * reach;
	float open = 1.0;
	[loop] for (int i = 0; i < OBF2_CONTACT_STEPS; ++i)
	{
		float t = (float(i) + 0.3 + 0.7 * noise) / OBF2_CONTACT_STEPS;
		t *= 0.35 + 0.65 * t;                                              // short steps where the things touch
		float3 on = start + along * t;
		if (on.z < 0.2) break;
		at = obf2PictureAt(on);
		if (any(abs(at - 0.5) > 0.5)) break;
		float behind = on.z - tex2Dlod(OBF2StreetSampler, float4(at, 0, 0)).a;
		if (behind > noisy + 0.5 * texel && behind < 0.12 + 0.02 * own.z + reach * t)        // things have no known thickness: a post is not a wall
		{
			open = smoothstep(0.35, 1.0, t);                               // the shadow map goes on from there; the end is soft
			break;
		}
	}
	return lerp(1.0, open, OBF2StreetMirror[3].w * saturate((fade.y - own.z) / (fade.y - fade.x)));
}
#endif
