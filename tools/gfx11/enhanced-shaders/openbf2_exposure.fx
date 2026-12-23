// bf2ce-pimped: the eye gets used to the light (openbf2.gfx.pimped.exposure), for "2026 realistic" with realLight. Own code; the mean of the logarithm of the brightness is the common measure.
//
// With the light of the real sun and sky a dark shed is so dark that nobody would see anything in it. The eye opens there within seconds, and when you step out the street is too bright for a moment.
//   1. OpenBF2ExposureMeasure  one pixel, A16B16G16R16F: reads the scene at 24 x 14 places, the middle counts most, and goes a step from the last value to the new one.
//      It sorts the places by brightness and takes the mean of the logarithm from the 40th to the 95th percent, as film cameras weigh the bright parts. With the mean of everything, sandbags or
//      a shady wall close to the eye opened the eye, and the sunny ground behind them turned white (Fushe Pass, 23.12).
//   2. OpenBF2ExposureApply    full size: scene * exposure, then a soft shoulder in place of a hard white
// Drawn after the whole scene with the first person weapon, before bloom, polish and the HUD. Not through a scope, night vision or a camera screen (the value of before stays, see drawExposure in
// PostProductionFrameWork.cpp).
//
// The pictures of the game are gamma values. exposure is a factor for LIGHT, so it goes to the power 1 / 2.2 on the picture.
// Inputs by SEMANTIC:
//   TEXLAYER0 scene copy   TEXLAYER1 the pixel of the last frame
//   EXPOSUREPARAMS  x = share of the way to the new value for getting used to the dark, y = the same for bright light (1 = at once), z = 1 the scene is a float target, w = strength 0..1
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_EXPOSURE_WIDE 24
#define OBF2_EXPOSURE_TALL 14
#define OBF2_EXPOSURE_FIRST (-6.2146)     // log(0.002)
#define OBF2_EXPOSURE_STEP 0.234

float4 ExposureParams : EXPOSUREPARAMS;
texture SceneTex : TEXLAYER0;
texture LastTex : TEXLAYER1;
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler PixelSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler LastSampler = sampler_state { Texture = (LastTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT exposureVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 measurePS(VS_OUT i) : COLOR
{
	// 32 steps of brightness, 0.234 of a natural logarithm each: from black (0.002) to the most that counts below (2.8). A place counts in the two steps next to it, so nothing jumps.
	float count[33];
	[unroll] for (int c = 0; c < 33; ++c) count[c] = 0.0;
	float all = 0.0;
	[loop] for (int k = 0; k < OBF2_EXPOSURE_WIDE * OBF2_EXPOSURE_TALL; ++k)
	{
		float2 at = float2((float(k % OBF2_EXPOSURE_WIDE) + 0.5) / OBF2_EXPOSURE_WIDE, (float(k / OBF2_EXPOSURE_WIDE) + 0.5) / OBF2_EXPOSURE_TALL);
		float2 off = (at - 0.5) * 2.0;
		float weight = 0.25 + exp(-2.0 * dot(off, off));
		float bright = dot(max(tex2Dlod(SceneSampler, float4(at, 0, 0)).rgb, 0.0), float3(0.299, 0.587, 0.114));
		float rung = clamp((log(pow(bright, 2.2) + 0.002) - OBF2_EXPOSURE_FIRST) / OBF2_EXPOSURE_STEP, 0.0, 31.0);       // 0.002: black corners do not count without end
		int whole = (int)rung;
		float part = rung - (float)whole;
		count[whole] += weight * (1.0 - part);
		count[whole + 1] += weight * part;
		all += weight;
	}
	float2 sum = float2(0.0, 0.0);
	float before = 0.0;
	[loop] for (int s = 0; s < 33; ++s)
	{
		float after = before + count[s];
		float counts = max(min(after, OBF2_EXPOSURE_TO * all) - max(before, OBF2_EXPOSURE_FROM * all), 0.0);
		sum += float2(OBF2_EXPOSURE_FIRST + OBF2_EXPOSURE_STEP * (float)s, 1.0) * counts;
		before = after;
	}
	float mean = exp(sum.x / max(sum.y, 1e-4));
	float low = ExposureParams.z > 0.5 ? OBF2_EXPOSURE_LEAST : 1.0;                        // an 8-bit scene has lost what is above white: closing the eye would only make it grey
	float wanted = clamp(pow(OBF2_EXPOSURE_MIDDLE / mean, OBF2_EXPOSURE_POWER), low, OBF2_EXPOSURE_MOST);
	float last = tex2Dlod(LastSampler, float4(0.5, 0.5, 0, 0)).x;
	last = (last >= 0.05 && last <= 20.0) ? last : wanted;                                    // first picture
	float now = last * pow(wanted / last, wanted > last ? ExposureParams.x : ExposureParams.y);
	return float4(now, wanted, mean, 1.0);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float3 c = max(tex2D(PixelSampler, i.Tex).rgb, 0.0);
	float exposure = lerp(1.0, tex2Dlod(LastSampler, float4(0.5, 0.5, 0, 0)).x, ExposureParams.w);
	exposure = pow(max(exposure, 0.05), 1.0 / 2.2);
	c *= exposure;
	// Up to the knee nothing changes. Above it the brightest channel bends softly towards 1 and the two others go along, so a bright colour keeps its hue; very bright light turns white, as on film.
	// When the eye opens in a dark room the bend starts earlier, so the street outside the door gets bright but keeps its houses.
	float peak = max(c.r, max(c.g, c.b));
	float knee = OBF2_EXPOSURE_KNEE / clamp(exposure, 1.0, 1.75);
	if (peak > knee)
	{
		float room = 1.0 - knee;
		float bent = knee + room * (1.0 - exp((knee - peak) / room));
		c *= bent / peak;
		c = lerp(c, float3(bent, bent, bent), saturate((peak - 1.0) * 0.35));
	}
	return float4(saturate(c), 1.0);
}

technique OpenBF2ExposureMeasure
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 measurePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2ExposureApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
