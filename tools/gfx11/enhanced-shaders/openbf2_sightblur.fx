// bf2ce-enhanced: the weapon as the eye sees it while you aim (openbf2.gfx.enhanced.sightBlur, off by default). Own code, from the thin lens model.
// An eye that looks at the front sight sees that sharp. Everything nearer gets softer, the more so the nearer it is: the blur of a point grows with 1 / distance - 1 / distance of the front sight. The real
// distances count, so the back of a rifle gets much softer than that of a pistol, and nothing has to be set for each weapon. The world stays sharp [CHOSEN]: a real eye would lose it a little.
//
// Two draws right after the solid parts of the weapon, before its glass, its red dot and the HUD, so those stay sharp:
//   1. OpenBF2SightFocus  1 x 1, A16B16G16R16F: r = 1 / distance of the front sight. That is the farthest part of the weapon in and just under the middle of the screen. Follows slowly, g = 1: known
//   2. OpenBF2SightBlur   full size. Two layers: what lies nearer than this pixel spreads over it, and the pixel itself takes the mean of its own spot
// A sight with glass (red dot, scope on the rail) has nothing far away in the middle: then the eye looks at the target, and the tube round the glass is soft all over.
//
// About half of the weapons of the original game do not show their model while you aim, but a flat picture of the sight (zoom.zoomLod 1). It has no distances, and the painter has made its near parts soft
// already. There the place on the screen stands for the distance: sharp at the front sight in the middle and under it, softer outwards. That is a guess [CHOSEN]. The picture is glass-like (alpha), so it is
// found by comparing the scene with the one just before it was drawn: OpenBF2SightKeep makes that copy, and OpenBF2SightBlur runs after the glass then. Not for scopes that magnify.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0   the depth buffer: only the weapon is in it (it was cleared before). For a flat picture: the scene without it     TEXLAYER1  scene copy     TEXLAYER2  target of draw 1: of the frame before in draw 1, of this frame in draw 2
//   SIGHTVIEW   projection m22, m32 of the weapon (view z = m32 / (depth - m22)), pixels of blur radius for 1/metre of difference, largest radius in pixels.  y = 0: flat picture
//   SIGHTSIZE   1/width, 1/height, width / height, part of the new value that draw 1 takes
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_SIGHT_TAPS 48
#define OBF2_SIGHT_FLAT 2.0                        // flat picture: 1 / distance of its front sight
#define OBF2_SIGHT_GLASS float2(0.24, 0.34)      // metres: nearer than the first one it is no front sight but the frame of a glass

float4 SightView : SIGHTVIEW;
float4 SightSize : SIGHTSIZE;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture FocusTex : TEXLAYER2;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler FocusSampler = sampler_state { Texture = (FocusTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT sightVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

// 1 / distance, 0 = no weapon here
float nearAt(float2 uv)
{
	[branch] if (SightView.y == 0.0)
	{
		float3 change = abs(tex2Dlod(SceneSampler, float4(uv, 0, 0)).rgb - tex2Dlod(DepthSampler, float4(uv, 0, 0)).rgb);
		if (max(change.r, max(change.g, change.b)) < 0.006) return 0.0;
		float2 from = (uv - 0.5) * float2(SightSize.z, 1.0);
		if (from.y > 0.0) from.y *= 0.6;                               // the post stands under the middle
		return OBF2_SIGHT_FLAT + 5.0 * smoothstep(0.03, 0.42, length(from));
	}
	float raw = tex2Dlod(DepthSampler, float4(uv, 0, 0)).r;
	return raw < 1.0 ? (raw - SightView.x) / SightView.y : 0.0;
}
float spot(float near, float focus) { return near > 0.0 ? min(abs(near - focus) * SightView.z, SightView.w) : 0.0; }      // radius in pixels

float4 keepPS(VS_OUT i) : COLOR { return tex2Dlod(SceneSampler, float4(i.Tex, 0, 0)); }

float4 focusPS(VS_OUT i) : COLOR
{
	float least = 1e3;
	for (int y = 0; y < 16; ++y)                                       // from a little above the middle to an eighth of the screen under it
		for (int x = -4; x <= 4; ++x)
		{
			float near = nearAt(float2(0.5 + float(x) * 0.004 / SightSize.z, 0.485 + float(y) * 0.009));
			if (near > 0.0) least = min(least, near);
		}
	const float2 glass = OBF2_SIGHT_GLASS;
	float now = least < 1e3 ? least * smoothstep(glass.x, glass.y, 1.0 / least) : 0.0;
	float4 old = tex2Dlod(FocusSampler, float4(0.5, 0.5, 0, 0));
	return float4(old.g > 0.5 ? lerp(old.r, now, SightSize.w) : now, 1.0, 0.0, 1.0);
}

float4 blurPS(VS_OUT i) : COLOR
{
	float4 centre = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float focus = SightView.y == 0.0 ? OBF2_SIGHT_FLAT : tex2Dlod(FocusSampler, float4(0.5, 0.5, 0, 0)).r;
	float own = nearAt(i.Tex), size = spot(own, focus);
	float3 self = centre.rgb * 1.5, over = float3(0.0, 0.0, 0.0);      // the pixel itself: a spot of about 1.5 square pixels
	float selfSum = 1.5, cover = 0.0;
	for (int k = 0; k < OBF2_SIGHT_TAPS; ++k)
	{
		// Even steps outwards, so small spots get enough places too. Each place stands for a ring part of `area` square pixels.
		float r = (float(k) + 0.5) / OBF2_SIGHT_TAPS * (SightView.w + 1.0), turn = float(k) * 2.39996323;      // golden angle
		float area = 6.2831853 * r * (SightView.w + 1.0) / OBF2_SIGHT_TAPS;
		float2 uv = i.Tex + float2(cos(turn), sin(turn)) * r * SightSize.xy;
		float near = nearAt(uv), wide = spot(near, focus);
		float front = near > 0.0 ? saturate((near / max(own, 1e-3) - 1.0) * 10.0 - 0.5) : 0.0;                 // 1 = it lies before this pixel, 0 = beside or behind it
		float spread = front * saturate(wide - r + 1.0) * min(area / (3.14159265 * max(wide * wide, 0.5)), 1.0);
		float mine = (1.0 - front) * saturate(size - r + 0.5) * area;
		[branch] if (spread + mine > 0.0)
		{
			float3 colour = tex2Dlod(SceneSampler, float4(uv, 0, 0)).rgb;
			over += colour * spread; cover += spread;
			self += colour * mine; selfSum += mine;
		}
	}
	return float4(lerp(self / selfSum, over / max(cover, 1e-4), saturate(cover)), centre.a);
}

technique OpenBF2SightKeep
{
	pass P0
	{
		VertexShader = compile vs_2_0 sightVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2SightFocus
{
	pass P0
	{
		VertexShader = compile vs_2_0 sightVS();
		PixelShader  = compile ps_3_0 focusPS();   // SM5 on DX11/12 (loops, tex2Dlod)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2SightBlur
{
	pass P0
	{
		VertexShader = compile vs_2_0 sightVS();
		PixelShader  = compile ps_3_0 blurPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
