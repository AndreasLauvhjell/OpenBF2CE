// bf2ce-pimped override of retail 1.50 (bf2) RaShaderTrunkOG.fx (first made by gen-trunk.py, edited by hand since: do not run it again): cloud shadows, tier 2020+.
#include "shaders/dataTypes.fx"
#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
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
#include "shaders/OpenBF2_Wind.hlsli"
#endif
 
Light Lights[1];
vec4 	OverGrowthAmbient;

struct VS_OUTPUT
{
	float4 Pos	: POSITION0;
	float2 Tex0	: TEXCOORD0;
	float4 Color : TEXCOORD1;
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

	Out.Fog		= calcFog(Out.Pos.w);
	Out.Tex0	= tex0 / 32767.0f;

	normal = normal * 2.0f - 1.0f;

	float LdotN	= saturate((dot(normal, -Lights[0].dir)));
#if OBF2_REALISM && OBF2_SM5
	float3 obf2Far = OBF2_CrownFar(inPos.w);      // shade of the crown, 1 with the switch realLight off
	inPos.w = obf2Far.x * 32767;
	LdotN *= obf2Far.y;
#endif

	Out.Color.rgb = CEXP(Lights[0].color) * LdotN * (inPos.w / 32767) * (inPos.w / 32767);
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Color.rgb *= OBF2_CloudShadeClip(Out.Pos);   // cloud shadows: sun part only, the ambient comes after this
#endif
	Out.Color.rgb += OverGrowthAmbient * (inPos.w / 32767);
#if OBF2_REALISM && OBF2_SM5
	float obf2Baked = obf2Far.x;
	Out.Color.rgb = OBF2_RealLight(Out.Color.rgb, LdotN * obf2Baked * obf2Baked * OBF2_CloudShadeClip(Out.Pos), obf2Baked * obf2Far.z, CEXP(Lights[0].color.rgb) * OBF2RealLight[1].w + OverGrowthAmbient.rgb);      // switch realLight
#endif

	return Out;
}

// There will be small differences between this lighting and the one produced by the static mesh shader,
// not enough to worry about, ambient is added here and lerped in the static mesh, etc
// NOTE: could be an issue at some point.
float4 basicPixelShader(VS_OUTPUT VsOut) : COLOR
{
	float4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0) * 2;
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
