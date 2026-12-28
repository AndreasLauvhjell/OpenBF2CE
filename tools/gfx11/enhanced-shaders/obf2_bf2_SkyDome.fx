#line 2 "SkyDome.fx"
// bf2ce-enhanced override of retail 1.50 (bf2) SkyDome.fx (not xpack). 2010+, SM5 only: removes the banding of the smooth sky gradient with a
// +-0.5/255 dither (mean 0, so brightness and colour stay the retail look). 2020+: a soft halo around the sun. Below that tier / on D3D9 the wrappers return the retail result unchanged.
// 2020+, switch skyDetail: clouds with fine edges.
// The sky has no gameplay meaning.
#include "shaders/datatypes.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER > 2005
int OBF2_Active_bf2_SkyDome = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
// Soft bright area around the sun. Set per view by the renderer (Geom/EnhancedTextures.cpp). The dome is turned per level (Skydome.domeRotation), so its own positions are not world
// directions: the view ray is rebuilt from the screen position. OBF2ManyLightsParams.x is 0 while many lights are off; then the matrix is not set and there is no halo.
float4 OBF2SunDirection;       // from the sun to the scene, world space
float4 OBF2ManyLightsParams;
float4 OBF2SwitchState;        // y = 1: the volumetric fog draws the glow round the sun
float4 OBF2ClipToWorld[3];     // row i: xyz . (clip.x, clip.y, clip.w) = (world - camera)[i]
float3 obf2SunHalo(float4 clip)
{
	if (OBF2ManyLightsParams.x < 0.5) return float3(0, 0, 0);
	if (OBF2SwitchState.y > 0.5) return float3(0, 0, 0);        // not the same light twice
	float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));   // from the camera
	float toSun = saturate(dot(normalize(ray), -normalize(OBF2SunDirection.xyz)));
	return float3(1.0, 0.93, 0.80) * (OBF2_SKY_HALO * (0.35 * pow(toSun, 8.0) + 0.65 * pow(toSun, 64.0)));
}
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_REALISM
// Switch glare: the sun itself. The original game has only the flare, a picture that lies over everything. Here a round disc of the real size (0.53 degrees) stands in the sky behind trees and houses, as bright
// as the float scene can use; openbf2_exposure.fx makes the glow round it. Set by Geom/SkyDome.cpp: [0] xyz = way to the sun, w = 1 when there is a disc   [1] rgb = brightness (gamma, far above 1), w = part of the sky that a night takes away (switch nightSky, 0 = none)
float4 OBF2SunDisc[2];
#define OBF2_SUN_RADIUS 0.00465
float3 obf2SunDisc(float4 clip, float cloud)
{
	float3 ray = normalize(float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw)));      // from the camera
	float pixel = 0.5 * (length(ddx(ray)) + length(ddy(ray))), along = dot(ray, OBF2SunDisc[0].xyz);
	if (OBF2SunDisc[0].w < 0.5 || along < 0.9) return float3(0, 0, 0);
	float away = length(ray - OBF2SunDisc[0].xyz * along);                                // sine of the angle to the middle of the sun
	float radius = max(OBF2_SUN_RADIUS, 0.6 * pixel);                                     // a small picture (mirror): one pixel at least, with less light
	float share = saturate((radius - away) / pixel + 0.5) * (1.0 - saturate(cloud)) * pow(OBF2_SUN_RADIUS / radius, 2.0);
	return OBF2SunDisc[1].rgb * pow(share, 1.0 / 2.2);
}
#define OBF2_SUN_DISC(i, cloud) vec4(obf2SunDisc((i).OBF2Clip, cloud), 0.0)
// Switch nightSky: the picture of a night sky is painted ten times as bright as the sky beside a street with lamps, so the ground was darker than the sky and the evening never ended. It gets darker with the light that
// it gives. Moon and stars do not: clouds of the three night levels stay under 0.24, the moon has 0.5.
vec4 obf2SkyNight(vec4 c)
{
	return vec4(c.rgb * (1.0 - OBF2SunDisc[1].w * (1.0 - smoothstep(0.25, 0.45, max(c.r, max(c.g, c.b))))), c.a);
}
#else
#define OBF2_SUN_DISC(i, cloud) 0
#define obf2SkyNight(c) (c)
#endif

vec4 obf2SkyDither(vec4 c, vec2 uv)
{
#if OBF2_TIER >= 2010 && OBF2_SM5
	float n = frac(sin(dot(floor(uv * 2048.0), float2(12.9898, 78.233))) * 43758.5453);
	c.rgb += (n - 0.5) * (1.0 / 255.0);
#endif
	return c;
}

#if OBF2_TIER >= 2020 && OBF2_SM5
#define OBF2_SKY_COLOR(c, i) (obf2SkyNight(c) + vec4(obf2SunHalo((i).OBF2Clip), 0.0))
#else
#define OBF2_SKY_COLOR(c, i) (c)
#endif

// UNIFORM INPUTS
mat4x4 viewProjMatrix : WorldViewProjection;
vec4 texOffset : TEXOFFSET;
vec4 texOffset2 : TEXOFFSET2;

vec4 flareParams : FLAREPARAMS;
vec4 underwaterFog : FogColor;

vec2 fadeOutDist : CLOUDSFADEOUTDIST;
vec2 cloudLerpFactors : CLOUDLERPFACTORS;

scalar lightingBlend : LIGHTINGBLEND;
vec3 lightingColor : LIGHTINGCOLOR;

texture texture0: TEXLAYER0;
texture texture1: TEXLAYER1;
texture texture2: TEXLAYER2;

sampler samplerClamp = sampler_state
{
	Texture = <texture0>;
	MinFilter = Linear;
	MagFilter = Linear;
	MipFilter = Linear;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

sampler samplerWrap1 = sampler_state
{
	Texture = <texture1>;
	MinFilter = Linear;
	MagFilter = Linear;
	MipFilter = Linear;
	AddressU = WRAP;
	AddressV = WRAP;
};

sampler samplerWrap2 = sampler_state
{
	Texture = <texture2>;
	MinFilter = Linear;
	MagFilter = Linear;
	MipFilter = Linear;
	AddressU = WRAP;
	AddressV = WRAP;
};

// The dome writes a depth of its own projection, a few hundred metres, and no pass on the screen could tell it from a hill. In "2026 realistic" it lies just before the end of the depth: OBF2_IS_SKY in OpenBF2_Strength.fxh.
#if OBF2_REALISM && OBF2_SM5
#define OBF2_SKY_FAR(place) place.z = place.w * OBF2_SKY_DEPTH;
#else
#define OBF2_SKY_FAR(place)
#endif

struct appdata {
    vec4	Pos : POSITION;    
    vec4  BlendIndices : BLENDINDICES;    
    vec2	TexCoord : TEXCOORD0;
    vec2	TexCoord1 : TEXCOORD1;
};

struct appdataNoClouds {
    vec4	Pos : POSITION;    
    vec4  BlendIndices : BLENDINDICES;    
    vec2	TexCoord : TEXCOORD0;
};

struct VS_OUTPUT {
	vec4 HPos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
	vec2 Tex1	: TEXCOORD1;
	vec4 FadeOut: COLOR0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD4;
	float OBF2Up : TEXCOORD5;      // height over the horizon, 0..1
#endif
};

struct VS_OUTPUTNoClouds {
	vec4 HPos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD4;
	float OBF2Up : TEXCOORD5;      // height over the horizon, 0..1
#endif
};

// Sun flare and flare occlusion: the stock structures without the clip position, so these passes stay exactly as in the stock file.
struct VS_OUTPUTFlare {
	vec4 HPos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
};

struct PS_INPUTFlare {
	vec4 HPos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
	vec2 Tex1	: TEXCOORD1;
	vec4 FadeOut: COLOR0;
};

struct VS_OUTPUTDualClouds {
	vec4 HPos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
	vec2 Tex1	: TEXCOORD1;
	vec2 Tex2	: TEXCOORD2;
	vec4 FadeOut: COLOR0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD4;
	float OBF2Up : TEXCOORD5;      // height over the horizon, 0..1
#endif
};

VS_OUTPUT vsSkyDome(appdata input)
{
	VS_OUTPUT Out;
 	Out.HPos = mul(vec4(input.Pos.xyz, 1.0), viewProjMatrix);
 	Out.Tex0 = input.TexCoord;
	Out.Tex1 = (input.TexCoord1.xy + texOffset.xy);
	float dist = length(input.Pos.xyz);
	Out.FadeOut = 1-saturate((dist - fadeOutDist.x) / fadeOutDist.y);	//tl: TODO - optimize out division
	Out.FadeOut *= input.Pos.y > 0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Clip = Out.HPos;
	OBF2_SKY_FAR(Out.HPos)
	Out.OBF2Up = normalize(input.Pos.xyz).y;
#endif
	return Out;
}

VS_OUTPUTNoClouds vsSkyDomeNoClouds(appdataNoClouds input)
{
	VS_OUTPUTNoClouds Out;
	vec4 posScaled = vec4(input.Pos.xyz, 10.0); //plo: fix for artifacts on BFO.
	Out.HPos = mul(posScaled, viewProjMatrix);
	Out.Tex0 = input.TexCoord;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Clip = Out.HPos;
	OBF2_SKY_FAR(Out.HPos)
	Out.OBF2Up = normalize(input.Pos.xyz).y;
#endif
	return Out;
}

VS_OUTPUTDualClouds vsSkyDomeDualClouds(appdata input)
{
	VS_OUTPUTDualClouds Out;
 	Out.HPos = mul(vec4(input.Pos.xyz, 1.0), viewProjMatrix);
 	Out.Tex0 = input.TexCoord;
	Out.Tex1 = (input.TexCoord1.xy + texOffset.xy);
	Out.Tex2 = (input.TexCoord1.xy + texOffset2.xy);
	float dist = length(input.Pos.xyz);
	Out.FadeOut = 1-saturate((dist - fadeOutDist.x) / fadeOutDist.y);	//tl: TODO - optimize out division
	Out.FadeOut *= input.Pos.y > 0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Clip = Out.HPos;
	OBF2_SKY_FAR(Out.HPos)
	Out.OBF2Up = normalize(input.Pos.xyz).y;
#endif
	return Out;
}

#if OBF2_TIER >= 2020 && OBF2_SM5
// Switch skyDetail (both versions of 2026). One texel of the sky covers 8 pixels on a 4K screen, 40 in a rifle scope: a cloud is a soft stain. Here the place where the picture is read moves by up to a
// texel, another way in each eddy, large eddies more than small ones. The soft edge of a cloud gets the torn edge of a real one. Clear sky stays clear: moving a plain colour changes nothing.
#include "shaders/OpenBF2_CloseDetail.hlsli"
scalar OBF2SkySize : OBF2SKYSIZE;             // sizes of the pictures (enhancedSizeCode in Geom/EnhancedHeightMaps.cpp): sky, first and second layer of clouds
scalar OBF2CloudSize0 : OBF2CLOUDSIZE0;
scalar OBF2CloudSize1 : OBF2CLOUDSIZE1;

// strength 0..1. much = 0 where a texel is not larger than two pixels. around = this picture goes once round the dome: its right side must meet its left side
float2 obf2SkyMove(float2 uv, float sizes, float strength, bool around, out float much)
{
	float2 size = obf2SizeOf(sizes), move = float2(0.0, 0.0);
	float texels = max(length(ddx(uv) * size), length(ddy(uv) * size));
	much = sizes > 0.5 ? saturate(0.5 / max(texels, 1e-5) - 1.0) * OBF2CloseDetail.y : 0.0;
	[branch] if (much > 0.0)
	{
		float3 eddy = obf2Grains(uv * size * OBF2_SKY_EDDY, texels * OBF2_SKY_EDDY, 0.7);
		float seam = around ? smoothstep(0.95, 1.0, uv.x) : 0.0;
		[branch] if (seam > 0.0) eddy = lerp(eddy, obf2Grains(float2(uv.x - 1.0, uv.y) * size * OBF2_SKY_EDDY, texels * OBF2_SKY_EDDY, 0.7), seam);
		move = eddy.yz * (OBF2_SKY_TEAR * much * strength) / size;
	}
	return move;
}

// Clouds that drift: the eddies drift with them
float2 obf2CloudPlace(float2 uv, float sizes)
{
	float much;
	return uv + obf2SkyMove(uv, sizes, 1.0, false, much);
}
#define OBF2_SKY_UP(i) (i).OBF2Up
#define OBF2_CLOUD0(uv) obf2CloudPlace(uv, OBF2CloudSize0)
#define OBF2_CLOUD1(uv) obf2CloudPlace(uv, OBF2CloudSize1)

// Reads four by four texels with a round weight (B-spline), so the squares of the straight filter do not show
float3 obf2SkyRound(float2 uv, float2 size)
{
	float2 at = uv * size - 0.5, f = frac(at), g = 1.0 - f, i = at - f;
	float2 w0 = g * g * g / 6.0, w3 = f * f * f / 6.0, w1 = 2.0 / 3.0 - f * f * (1.0 - 0.5 * f), w2 = 1.0 - w0 - w1 - w3;
	float2 left = w0 + w1, right = w2 + w3, a = (i - 0.5 + w1 / left) / size, b = (i + 1.5 + w3 / right) / size;
	return (tex2Dlod(samplerClamp, float4(a, 0, 0)).rgb * left.x + tex2Dlod(samplerClamp, float4(b.x, a.y, 0, 0)).rgb * right.x) * left.y
	     + (tex2Dlod(samplerClamp, float4(a.x, b.y, 0, 0)).rgb * left.x + tex2Dlod(samplerClamp, float4(b, 0, 0)).rgb * right.x) * right.y;
}
#else
#define OBF2_SKY_UP(i) 0
#define OBF2_CLOUD0(uv) (uv)
#define OBF2_CLOUD1(uv) (uv)
#endif

// The sky pictures are 2048 x 512 with DXT compression, so on the screen every block of 4 texels is a square of about 10 pixels. 2020+: twelve samples around the pixel
// smooth those squares away. Only small steps (up to about 4 of 100) are smoothed: the edges of clouds stay, and the average stays. The alpha (cloud mask) is untouched.
// up = height over the horizon. Many skies have painted hills there: they keep nearly straight edges.
vec4 obf2SkyPicture(vec2 uv, scalar up)
{
#if OBF2_TIER >= 2020 && OBF2_SM5
	float much;
	uv += obf2SkyMove(uv, OBF2SkySize, lerp(0.25, 1.0, smoothstep(0.05, 0.2, up)), true, much);
#endif
	vec4 c = tex2D(samplerClamp, uv);
#if OBF2_TIER >= 2020 && OBF2_SM5
	[branch] if (much > 0.0) c.rgb = lerp(c.rgb, obf2SkyRound(uv, obf2SizeOf(OBF2SkySize)), much);
	static const float2 kPlace[12] = { float2(-1, -1), float2(1, -1), float2(-1, 1), float2(1, 1), float2(-2.5, 0), float2(2.5, 0), float2(0, -2.5), float2(0, 2.5),
	                                   float2(-3, -3), float2(3, -3), float2(-3, 3), float2(3, 3) };
	float3 sum = c.rgb; float weight = 1.0;
	for (int i = 0; i < 12; ++i)
	{
		float3 s = tex2Dlod(samplerClamp, float4(uv + kPlace[i] / float2(2048.0, 512.0), 0, 0)).rgb;
		float3 d = abs(s - c.rgb);
		float w = saturate(1.0 - max(d.r, max(d.g, d.b)) * OBF2_SKY_SMOOTH);
		// With skyDetail the round filter has taken the squares away already. This one leaves steps alone and evens out the rest, so it made flat areas with hard edges out of the clouds, like a painting
		// (Sharqi Peninsula, Fushe Pass, 2026-12-24).
		w *= 1.0 - much;
		sum += s * w; weight += w;
	}
	c.rgb = sum / weight;
#endif
	return c;
}

vec4 psSkyDome_Retail(VS_OUTPUT indata) : COLOR
{
	vec4 sky = obf2SkyPicture(indata.Tex0, OBF2_SKY_UP(indata));
	vec4 cloud = tex2D(samplerWrap1, OBF2_CLOUD0(indata.Tex1)) * indata.FadeOut;
	return vec4(lerp(sky.rgb,cloud.rgb,cloud.a), 1);
}
vec4 psSkyDome(VS_OUTPUT indata) : COLOR
{
	return obf2SkyDither(OBF2_SKY_COLOR(psSkyDome_Retail(indata), indata), indata.Tex0) + OBF2_SUN_DISC(indata, tex2D(samplerWrap1, indata.Tex1).a * indata.FadeOut.a);
}

vec4 psSkyDomeLit_Retail(VS_OUTPUT indata) : COLOR
{
	vec4 sky = obf2SkyPicture(indata.Tex0, OBF2_SKY_UP(indata));
	sky.rgb += lightingColor.rgb * (sky.a * lightingBlend);

	vec4 cloud = tex2D(samplerWrap1, OBF2_CLOUD0(indata.Tex1)) * indata.FadeOut;
	return vec4(lerp(sky.rgb,cloud.rgb,cloud.a), 1);
}
vec4 psSkyDomeLit(VS_OUTPUT indata) : COLOR
{
	return obf2SkyDither(OBF2_SKY_COLOR(psSkyDomeLit_Retail(indata), indata), indata.Tex0) + OBF2_SUN_DISC(indata, tex2D(samplerWrap1, indata.Tex1).a * indata.FadeOut.a);
}

vec4 psSkyDomeUnderWater(VS_OUTPUT indata) : COLOR
{
	return underwaterFog;
}

vec4 psSkyDomeNoClouds_Retail(VS_OUTPUTNoClouds indata) : COLOR
{
	return obf2SkyPicture(indata.Tex0, OBF2_SKY_UP(indata));
}
vec4 psSkyDomeNoClouds(VS_OUTPUTNoClouds indata) : COLOR
{
	return obf2SkyDither(OBF2_SKY_COLOR(psSkyDomeNoClouds_Retail(indata), indata), indata.Tex0) + OBF2_SUN_DISC(indata, 0.0);
}

vec4 psSkyDomeNoCloudsLit_Retail(VS_OUTPUTNoClouds indata) : COLOR
{
	vec4 sky = obf2SkyPicture(indata.Tex0, OBF2_SKY_UP(indata));
	sky.rgb += lightingColor.rgb * (sky.a * lightingBlend);
	return sky;
}
vec4 psSkyDomeNoCloudsLit(VS_OUTPUTNoClouds indata) : COLOR
{
	return obf2SkyDither(OBF2_SKY_COLOR(psSkyDomeNoCloudsLit_Retail(indata), indata), indata.Tex0) + OBF2_SUN_DISC(indata, 0.0);
}

vec4 psSkyDomeDualClouds_Retail(VS_OUTPUTDualClouds indata) : COLOR
{
	vec4 sky = obf2SkyPicture(indata.Tex0, OBF2_SKY_UP(indata));
	vec4 cloud = tex2D(samplerWrap1, OBF2_CLOUD0(indata.Tex1));
	vec4 cloud2 = tex2D(samplerWrap2, OBF2_CLOUD1(indata.Tex2));
	vec4 tmp = cloud * cloudLerpFactors.x + cloud2 * cloudLerpFactors.y;
	tmp *=  indata.FadeOut;
	return lerp(sky, tmp, tmp.a);
}
vec4 psSkyDomeDualClouds(VS_OUTPUTDualClouds indata) : COLOR
{
	return obf2SkyDither(OBF2_SKY_COLOR(psSkyDomeDualClouds_Retail(indata), indata), indata.Tex0)
		+ OBF2_SUN_DISC(indata, (tex2D(samplerWrap1, indata.Tex1).a * cloudLerpFactors.x + tex2D(samplerWrap2, indata.Tex2).a * cloudLerpFactors.y) * indata.FadeOut.a);
}


VS_OUTPUTFlare vsSkyDomeSunFlare(appdataNoClouds input)
{
	VS_OUTPUTFlare Out;
 	//Out.HPos = input.Pos * 10000;
 	Out.HPos = mul(vec4(input.Pos.xyz, 1.0), viewProjMatrix);
 	Out.Tex0 = input.TexCoord;
	return Out;
}

vec4 psSkyDomeSunFlare(PS_INPUTFlare indata) : COLOR
{
	//return 1;
	//return vec4(flareParams[0],0,0,1);
	vec3 rgb = tex2D(samplerClamp, indata.Tex0).rgb * flareParams[0];
	return vec4(rgb, 1);
}

vec4 psSkyDomeFlareOcclude(PS_INPUTFlare indata) : COLOR
{
	vec4 p = tex2D(samplerClamp, indata.Tex0);
	return vec4(0, 1, 0, p.a);
}


technique SkyDomeUnderWater
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;

 		VertexShader = compile vs_1_1 vsSkyDome();
		PixelShader = compile ps_1_1 psSkyDomeUnderWater();
	}
}

technique SkyDomeNV3x
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;

 		VertexShader = compile vs_1_1 vsSkyDome();
		PixelShader = compile ps_1_1 psSkyDome();
	}
}

technique SkyDomeNV3xLit
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;

 		VertexShader = compile vs_1_1 vsSkyDome();
		PixelShader = compile ps_1_1 psSkyDomeLit();
	}
}

technique SkyDomeNV3xNoClouds
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;
		
 		VertexShader = compile vs_1_1 vsSkyDomeNoClouds();
		PixelShader = compile ps_1_1 psSkyDomeNoClouds();
	}
}

technique SkyDomeNV3xNoCloudsLit
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;
		
 		VertexShader = compile vs_1_1 vsSkyDomeNoClouds();
		PixelShader = compile ps_1_1 psSkyDomeNoCloudsLit();
	}
}

technique SkyDomeNV3xDualClouds
{
	pass sky
	{
		AlphaBlendEnable = FALSE;
		ZWriteEnable = TRUE;
		ZFunc = LESSEQUAL;
			
 		VertexShader = compile vs_1_1 vsSkyDomeDualClouds();
		PixelShader = compile ps_1_1 psSkyDomeDualClouds();
	}
}

technique SkyDomeSunFlare
{
	pass sky
	{
		Zenable = FALSE;
		ZWriteEnable = FALSE;
		ZFunc = ALWAYS;
		CullMode = NONE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;
		FogEnable = FALSE;
		//ColorWriteEnable = 0;
 		VertexShader = compile vs_1_1 vsSkyDomeSunFlare();
		PixelShader = compile ps_1_1 psSkyDomeSunFlare();
	}
}

technique SkyDomeFlareOccludeCheck
{
	pass sky
	{
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		ZFunc = ALWAYS;
		CullMode = NONE;
		ColorWriteEnable = 0;

		AlphaBlendEnable = TRUE;

		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		AlphaTestEnable = TRUE;
		AlphaRef = 50;
		AlphaFunc = GREATER;

		
		//AlphaRef = 255;
		//AlphaFunc = LESS;
	
		FogEnable = FALSE;
			
 		VertexShader = compile vs_1_1 vsSkyDomeSunFlare();
		PixelShader = compile ps_1_1 psSkyDomeFlareOcclude();
	}
}

technique SkyDomeFlareOcclude
{
	pass sky
	{
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		ZFunc = LESS;
		CullMode = NONE;
		ColorWriteEnable = 0;

		AlphaBlendEnable = TRUE;

		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		AlphaTestEnable = TRUE;
		AlphaRef = 50;
		AlphaFunc = GREATER;

		
		//AlphaRef = 255;
		//AlphaFunc = LESS;
	
		FogEnable = FALSE;
			
 		VertexShader = compile vs_1_1 vsSkyDomeSunFlare();
		PixelShader = compile ps_1_1 psSkyDomeFlareOcclude();
	}
}
