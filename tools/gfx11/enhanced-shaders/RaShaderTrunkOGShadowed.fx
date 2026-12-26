// bf2ce-enhanced: TrunkOG with the dynamic sun shadow receiver. NEW name; the stock TrunkOG is untouched. Used only while openbf2.gfx.enhanced.shadowOvergrowth is on.
// Stock: direct sun term and ambient are summed in the vertex shader. Here they stay apart so that only the sun term is shadowed:
//   color = diffuse * (direct * shadowFactor + ambient). With shadow factor 1 this equals the stock result.
// Engine side: Geom/Overgrowth/OvergrowthShadowReceiver.cpp.
#define _HASSHADOW_ 1
#define _CUSTOMSHADOWSAMPLER_ s1
#undef PSVERSION
#define PSVERSION 20
// The profile must agree with PSVERSION 20: the engine binds the halved "Lights_1X" to an effect that reports a ps_1_x pixel shader, and CEXP(x) is x here. With ps_2_0 the shader gets the full light.
#undef PSMODEL
#define PSMODEL ps_2_0
#include "shaders/dataTypes.fx"
#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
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
	float4 TexShadow : TEXCOORD1;
	float4 Color : TEXCOORD2;     // direct sun term
	float4 Ambient : TEXCOORD3;   // ambient term
#if OBF2_SHARP_SUN
	float3 OBF2World : TEXCOORD4; // place in the world (OpenBF2_SunMap.hlsli)
	float OBF2Foot : TEXCOORD7;   // shade of the level at the foot of the tree, 1 = in the sun, and with the switch realLight off (OBF2_SunMapPlantFoot)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD5;  // place in the picture (OpenBF2_PlantLight.hlsli)
	float3 OBF2Side : TEXCOORD6;  // normal in the world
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
	Out.TexShadow = calcShadowProjection(float4(inPos.xyz, 1));
#if OBF2_SHARP_SUN
	Out.OBF2World = OBF2_SunMapWorld(Out.Pos);
#endif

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
		obf2Far.y = lerp(obf2Far.y, 1.0, OBF2_SunMapCovers(Out.OBF2World));      // where the sun map knows the leaves over the trunk, their shade is in it already
	#endif
	LdotN *= obf2Far.y;
#endif

	Out.Color.rgb = CEXP(Lights[0].color) * LdotN * (inPos.w / 32767) * (inPos.w / 32767);
#if OBF2_SHARP_SUN
	Out.OBF2Foot = 1.0;
	#if OBF2_REALISM && OBF2_SM5
	if (OBF2RealLight[0].w > 0.0)                                // the pixel shader knows where the sun gets to the tree
	{
		Out.OBF2Foot = obf2Far.x;
		Out.Color.rgb = CEXP(Lights[0].color) * LdotN;
	}
	#endif
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Color.rgb *= OBF2_CloudShadeClip(Out.Pos);   // cloud shadows
#endif
	Out.Ambient.rgb = OverGrowthAmbient * (inPos.w / 32767);
#if OBF2_REALISM && OBF2_SM5
	Out.Ambient.rgb *= obf2Far.z;
#endif

	return Out;
}

float4 basicPixelShader(VS_OUTPUT VsOut) : COLOR
{
	float4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0) * 2;
	float shadow = getShadowFactor(ShadowMapSampler, VsOut.TexShadow, 1, 20);
#if OBF2_SHARP_SUN
	float obf2Open = OBF2_SunMapPlantFoot(VsOut.OBF2World, OBF2_TRUNK_FAR, float2(VsOut.OBF2Foot * VsOut.OBF2Foot, OBF2_TRUNK_FAR));      // switch sunMap: shade of houses and of the leaves over it
	shadow = obf2Open * OBF2_ThingPlantIn(obf2Open, shadow, VsOut.OBF2World);      // switch thingShadows: soldiers and vehicles
#endif
	float3 color = diffuseMap.rgb * saturate(VsOut.Color.rgb * shadow + VsOut.Ambient.rgb);   // saturate as in the stock TrunkOG
#if OBF2_REALISM && OBF2_SM5
	if (OBF2RealLight[0].w > 0.0)      // switch realLight
	{
		float3 sunFull = CEXP(Lights[0].color.rgb), skyFull = OverGrowthAmbient.rgb;
		OBF2_TrunkGround();
	#if OBF2_SHARP_SUN
		VsOut.Ambient.rgb *= lerp(1.0, 1.0 / max(VsOut.OBF2Foot, 0.05), obf2Open);      // up where the sun gets to, the tree sees the sky too
	#endif
		color = diffuseMap.rgb * OBF2_RealLight(saturate(VsOut.Color.rgb * shadow + VsOut.Ambient.rgb), shadow * obf2Lum(VsOut.Color.rgb) / max(obf2Lum(sunFull), 0.004),
			OBF2_TRUNK_SKY * obf2Lum(VsOut.Ambient.rgb) / max(obf2Lum(skyFull), 0.004), sunFull * OBF2RealLight[1].w + skyFull);
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	color += diffuseMap.rgb * OBF2_TrunkLamps(VsOut.OBF2Side, VsOut.OBF2Clip);
#endif
	return float4(color, Transparency.a);
};

string GlobalParameters[] =
{
	"ShadowMap",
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
	"ShadowProjMat",
	"ShadowTrapMat",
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
