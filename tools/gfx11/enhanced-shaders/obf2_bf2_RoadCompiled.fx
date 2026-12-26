#line 2 "RoadCompiled.fx"
// bf2ce-enhanced override of retail 1.50 (bf2) RoadCompiled.fx: the road gets the many dynamic lights (2015+, SM5).
// Retail roads receive no dynamic point lights at all (only the accumulation texture: sun + static). So nothing is counted twice; the terrain beside the road
// does get the new lights, so the road must too or it would look unlit next to it. With the switch off the added term is 0 = retail.
#include "shaders/raCommon.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RoadCompiled = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#define OBF2_LAMPCONTACT 1      // solid surfaces: short shadows of lamps (OpenBF2_LampContact.hlsli)
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#include "shaders/OpenBF2_CloseDetail.hlsli"
#include "shaders/OpenBF2_RoadFilter.hlsli"
#include "shaders/OpenBF2_Parallax.hlsli"
#include "shaders/OpenBF2_DepthLift.hlsli"   // switch depthLift
scalar		OBF2RoadSize0 : OBF2ROADSIZE0;      // sizes of the two textures (Geom/EnhancedHeightMaps.cpp)
scalar		OBF2RoadSize1 : OBF2ROADSIZE1;
scalar		OBF2RoadHeight0 : OBF2ROADHEIGHT0;  // height of their relief / width of the tile, 0 = no height map (switch parallax)
scalar		OBF2RoadHeight1 : OBF2ROADHEIGHT1;
texture		OBF2RoadHeightMap0 : OBF2ROADHEIGHTMAP0;
texture		OBF2RoadHeightMap1 : OBF2ROADHEIGHTMAP1;
sampler OBF2RoadHeights0 = sampler_state { Texture = (OBF2RoadHeightMap0); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = CLAMP; AddressV = WRAP; };
sampler OBF2RoadHeights1 = sampler_state { Texture = (OBF2RoadHeightMap1); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };
#if OBF2_REALISM
float4 OBF2SunDirection;       // from the sun to the scene, world space
#define OBF2_SKYSHINE 1
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#include "shaders/OpenBF2_SkyShine.hlsli"
#endif
#endif

mat4x4	mWorldViewProj : WorldViewProjection;
scalar		fTexBlendFactor : TexBlendFactor;
vec2		vFadeoutValues : FadeOut;
vec4		vLocalEyePos : LocalEye;
vec4		vCameraPos : CAMERAPOS;
scalar		vScaleY : SCALEY;
vec4		vSunColor : SUNCOLOR;
vec4 		vGIColor : GICOLOR;

vec4		vTexProjOffset : TEXPROJOFFSET;
vec4		vTexProjScale : TEXPROJSCALE;

texture detail0 : TEXLAYER3;
texture detail1 : TEXLAYER4;
texture lighting : TEXLAYER2;

sampler sampler0 = sampler_state
{
	Texture 		= (detail0);
	AddressU 		= CLAMP;
	AddressV 		= WRAP;
	MipFilter 		= FILTER_ROAD_MIP;
	MinFilter 		= FILTER_ROAD_DIFF_MIN;
	MagFilter 		= FILTER_ROAD_DIFF_MAG;
#ifdef FILTER_ROAD_DIFF_MAX_ANISOTROPY
	MaxAnisotropy 	= FILTER_ROAD_DIFF_MAX_ANISOTROPY;
#endif
};
sampler sampler1 = sampler_state
{
	Texture 		= (detail1);
	AddressU 		= WRAP;
	AddressV 		= WRAP;
	MipFilter 		= FILTER_ROAD_MIP;
	MinFilter 		= FILTER_ROAD_DIFF_MIN;
	MagFilter 		= FILTER_ROAD_DIFF_MAG;
#ifdef FILTER_ROAD_DIFF_MAX_ANISOTROPY
	MaxAnisotropy 	= FILTER_ROAD_DIFF_MAX_ANISOTROPY;
#endif
};
sampler sampler2 = sampler_state
{
	Texture = (lighting);
	AddressU = CLAMP;
	AddressV = CLAMP;
	MinFilter = POINT;
	MagFilter = POINT;
	MipFilter = NONE;
};
struct APP2VS
{
	vec4 Pos	: POSITION;
	vec2 Tex0	: TEXCOORD0;
	vec2 Tex1	: TEXCOORD1;
//	vec4 MorphDelta: POSITION1;
	scalar  Alpha    : TEXCOORD2;
};

struct VS2PS
{
    vec4	Pos : POSITION;
    vec2	Tex0 : TEXCOORD0;
    vec2	Tex1 : TEXCOORD1;
    vec4	PosTex : TEXCOORD2;
#if OBF2_TIER >= 2015 && OBF2_SM5
    vec4	OBF2Clip : TEXCOORD3;
#endif
    scalar  ZFade : COLOR;
    scalar  Fog  : FOG;
};

vec4 projToLighting(vec4 hPos)
{
	vec4 tex;

	//tl: This has been rearranged optimally (I believe) into 1 MUL and 1 MAD,
	//    don't change this without thinking twice. 
	//    ProjOffset now includes screen->texture bias as well as half-texel offset
	//    ProjScale is screen->texture scale/invert operation
	// tex = (hpos.x * 0.5 + 0.5 + htexel, hpos.y * -0.5 + 0.5 + htexel, hpos.z, hpos.w)
 	tex = hPos * vTexProjScale + (vTexProjOffset * hPos.w);

	return tex;
}

VS2PS RoadCompiledVS(APP2VS input)
{
	VS2PS outdata;

	vec4 wPos = input.Pos;
	
	scalar cameraDist = length(vLocalEyePos - input.Pos);
	scalar interpVal = saturate(cameraDist * vFadeoutValues.x - vFadeoutValues.y);
//	wPos.y += 0.01 * (1-interpVal);
	wPos.y += .01;
	
	outdata.Pos = mul(wPos, mWorldViewProj);

	
//	outdata.PosTex.xy = outdata.Pos.xy/outdata.Pos.w;
// 	outdata.PosTex.xy = (outdata.PosTex.xy + 1) / 2;
// 	outdata.PosTex.y = 1-outdata.PosTex.y;
// 	outdata.PosTex.xy = outdata.PosTex.xy * outdata.Pos.w;
//	outdata.PosTex.zw = outdata.Pos.zw;
	
	outdata.PosTex = projToLighting(outdata.Pos);
#if OBF2_TIER >= 2015 && OBF2_SM5
	outdata.OBF2Clip = outdata.Pos;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	outdata.Pos.z = OBF2_FlatLift(outdata.Pos, 0.00001, wPos.xyz - vLocalEyePos.xyz, float3(0.0, 1.0, 0.0), OBF2_ROADLIFT);
#endif
	
	outdata.Tex0.xy = input.Tex0;
	outdata.Tex1 = input.Tex1;
	
	outdata.ZFade = 1 - saturate((cameraDist * vFadeoutValues.x) - vFadeoutValues.y);
	outdata.ZFade *= input.Alpha;
	
	outdata.Fog = OBF2_FogCorner(outdata.Pos);      // with radialFog in the pixel shader
	
	return outdata;
}


#if OBF2_TIER >= 2020 && OBF2_SM5
// Depth in the road (switch parallax). uv, dx, dy = the picture that has the height map, other = the other picture, which moves with it. place = place from the camera, right and below = its ddx and ddy. Gives back x = share of the sun, y = share of the sky that
// reaches the holes, 1 = all ("2026 realistic" only).
float2 obf2RoadRelief(sampler2D heights, float ratio, float weight, float3 place, float3 right, float3 below, float2 dx, float2 dy, float2 otherDx, float2 otherDy, float sunHere, inout float2 uv, inout float2 other)
{
	float3 alongU, alongV, up;
	float2 full, lit = float2(1.0, 1.0);
	OBF2_ParallaxAxes(place, right, below, dx, dy, ratio * weight, alongU, alongV, up, full);
	[branch] if (full.x > 0.0)
	{
		float3 eye = -normalize(place);
		float flatPart = tex2Dlod(heights, float4(uv, 0.0, 16.0)).a;           // the smallest level = the mean height
		float2 shift = OBF2_ParallaxShift(heights, uv, dx, dy, full, flatPart, float3(dot(eye, alongU), dot(eye, alongV), dot(eye, up)));
		uv += shift;
		other += OBF2_ParallaxFollow(shift, dx, dy, otherDx, otherDy);
#if OBF2_REALISM
#if OBF2_TIER >= 2026
		float3 sun = -OBF2_NightWay(OBF2SunDirection.xyz);
#else
		float3 sun = -OBF2SunDirection.xyz;
#endif
		[branch] if (sunHere > 0.01) lit.x = OBF2_ParallaxSun(heights, uv, dx, dy, full, float3(dot(sun, alongU), dot(sun, alongV), dot(sun, up)));
		lit.y = OBF2_ParallaxSky(heights, uv, dx, dy, full);
#endif
	}
	return lit;
}
#endif

vec4 RoadCompiledPS(VS2PS indata) : COLOR0
{
#if OBF2_TIER >= 2015 && OBF2_SM5
	clip(indata.ZFade > 0.0 ? 1.0 : -1.0);   // behind the distance where the road has faded away the blend adds nothing: no light either
#endif
//	return 0;
//	return vec4(indata.Tex0AndZFade.z, 0, 0, 1);
	
#if OBF2_TIER >= 2020 && OBF2_SM5
	float3 obf2RoadGrain = float3(0.0, 0.0, 0.0);      // switch closeDetail
	vec4 accumlights = tex2Dproj(sampler2, indata.PosTex);
	float2 obf2Uv0 = indata.Tex0, obf2Uv1 = indata.Tex1 * 0.1;
	// Size of the pixel in both pictures, before anything moves: a move that jumps at the edge of a hole must not make the picture blurred there.
	float2 obf2Dx0 = ddx(obf2Uv0), obf2Dy0 = ddy(obf2Uv0), obf2Dx1 = ddx(obf2Uv1), obf2Dy1 = ddy(obf2Uv1);
	float3 obf2Place = float3(dot(OBF2ClipToWorld[0].xyz, indata.OBF2Clip.xyw), dot(OBF2ClipToWorld[1].xyz, indata.OBF2Clip.xyw), dot(OBF2ClipToWorld[2].xyz, indata.OBF2Clip.xyw));      // from the camera
	float3 obf2Right = ddx(obf2Place), obf2Below = ddy(obf2Place);
	float2 obf2Lit = float2(1.0, 1.0);
	// One relief per road: the one of the picture that is seen most. A picture that shows weakly gives a weak relief.
	float obf2Shown = OBF2_GroundRelief();                   // switch groundRelief
	float obf2First = OBF2RoadHeight0 * fTexBlendFactor, obf2Second = OBF2RoadHeight1 * (1.0 - fTexBlendFactor);
	[branch] if (OBF2ParallaxParams.x > 0.0 && obf2Shown > 0.0 && obf2First + obf2Second > 0.0)
	{
		[branch] if (obf2First >= obf2Second)
			obf2Lit = obf2RoadRelief(OBF2RoadHeights0, OBF2RoadHeight0 * obf2Shown, saturate(2.0 * fTexBlendFactor), obf2Place, obf2Right, obf2Below, obf2Dx0, obf2Dy0, obf2Dx1, obf2Dy1, accumlights.w, obf2Uv0, obf2Uv1);
		else
			obf2Lit = obf2RoadRelief(OBF2RoadHeights1, OBF2RoadHeight1 * obf2Shown, saturate(2.0 - 2.0 * fTexBlendFactor), obf2Place, obf2Right, obf2Below, obf2Dx1, obf2Dy1, obf2Dx0, obf2Dy0, accumlights.w, obf2Uv1, obf2Uv0);
	}
	obf2Uv0 += OBF2_CloseRoad(obf2Uv0, obf2Dx0, obf2Dy0, obf2Right, obf2Below, OBF2RoadSize0, fTexBlendFactor, obf2RoadGrain);
	obf2Uv1 += OBF2_CloseRoad(obf2Uv1, obf2Dx1, obf2Dy1, obf2Right, obf2Below, OBF2RoadSize1, 1.0 - fTexBlendFactor, obf2RoadGrain);
	vec4 t0 = tex2Dgrad(sampler0, obf2Uv0, obf2Dx0, obf2Dy0);
	vec4 t1 = tex2Dgrad(sampler1, obf2Uv1, obf2Dx1, obf2Dy1);
#else
	vec4 t0 = tex2D(sampler0, indata.Tex0);
	vec4 t1 = tex2D(sampler1, indata.Tex1*0.1);
	vec4 accumlights = tex2Dproj(sampler2, indata.PosTex);
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	accumlights.w *= obf2Lit.x;                              // small shadows of the relief: the sunlight only
	accumlights.w *= OBF2_CloudShadeClip(indata.OBF2Clip);   // cloud shadows: the baked sunlight only
#endif
	vec4 light = ((accumlights.w * vSunColor*2) + accumlights)*2;
#if OBF2_REALISM && OBF2_SM5
	OBF2_UseGroundLight(indata.OBF2Clip, float3(0.0, 1.0, 0.0));
	OBF2_RoadShine(indata.OBF2Clip, accumlights.rgb, vGIColor.rgb, 2.0 * lerp(t1.rgb, t0.rgb, fTexBlendFactor));      // switch skyShine
	obf2Relief = obf2Lit.y;                                  // the holes see less of the sky
	light.rgb = 2 * OBF2_RealGround(light.rgb * 0.5, accumlights.w, accumlights.rgb, vSunColor.rgb, vGIColor.rgb);      // switch realLight, as the ground
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
	// Local contrast as on the ground, for shapes and not for grain: the band between 2 and 16 pixels (1 and 4 mip levels blurrier than the look-up) grows, single pixels do not. The average
	// stays. Alpha (the edge of the road) is not touched.
	[branch] if (obf2Shown > 0.0)
	{
		t0.rgb = max(t0.rgb + (tex2Dgrad(sampler0, obf2Uv0, 2.0 * obf2Dx0, 2.0 * obf2Dy0).rgb - tex2Dgrad(sampler0, obf2Uv0, 16.0 * obf2Dx0, 16.0 * obf2Dy0).rgb) * (obf2Shown * (OBF2_ROAD_CONTRAST - 1.0)), 0.0);
		t1.rgb = max(t1.rgb + (tex2Dgrad(sampler1, obf2Uv1, 2.0 * obf2Dx1, 2.0 * obf2Dy1).rgb - tex2Dgrad(sampler1, obf2Uv1, 16.0 * obf2Dx1, 16.0 * obf2Dy1).rgb) * (obf2Shown * (OBF2_ROAD_CONTRAST - 1.0)), 0.0);
	}
#endif
	vec4 final;
	final.rgb = lerp(t1, t0, fTexBlendFactor);
#if OBF2_TIER >= 2020 && OBF2_SM5
	final.rgb *= OBF2_CloseRoadTone(obf2RoadGrain, accumlights.w);
#endif
	final.a = t0.a * indata.ZFade;
	
#if OBF2_TIER >= 2015 && OBF2_SM5
#if OBF2_TIER >= 2026
	obf2NightRed = OBF2Night[0].x;              // the light map of a night level has the lamps
#endif
	float3 obf2Many = 2.0 * OBF2_ManyLights(indata.OBF2Clip);   // [CHOSEN] x2 so the lit road matches the terrain's contribution (terrain adds 0.5 before its x4)
#if OBF2_TIER >= 2026
	light.rgb = OBF2_NightMoving(light.rgb, accumlights.w, 4 * vSunColor.rgb);
#endif
	light.rgb += obf2Many;
#if OBF2_REALISM
	light.rgb += OBF2_NightGroundBounce(indata.OBF2Clip, float3(0.0, 1.0, 0.0), light.rgb, 1.0);      // night: light of the lamps from ground and walls
#endif
#endif
	final.rgb *= light.xyz;
	final.rgb = OBF2_FogHere(final.rgb, indata.OBF2Clip);      // switch radialFog
#ifdef OBF2_GREY
	final.rgb = OBF2_LightOnly(final.rgb);
#endif

	return final;
}

struct VS2PSDx9
{
    vec4	Pos : POSITION;
    vec2	Tex0 : TEXCOORD0;
    vec2	Tex1 : TEXCOORD1;
    scalar    ZFade : COLOR;
    scalar Fog : FOG;
};

VS2PSDx9 RoadCompiledVSDx9(APP2VS input)
{
	VS2PSDx9 outdata;
	outdata.Pos = mul(input.Pos, mWorldViewProj);
		
	outdata.Tex0.xy = input.Tex0;
	outdata.Tex1 = input.Tex1;
	
	vec3 dist = (vLocalEyePos - input.Pos);
	outdata.ZFade = dot(dist, dist);
	outdata.ZFade = (outdata.ZFade - vFadeoutValues.x) * vFadeoutValues.y;
	outdata.ZFade = 1 - saturate(outdata.ZFade);
	
	outdata.Fog = calcFog(OBF2_FogWay(outdata.Pos));
	
	return outdata;
}

vec4 RoadCompiledPSDx9(VS2PSDx9 indata) : COLOR0
{
	vec4 t0 = tex2D(sampler0, indata.Tex0);
	vec4 t1 = tex2D(sampler1, indata.Tex1);

	vec4 final;
	final.rgb = lerp(t1, t0, fTexBlendFactor);
	final.a = t0.a * indata.ZFade;
	return final;
}

technique roadcompiledFull
<
	int DetailLevel = DLHigh+DLNormal+DLLow+DLAbysmal;
	int Compatibility = CMPR300+CMPNV2X;
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1 },
//		{ 0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 1 },
		{ 0, D3DDECLTYPE_FLOAT1, D3DDECLUSAGE_TEXCOORD, 2 },
		DECLARATION_END	// End macro
	};
	int TechniqueStates = D3DXFX_DONOTSAVESHADERSTATE;
>
{
	pass NV3x
	{
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
//		DepthBias = -0.0001f;
//		SlopeScaleDepthBias = -0.00001f;
//		FillMode = WIREFRAME;
		ZEnable = TRUE;
		ZWriteEnable = FALSE;
		FogEnable = true;
		VertexShader = compile vs_1_1 RoadCompiledVS();
		PixelShader = compile ps_1_4 RoadCompiledPS();
	}

	pass DirectX9
	{
		AlphaBlendEnable = FALSE;
		//AlphaBlendEnable = TRUE;
		//SrcBlend = SRCALPHA;
		//DestBlend = INVSRCALPHA;
		DepthBias = -0.0001f;
		SlopeScaleDepthBias = -0.00001f;
		ZEnable = FALSE;
//		FillMode = WIREFRAME;
		VertexShader = compile vs_1_1 RoadCompiledVSDx9();
		PixelShader = compile LOWPSMODEL RoadCompiledPSDx9();
	}
}

vec4 RoadCompiledPS_LightingOnly(VS2PS indata) : COLOR0
{
//	vec4 t0 = tex2D(sampler0, indata.Tex0AndZFade);
//	vec4 t2 = tex2D(sampler2, indata.PosTex);

//	vec4 final;
//	final.rgb = t2;
//	final.a = t0.a * indata.Tex0AndZFade.z;
//	return final;
return 0;
}

technique roadcompiledLightingOnly
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 1 },
		{ 0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 1 },
		DECLARATION_END	// End macro
	};
>
{
	pass p0
	{
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		DepthBias = -0.000025;
		//SlopeScaleDepthBias = -0.5;
		ZEnable = FALSE;
//CullMode = NONE;
//FillMode = WIREFRAME;	
		VertexShader = compile vs_1_1 RoadCompiledVS();
		PixelShader = compile LOWPSMODEL RoadCompiledPS_LightingOnly();
	}
}
