// OpenBF2: smoke, dust and fire end softly where they meet the ground, a wall or a vehicle (openbf2.gfx.enhanced.softParticles, tier 2020 and up).
// Own code after the common "soft particles" method. Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// Needs the readable scene depth (RendDX9/EnhancedDepthEffects.cpp) and the read-only depth pass of the DX layer (commit 0ca22a110): the particles test against the
// same depth buffer that is read here. Without that pass the layer gives a zero texture; then raw = 0, which is in front of everything: the check below gives 1.
//
// Hiding in smoke: the change from full to nothing lies with its MIDDLE at the surface, half of it before and half of it behind. So a picture shortly before a
// soldier gets thinner, and a picture shortly behind them, which the stock game cuts away, still covers a little. The two are equal on average: a soldier in smoke is
// as well hidden as in the stock game (calculated with tools/gfx11/enhanced-shaders/smokesim.py). With the whole change before the surface, a soldier at the front
// of the cloud was up to 11 of 100 more visible.
// For that the vertex shader moves the depth of the picture half the range to the camera (OBF2_SoftSmokeDepth); its place on the screen stays.
#ifndef OBF2_SOFTSMOKE_HLSLI
#define OBF2_SOFTSMOKE_HLSLI

texture OBF2SceneDepth;
sampler OBF2SceneDepthSampler = sampler_state { Texture = (OBF2SceneDepth); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2SoftParams;      // projection m22, m32 (view z = m32 / (depth - m22)), view width, view height in pixels; all zero = off

float OBF2_SoftSmokeRange(float size) { return max(min(OBF2_SMOKE_SOFT_RANGE, 0.5 * size), 0.01); }      // small puffs (bullet hits) keep most of their picture

// Vertex shader: the clip z for a depth that lies half the range nearer. hpos.w stays the real distance, so fog and the pixel shader see no change.
// projection32 = that number of the projection of this draw. The fire at the muzzle of the player's own weapon is drawn with the view of the weapon, which has another
// near plane (1 cm, the world has 4). A depth of the world was then in front of all parts of the weapon more than about 15 cm away, and the fire was seen through the barrel.
// There the depth stays as it is: the weapon hides what lies behind it, as in the stock game.
float OBF2_SoftSmokeDepth(float4 hpos, float size, float projection32)
{
	if (OBF2SoftParams.z < 0.5 || hpos.z <= 0.0 || abs(projection32 - OBF2SoftParams.y) > 0.25 * abs(OBF2SoftParams.y)) return hpos.z;
	float nearer = hpos.w - min(0.5 * OBF2_SoftSmokeRange(size), 0.5 * hpos.w);
	return max(hpos.w * (OBF2SoftParams.x + OBF2SoftParams.y / nearer), 0.0);
}

// Metres of depth from the particle to the solid world behind it, a large number when nobody knows. clip = interpolated clip position (w = distance along the view).
float OBF2_SoftSmokeBehind(float4 clip)
{
	if (OBF2SoftParams.z < 0.5) return 1.0e6;
	float2 ndc = clip.xy / clip.w;
	// The layer keeps the pixel positions of Direct3D 9: at pixel p the clip position is that of p, not of p + 0.5. So round, then take the middle of the texel.
	float2 pixel = floor(float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * OBF2SoftParams.zw + 0.5);
	float raw = tex2Dlod(OBF2SceneDepthSampler, float4((pixel + 0.5) / OBF2SoftParams.zw, 0, 0)).r;
	return raw <= 0.0 ? 1.0e6 : OBF2SoftParams.y / (raw - OBF2SoftParams.x) - clip.w;
}

// Returns 0..1 for the alpha. size = size of the particle in metres.
float OBF2_SoftSmoke(float4 clip, float size) { return saturate(0.5 + OBF2_SoftSmokeBehind(clip) / OBF2_SoftSmokeRange(size)); }
#endif
