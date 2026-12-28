// bf2ce-enhanced: what FSR needs to know about each pixel of the scene (openbf2.gfx.enhanced.fsr, off by default). Own code.
// One full-screen draw into three targets of the size of the scene, after OpenBF2TaaMotion (openbf2_taa.fx), which finds the movement of things:
//   COLOR0  G16R16F  the way from the place of this pixel now to its place one frame ago, in parts of the screen, right and down, without the shift of the frame
//   COLOR1  R32F     depth of the world AND the first person weapon, as if both were drawn with the projection of the world (0 near, 1 far)
//   COLOR2  R16F     how little the older frames say about this place, 0..1 (the "reactive mask" of FSR 3.1): high where the old picture did not fit even after the search for movement. So it finds
//                    rotor blades, smoke, muzzle flashes and flickering light without a list of such things. FSR 4 has no need of it
// A second draw (OpenBF2FsrCopy) puts the finished picture back into the scene. FSR sharpens by itself, so it only copies.
// Inputs by SEMANTIC: as in openbf2_taa.fx, and
//   FSRWEAPON  projection m22 and m32 of the weapon: it has a field of view and a near plane of its own. A cockpit has those of the world
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 TaaX        : TAAX;
float4 TaaY        : TAAY;
float4 TaaZ        : TAAZ;
float4 TaaView     : TAAVIEW;
float4 TaaSize     : TAASIZE;
float4 TaaUse      : TAAUSE;
float4 TaaTiles    : TAATILES;
float4 TaaFog      : HAZEFOG;
float4 TaaFogColor : HAZEFOGCOLOR;
float4 FsrWeapon   : FSRWEAPON;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture OldTex   : TEXLAYER2;
texture MotionTex : TEXLAYER3;
texture WorldTex : TEXLAYER4;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler WorldSampler = sampler_state { Texture = (WorldTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SoftSampler  = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler OldSampler   = sampler_state { Texture = (OldTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler MotionSampler = sampler_state { Texture = (MotionTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler PictureSampler = sampler_state { Texture = (OldTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

sampler DoubtSampler = sampler_state { Texture = (MotionTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

#include "shaders/OpenBF2_Temporal.hlsli"

// Found with made-up scenes against pictures of 64 samples per pixel (soldier, rotor, leaves in wind, wires, grass; still, walking, turning), not in the game yet. AMD's own value is 0 everywhere.
// A little everywhere lets places heal faster behind things that move; much more than this makes thin still things flicker.
#ifndef OBF2_FSR_DOUBT
#define OBF2_FSR_DOUBT 0.2            // everywhere
#endif
#ifndef OBF2_FSR_DOUBT_MISFIT
#define OBF2_FSR_DOUBT_MISFIT 20.0    // ... and this much for each step of 1.0 in brightness between the old and the new picture
#endif
// In the shade all differences are small: a dark thing that moved there left a trail with three times the error of one in the sun (made-up scene). So below this brightness the difference counts as a part of
// the light of the place, as in openbf2_taa.fx. The second number is the darkest light that is still told apart.
#ifndef OBF2_FSR_SHADE
#define OBF2_FSR_SHADE float2(0.25, 0.01)
#endif

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT fsrVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

struct FSR_OUT { float4 Step : COLOR0; float4 Depth : COLOR1; float4 Doubt : COLOR2; };
FSR_OUT inputPS(VS_OUT i)
{
	float2 pixel = floor(i.Tex * TaaSize.zw);
	float2 uv = (pixel + 0.5) * TaaSize.xy;
	float raw = rawDepth(uv);
	const bool lens = inLens(uv);                                                          // nobody knows the way of these pixels, and the older frames are wrong there
	float2 stride = 0.0;
	if (TaaUse.x > 0.5 && !lens)
	{
		stride = stepOfStill(pixel, raw);
		stride += ownMovement(pixel + 0.5, uv, uv + stride) * TaaSize.xy;
	}
	if (raw < 0.0)
	{
		float z = FsrWeapon.y / (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - FsrWeapon.x);      // metres along the view
		raw = saturate(TaaView.x + TaaView.y / max(z, 1e-4));                                  // nearer than the near plane of the world: 0
	}
	FSR_OUT o;
	o.Step = float4(stride, 0.0, 0.0);
	o.Depth = raw;
	float light = 0.0;                                                                     // mean of the 8 x 8 pixels round this one
	[unroll] for (int k = 0; k < 4; ++k) light += 0.25 * brightness(tex2Dlod(SoftSampler, float4(uv + (float2(k % 2, k / 2) * 4.0 - 2.0) * TaaSize.xy, 0, 0)).rgb);
	float misfit = tex2Dlod(DoubtSampler, float4((pixel + 0.5) * 0.125 * TaaTiles.xy, 0, 0)).a / clamp(light / OBF2_FSR_SHADE.x, OBF2_FSR_SHADE.y / OBF2_FSR_SHADE.x, 1.0);
	o.Doubt = saturate(OBF2_FSR_DOUBT + OBF2_FSR_DOUBT_MISFIT * misfit);
	if (lens) o.Doubt = 0.9;                                                               // with 1 the edges in the lens would get no smoothing at all
	return o;
}

float4 copyPS(VS_OUT i) : COLOR { return float4(tex2Dlod(PictureSampler, float4(i.Tex, 0, 0)).rgb, 1.0); }

technique OpenBF2FsrInput3
{
	pass P0
	{
		VertexShader = compile vs_2_0 fsrVS();
		PixelShader  = compile ps_3_0 inputPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA; ColorWriteEnable1 = RED|GREEN|BLUE|ALPHA; ColorWriteEnable2 = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2FsrCopy
{
	pass P0
	{
		VertexShader = compile vs_2_0 fsrVS();
		PixelShader  = compile ps_3_0 copyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE;
	}
}
