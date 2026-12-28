// bf2ce-enhanced: smooth edges over time (openbf2.gfx.enhanced.temporalAA). Own code; the methods are common knowledge: a small shift of the picture in each frame, the old picture
// fetched from where each point was one frame ago, and old colours that do not fit the new surroundings are limited (variance clipping).
//
// Why: leaves, grass, wires and roof edges have steps and flicker when the camera moves. More samples per pixel (MSAA) cost much in this renderer and do not help cut-out leaves.
// Four draws. The first one after the whole world with smoke and water, the others after the first person weapon, before exposure, bloom, polish and the HUD:
//   0. OpenBF2TaaKeepDepth  size of the scene, R32F: the depth of the world, because the weapon clears the depth buffer
//   1. OpenBF2TaaMotion   one pixel for each 8 x 8 pixels of the scene, A16B16G16R16F: how far things moved by themselves since the last frame
//   2. OpenBF2TaaResolve  size of the finished picture, A16B16G16R16F: old picture and new picture together. This is also the old picture of the next frame (OpenBF2_TaaResolve.hlsli). With the switch
//                         `compute` openbf2_taa_resolve.hlsl does it, with fewer reads and the same result
//   3. OpenBF2TaaApply    puts it into the scene and gives back the sharpness that the mixing took
//   4. OpenBF2TaaKeep0 to 3  size of the scene, A8R8G8B8: the brightness of the scene, one colour channel for each frame, in two pictures: the last 8 frames. Full-size scene and still view only
// Things thinner than a pixel (railings, wires, the edge of a low wall): the shift hits them in some frames and misses them in others. The colours round the pixel say nothing about them then, so the limit threw
// them away and took them back, 8 frames in a circle: they flickered while the camera stood still. The shift repeats after 8 frames, so in a still view a still thing shows the SAME brightness as 8 frames ago,
// and a thing that moves does not. Where a pixel has repeated itself 8 times, the old picture stays (`steady` in resolvePS).
// The game does not tell how soldiers, vehicles and leaves in the wind moved. The first draw finds it from the pictures: where the old picture does not fit, it looks for the place
// where it does, as a video encoder does. Our own vehicle, which goes with the camera, is one of the places that it tries first. The weapon in our hands goes with the camera too. What still does not fit is limited to the colours
// round the pixel, and there the new picture gets more weight. A soldier must never leave a trail.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0  the scene depth (INTZ, not linear): after draw 0 only the weapon is in it     TEXLAYER4  the result of draw 0
//   TEXLAYER1  scene copy     TEXLAYER2  the old picture, or the new one in the last draw
//   TEXLAYER3  the result of draw 1
//   TAAX, TAAY, TAAZ  place on the old screen: with s = (x, y, 1), x and y from -1 to 1, and z the distance along the view, the old place is (X, Y) / Z,
//                     each = dot(row.xyz, s) * z + row.w. The w part is the step that the camera made
//   TAAVIEW    projection m22 and m32 (view z = m32 / (depth - m22)), zw = shift of this frame in pixels, right and down
//   TAASIZE    1/width, 1/height, width, height of the scene
//   TAAOUT     the same for the finished picture. It is larger than the scene when the world is drawn smaller (openbf2.gfx.enhanced.temporalScale): then each frame brings samples at other places,
//              and after some frames the finished picture has more detail than any single frame. HUD and text are drawn later, in full size
//   TAAUSE     x = 1 when the old picture can be used, y = 1 when TEXLAYER5 and TEXLAYER6 hold the 8 frames before this one and the camera stood still in all of them, z = the number of this frame in the circle, 0 to 7
//   TEXLAYER5, TEXLAYER6  the brightness of the frames 0 to 3 and 4 to 7 (draw 4)
//   TAATILES   1/width, 1/height, width, height of draw 1
//   TAADISC    the lens of a picture in picture scope (OpenBF2_Temporal.hlsli)
//   HAZEFOG, HAZEFOGCOLOR  FogRange and FogColor of the engine (calcFog in RaCommon.fx)
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 TaaX        : TAAX;
float4 TaaY        : TAAY;
float4 TaaZ        : TAAZ;
float4 TaaView     : TAAVIEW;
float4 TaaSize     : TAASIZE;
float4 TaaOutGiven : TAAOUT;
float4 TaaUse      : TAAUSE;
float4 TaaTiles    : TAATILES;
float4 TaaFog      : HAZEFOG;
float4 TaaFogColor : HAZEFOGCOLOR;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture OldTex   : TEXLAYER2;
texture MotionTex : TEXLAYER3;
texture WorldTex : TEXLAYER4;
texture FirstTex : TEXLAYER5;
texture SecondTex : TEXLAYER6;
#define TaaOut (TaaOutGiven.z > 0.5 ? TaaOutGiven : TaaSize)      // a renderer from before temporalScale does not send TAAOUT: its scene has the size of the finished picture
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler WorldSampler = sampler_state { Texture = (WorldTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler OldSampler   = sampler_state { Texture = (OldTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

sampler SoftSampler  = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler MotionSampler = sampler_state { Texture = (MotionTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

sampler FirstSampler  = sampler_state { Texture = (FirstTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SecondSampler = sampler_state { Texture = (SecondTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT taaVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

#include "shaders/OpenBF2_Temporal.hlsli"

#define OBF2_TAA_COLOUR(q) toMix(tex2Dlod(SceneSampler, float4(((q) + 0.5) * TaaSize.xy, 0, 0)).rgb)
#define OBF2_TAA_RAW(q) rawDepth(((q) + 0.5) * TaaSize.xy)
#include "shaders/OpenBF2_TaaResolve.hlsli"

float4 keepPS(VS_OUT i) : COLOR { return tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r; }

// How badly the old picture fits the new one round a tile when the things there moved by `stride` pixels: mean difference in brightness of 16 places.
float misfit(float now[16], float2 at[16], float2 stride)
{
	float sum = 0.0;
	for (int k = 0; k < 16; ++k) sum += abs(brightness(tex2Dlod(OldSampler, float4(at[k] + stride * TaaSize.xy, 0, 0)).rgb) - now[k]);
	return sum / 16.0;
}
// The same for a place of the search, with its price for the distance. It ends as soon as the place cannot be better than `least` any more: the sum only grows, so the answer of the search stays the same.
float misfitBelow(float now[16], float2 at[16], float2 stride, float price, float least)
{
	float sum = 0.0;
	[loop] for (int row = 0; row < 4; ++row)
	{
		[unroll] for (int k = 0; k < 4; ++k) sum += abs(brightness(tex2Dlod(OldSampler, float4(at[row * 4 + k] + stride * TaaSize.xy, 0, 0)).rgb) - now[row * 4 + k]);
		if (sum / 16.0 + price >= least) break;
	}
	return sum / 16.0 + price;
}

// rg = own movement in pixels, on top of that of a still thing. b = misfit without it, a = misfit with it
float4 motionPS(VS_OUT i) : COLOR
{
	if (TaaUse.x < 0.5 || inLens(i.Tex)) return 0.0;
	float2 corner = floor(i.Tex * TaaTiles.zw) * 8.0 - 4.0;                                // 16 x 16 pixels round the 8 x 8 of the tile
	float2 last = TaaSize.zw - 2.0;
	float now[16];
	float2 at[16];
	float2 still = 0.0;
	bool weapon = false;
	for (int k = 0; k < 16; ++k)
	{
		float2 cell = float2(k % 4, k / 4);
		float2 q = clamp(corner + cell * 4.0 + 0.5 + frac(cell.yx * 0.5) * 2.0, 1.0, last);    // every second row and column lies one pixel further
		q = floor(q);
		float2 uv = (q + 0.5) * TaaSize.xy;
		now[k] = brightness(tex2Dlod(SoftSampler, float4(uv + TaaView.zw * TaaSize.xy, 0, 0)).rgb);      // the picture without its shift
		float raw = rawDepth(uv);
		if (raw < 0.0) weapon = true;
		float2 stride = stepOfStill(q, raw);
		at[k] = uv + stride;
		still += stride / 16.0;
	}
	// In the shade all differences are small. With one limit for all, nothing that moved there was ever searched for, and it left a trail. So below a brightness of 0.25 the limit and the price of the search are
	// a part of the light of the place.
	float light = 0.0;
	for (int l = 0; l < 16; ++l) light += now[l] / 16.0;
	const float shade = clamp(light * 4.0, 0.05, 1.0);
	const float limit = OBF2_TAA_MOVED * (weapon ? 0.3 * clamp(light * 10.0, 0.15, 1.0) : shade);      // the weapon is near and always sways a little
	float none = misfit(now, at, float2(0.0, 0.0));
	if (none < limit) return float4(0.0, 0.0, none, none);                                  // almost the whole picture ends here
	float2 best = 0.0, middle = 0.0;
	float least = none;
	float2 with = -still * TaaSize.zw;                                                     // goes with the camera: our own vehicle
	float try0 = misfitBelow(now, at, with, 0.0, least);
	if (try0 < least) { least = try0; best = with; }
	middle = best;
	for (float size = 4.0; size > 0.4; size *= 0.5)                                        // steps of 4, 2, 1 and a half pixel round the best place so far
	{
		float reach = size > 3.0 ? 2.0 : 1.0;
		for (float y = -reach; y <= reach; y += 1.0)
		{
			for (float x = -reach; x <= reach; x += 1.0)
			{
				float2 stride = middle + float2(x, y) * size;
				float bad = misfitBelow(now, at, stride, 0.0004 * shade * length(stride), least);
				if (bad < least) { least = bad; best = stride; }
			}
		}
		middle = best;
	}
	return least < none * OBF2_TAA_SURE ? float4(best, none, least) : float4(0.0, 0.0, none, none);
}

float4 resolvePS(VS_OUT i) : COLOR { return resolveAt(i.Tex); }

// Gives edges and texture back what the mixing took. The result never leaves the range of the five pixels, so there are no dark or bright rims.
float4 applyPS(VS_OUT i) : COLOR
{
	float2 px = TaaOut.xy;
	float3 c = tex2Dlod(OldSampler, float4(i.Tex, 0, 0)).rgb;
	[branch] if (inLens(i.Tex)) return float4(c, 1.0);
	float3 l = tex2Dlod(OldSampler, float4(i.Tex - float2(px.x, 0), 0, 0)).rgb, r = tex2Dlod(OldSampler, float4(i.Tex + float2(px.x, 0), 0, 0)).rgb;
	float3 u = tex2Dlod(OldSampler, float4(i.Tex - float2(0, px.y), 0, 0)).rgb, d = tex2Dlod(OldSampler, float4(i.Tex + float2(0, px.y), 0, 0)).rgb;
	float3 low = min(c, min(min(l, r), min(u, d))), high = max(c, max(max(l, r), max(u, d)));
	return float4(clamp(c + (c - 0.25 * (l + r + u + d)) * OBF2_TAA_SHARPEN, low, high), 1.0);
}

float4 keepBrightnessPS(VS_OUT i) : COLOR { return brightness(tex2Dlod(SceneSampler, float4(i.Tex, 0, 0)).rgb); }

technique OpenBF2TaaKeepDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaMotion
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 motionPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaResolve
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 resolvePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE;
	}
}
technique OpenBF2TaaKeep0
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepBrightnessPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED;
	}
}
technique OpenBF2TaaKeep1
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepBrightnessPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = GREEN;
	}
}
technique OpenBF2TaaKeep2
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepBrightnessPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = BLUE;
	}
}
technique OpenBF2TaaKeep3
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepBrightnessPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = ALPHA;
	}
}
