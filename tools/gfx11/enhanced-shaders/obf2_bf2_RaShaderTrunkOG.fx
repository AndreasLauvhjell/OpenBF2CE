// bf2ce-enhanced override of retail 1.50 (bf2) RaShaderTrunkOG.fx (first made by gen-trunk.py, edited by hand since: do not run it again): cloud shadows, tier 2020+.
#include "shaders/dataTypes.fx"
#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderTrunkOG = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#if OBF2_REALISM
#include "shaders/OpenBF2_RealLight.hlsli"
#define OBF2_CROWN_FAR 1
#include "shaders/OpenBF2_Crown.hlsli"
#endif
#if OBF2_SHARP_SUN
#include "shaders/OpenBF2_SunMap.hlsli"
#define OBF2_TRUNK_FAR 1.0        // metres: what is closer than this to a trunk throws no shadow on it
#endif
#include "shaders/OpenBF2_Wind.hlsli"
#include "shaders/OpenBF2_PlantLight.hlsli"      // switch manyLights: lamps, fires and explosions
#endif
 
Light Lights[1];
vec4 	OverGrowthAmbient;

struct VS_OUTPUT
{
	float4 Pos	: POSITION0;
	float2 Tex0	: TEXCOORD0;
	float4 Color : TEXCOORD1;
#if OBF2_SHARP_SUN
	float3 OBF2World : TEXCOORD2;    // place in the world (OpenBF2_SunMap.hlsli)
	float3 OBF2Shade : TEXCOORD3;    // as Color, but without the sun
	float OBF2Foot : TEXCOORD6;      // share of the sun at the foot of the tree (OBF2_SunMapPlantFoot), 1 with the switch realLight off
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD4;     // place in the picture (OpenBF2_PlantLight.hlsli)
	float3 OBF2Side : TEXCOORD5;     // normal in the world
#endif
	float Fog	: FOG;
};

texture	DiffuseMap;
sampler DiffuseMapSampler = sampler_state
{
	Texture = (DiffuseMap);
	MipFilter = LINEAR;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	AddressU  = WRAP;
	AddressV  = WRAP;
	MipMapLodBias = 0;
};

// INPUTS TO THE VERTEX SHADER FROM THE APP
string reqVertexElement[] = 
{
 	"Position",
 	"Normal",
	"TBase2D"
};

VS_OUTPUT basicVertexShader
(
float4 inPos: POSITION0,
#if OBF2_TIER >= 2020 && OBF2_SM5
float4 normalLift: NORMAL,     // w = how far this point bends in the wind (OBF2_WindFar)
#else
float3 normal: NORMAL,
#endif
float2 tex0	: TEXCOORD0
)
{
	VS_OUTPUT Out = (VS_OUTPUT)0;
#if OBF2_TIER >= 2020 && OBF2_SM5
	float3 normal = normalLift.xyz;
	if (OBF2WindParams.x > 0.0)
		inPos.xyz += OBF2_WindFar(normalLift.w, inPos.xyz, World);
#endif

	Out.Pos		= mul(float4(inPos.xyz, 1), WorldViewProjection);

	Out.Fog		= calcFog(OBF2_FogWay(Out.Pos));
	Out.Tex0	= tex0 / 32767.0f;

	normal = normal * 2.0f - 1.0f;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Clip = Out.Pos;
	Out.OBF2Side = normal;                                       // the cells of distant trees do not turn
#endif

	float LdotN	= saturate((dot(normal, -Lights[0].dir)));
#if OBF2_REALISM && OBF2_SM5
	float3 obf2Far = OBF2_CrownFar(inPos.w);      // shade of the crown, 1 with the switch realLight off
	inPos.w = obf2Far.x * 32767;
	#if OBF2_SHARP_SUN
		obf2Far.y = lerp(obf2Far.y, 1.0, OBF2_SunMapCovers(OBF2_SunMapWorld(Out.Pos)));      // where the sun map knows the leaves over the trunk, their shade is in it already
	#endif
	LdotN *= obf2Far.y;
	obf2Far.z *= OBF2_TRUNK_SKY;
	OBF2_TrunkGround();
#endif

	Out.Color.rgb = CEXP(Lights[0].color) * LdotN * (inPos.w / 32767) * (inPos.w / 32767);
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Color.rgb *= OBF2_CloudShadeClip(Out.Pos);   // cloud shadows: sun part only, the ambient comes after this
#endif
	Out.Color.rgb += OverGrowthAmbient * (inPos.w / 32767);
#if OBF2_SHARP_SUN
	Out.OBF2World = OBF2_SunMapWorld(Out.Pos);
	Out.OBF2Shade = OverGrowthAmbient.rgb * (inPos.w / 32767);
	Out.OBF2Foot = 1.0;
#endif
#if OBF2_REALISM && OBF2_SM5
	float obf2Baked = obf2Far.x, obf2Sun = obf2Baked;
	#if OBF2_SHARP_SUN
		if (OBF2RealLight[0].w > 0.0) { Out.OBF2Foot = obf2Baked * obf2Baked; obf2Sun = 1.0; }      // the pixel shader knows where the sun gets to the tree
	#endif
	Out.OBF2Shade = OBF2_RealLight(Out.OBF2Shade, 0.0, obf2Baked * obf2Far.z, CEXP(Lights[0].color.rgb) * OBF2RealLight[1].w + OverGrowthAmbient.rgb);
	Out.Color.rgb = OBF2_RealLight(Out.Color.rgb, LdotN * obf2Sun * obf2Sun * OBF2_CloudShadeClip(Out.Pos), obf2Sun * obf2Far.z, CEXP(Lights[0].color.rgb) * OBF2RealLight[1].w + OverGrowthAmbient.rgb);      // switch realLight
#endif

	return Out;
}

// There will be small differences between this lighting and the one produced by the static mesh shader,
// not enough to worry about, ambient is added here and lerped in the static mesh, etc
// NOTE: could be an issue at some point.
float4 basicPixelShader(VS_OUTPUT VsOut) : COLOR
{
	float4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0) * 2;
#if OBF2_SHARP_SUN
	float obf2Open = OBF2_SunMapPlantFoot(VsOut.OBF2World, OBF2_TRUNK_FAR, float2(VsOut.OBF2Foot, OBF2_TRUNK_FAR));
	obf2Open *= OBF2_ThingPlantIn(obf2Open, 1.0, VsOut.OBF2World);      // switch thingShadows: not searched where the sun does not get to
	VsOut.Color.rgb = lerp(VsOut.OBF2Shade, VsOut.Color.rgb, obf2Open);      // shade of houses and of the leaves over it, 1 with the switch sunMap off
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#if OBF2_TIER >= 2026
	VsOut.Color.rgb *= OBF2_NightAmbient(VsOut.OBF2Clip.w);
#endif
	VsOut.Color.rgb += OBF2_TrunkLamps(VsOut.OBF2Side, VsOut.OBF2Clip);
#endif
	float3 color = diffuseMap.rgb * VsOut.Color.rgb;
	return float4(color, Transparency.a);
};

string GlobalParameters[] =
{
	"GlobalTime",
	"FogRange",
	"FogColor",
};

string TemplateParameters[] = 
{
	"DiffuseMap"
};

string InstanceParameters[] =
{
	"WorldViewProjection",
#if OBF2_TIER >= 2020 && OBF2_SM5
	"World",
#endif
	"Lights",
	"OverGrowthAmbient",
	"Transparency"
};

technique defaultTechnique
{
	pass P0
	{
		vertexShader		= compile vs_1_1 basicVertexShader();
		pixelShader			= compile PSMODEL basicPixelShader();

#ifdef ENABLE_WIREFRAME
		FillMode			= WireFrame;
#endif
		FogEnable			= true;
	}
}
