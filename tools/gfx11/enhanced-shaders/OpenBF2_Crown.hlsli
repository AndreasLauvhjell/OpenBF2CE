// OpenBF2: a tree has depth (openbf2.gfx.enhanced.realLight, "2026 realistic"). Own code. Include after OpenBF2_RealLight.hlsli.
//
// The original game lights each leaf by its direction from the middle of the tree only: a leaf deep inside the crown is as bright as one on the outside. Here the crown is an ellipsoid that is
// evenly filled with leaves, and the light of the sun and of the sky gets weaker on its way through it. The renderer finds the ellipsoid (Geom/EnhancedCrown.h, the same formula).
//   OBF2RealLight[4] : y = strength 0..1 (crownShade)   z = 1 when distant trees carry the result in the fourth value of their position
#ifndef OBF2_CROWN_HLSLI
#define OBF2_CROWN_HLSLI

float obf2CrownStrength() { return OBF2RealLight[4].y * OBF2RealLight[0].w; }        // 0 with realLight off: then nothing changes

// Sun on a leaf. The original curve has no light at all on the far side of the crown, because it knows nothing of the leaves before it. With the crown the leaves do this, and the curve only says
// how much leaves of this side turn to the sun: little, because a leaf lets about as much light through as it throws back. Fitted to six traced trees.
float OBF2_CrownLeaf(float stock, float nDotL, float on) { return lerp(stock, 0.60 + 0.12 * nDotL, on); }

// Sun through the leaves. c = cosine between the line of sight and the way to the sun: 1 = looking at the sun. A leaf lets about as much light through as it throws back, more green and less blue. But towards
// the sun one sees the side of the crown that lies in its own shade, so the crown as a whole is a little brighter and greener than the lines above make it, and never bright. Fitted to a path traced crown
// (thin leaves, sun at 15 to 50 degrees, 20 and 45 % light of the sky): rms error 0.07 of the light. The curve to the picture is that of OBF2_RealLight.
float3 OBF2_CrownThrough(float c)
{
	return pow(float3(0.876, 0.932, 0.784) + c * float3(0.033, 0.121, -0.118) + c * c * float3(0.182, 0.215, 0.124), OBF2RealLight[2].y);
}

// Light of the sun that comes up from the ground, under the crown. up = height in the crown, -1 to 1 (the normal of a leaf points away from the middle).
void OBF2_CrownGround(float up, float baked, float on)
{
	if (on > 0.0) OBF2_GroundBounce(0.3 * on * saturate(0.5 - 0.5 * up) * exp(-0.5 * (1.0 + up)), baked);
}

// Trunks. Call it before OBF2_RealLight. They stand upright: they see half of the sky (multiply the sky part with OBF2_TRUNK_SKY) and the sunny ground, part of it in the shade of the tree. Without the
// light from the ground, and with the whole sky, trunks were dark and blue in the shade (Karkand, 2026-12-23).
#define OBF2_TRUNK_SKY 0.5
void OBF2_TrunkGround() { OBF2_GroundBounce(0.5, 0.6); }

#if defined(OVERGROWTH) || defined(OBF2_CROWN_FAR)      // the trunks of distant trees define OBF2_CROWN_FAR
// Distant trees. w = the fourth value of the position: 6 bits baked shade, 5 bits sun, 4 bits sky. x = baked shade, y = sun, z = sky.
float3 OBF2_CrownFar(float w)
{
	if (OBF2RealLight[4].z <= 0.0) return float3(w / 32767.0, 1.0, 1.0);
	float baked = floor(w / 512.0);
	w -= baked * 512.0;
	float sun = floor(w / 16.0);
	return float3(baked / 63.0, lerp(1.0, float2(sun / 31.0, (w - sun * 16.0) / 15.0), obf2CrownStrength()));
}

// Metres of its own leaves that can lie before a leaf, for the reader of the sun map. Many distant trees share one draw, so this is one number for all: a tree of the usual size.
float OBF2_CrownDepth() { return 4.0; }

// Metres from a leaf to the end of its crown on the way to the sun, a little more than that. sun = what the crown leaves of it (OBF2_CrownFar); 0.3 = density of a usual tree.
float OBF2_CrownEnd(float sun) { return min(-log(max(sun, 0.03)) / 0.3, 4.0) + 0.7; }
#else
float4 OBF2CrownCentre;      // place in the tree, w = density for each metre
float4 OBF2CrownSize;        // 1 / half size, w = thickness, 0 = no crown

// Shade of the level at the foot of a tree close by, 1 = in the sun. ambient = OverGrowthAmbient, w = this number (Geom/StaticMesh.cpp). The engine has it in both colours already: once in the light of the
// sky, twice in that of the sun. The scale of the picture (`open` of OBF2_RealLight) must be that of open ground, as it is for distant trees. With the shaded colours there, the shade counted twice, and
// trees in the shade of a mountain were black (Fushe Pass, 2026-12-24).
float OBF2_TreePlace(float4 ambient) { return OBF2RealLight[0].w > 0.0 ? clamp(ambient.w, 0.05, 1.0) : 1.0; }

// Metres of its own leaves that can lie before a leaf: the mean half size of the crown. For the reader of the sun map.
float OBF2_CrownDepth() { return OBF2CrownSize.w > 0.0 ? max(1.2 * OBF2CrownSize.w / max(OBF2CrownCentre.w, 1e-3), 0.5) : 0.5; }

// As above for a tree close by.
float OBF2_CrownEnd(float3 p, float3 toSun)
{
	if (OBF2CrownSize.w <= 0.0) return 0.5;
	float3 q = (p - OBF2CrownCentre.xyz) * OBF2CrownSize.xyz, d = toSun * OBF2CrownSize.xyz;
	float perMetre = length(d), b = dot(q, d) / perMetre;
	return max(sqrt(max(b * b + 1.0 - dot(q, q), 0.0)) - b, 0.0) / perMetre + 0.5;
}

// Part of the sun (x) and of the sky (y) that is left at a point of the tree. toSun has the length 1.
float2 OBF2_Crown(float3 p, float3 toSun)
{
	if (OBF2CrownSize.w <= 0.0) return float2(1.0, 1.0);
	float3 q = (p - OBF2CrownCentre.xyz) * OBF2CrownSize.xyz, d = toSun * OBF2CrownSize.xyz;
	float perMetre = length(d), b = dot(q, d) / perMetre, r2 = dot(q, q), s = sqrt(max(b * b + 1.0 - r2, 0.0)), far2 = max(r2, 1.0);
	float metres = (max(s - b, 0.0) - max(-s - b, 0.0)) / perMetre;
	float sky = (0.50 * (1.0 - min(r2, 1.0)) + 0.34 * (1.0 - q.y / sqrt(far2))) / far2;
	return lerp(1.0, exp(-float2(OBF2CrownCentre.w * metres, OBF2CrownSize.w * sky)), obf2CrownStrength());
}
#endif
#endif
