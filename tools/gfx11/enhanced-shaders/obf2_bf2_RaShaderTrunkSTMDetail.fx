// bf2ce-enhanced override of retail 1.50 (bf2) RaShaderTrunkSTMDetail.fx (first made by gen-trunk.py, edited by hand since: do not run it again): cloud shadows, tier 2020+.
#include "shaders/dataTypes.fx"
#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderTrunkSTMDetail = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#if OBF2_REALISM
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_Crown.hlsli"
#endif
#if OBF2_SHARP_SUN
#include "shaders/OpenBF2_SunMap.hlsli"
#endif
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#include "shaders/OpenBF2_Wind.hlsli"
scalar	ObjRadius = 2;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_PlantLight.hlsli"      // switch manyLights: lamps, fires and explosions
#endif
#if OBF2_REALISM && OBF2_SM5      // night: a tree that fades in is drawn after the lit air
#include "shaders/OpenBF2_FogLight.hlsli"
float4 OBF2FogLight[4];
#include "shaders/OpenBF2_LateLamps.hlsli"
#endif

#ifndef _HASSHADOW_
#define _HASSHADOW_ 0
#endif
#define OBF2_TRUNK_THICK 0.6      // metres: a trunk throws no shadow on itself, also when the wind bends it
 
//vec3	TreeSkyColor;
vec4 	OverGrowthAmbient;
Light	Lights[1];
vec4	PosUnpack;
vec2	NormalUnpack;
scalar	TexUnpack;

struct VS_OUTPUT
{
	vec4 Pos	: POSITION0;
	vec2 Tex0	: TEXCOORD0;
	vec2 Tex1	: TEXCOORD1;
#if _HASSHADOW_
	vec4 TexShadow	: TEXCOORD2;
#endif
	vec4 Color  : COLOR0;
	scalar Fog	: FOG;
#if OBF2_REALISM && OBF2_SM5 && _HASSHADOW_
	scalar OBF2Sky : TEXCOORD3;   // sky that is left under the crown (OpenBF2_Crown.hlsli)
#endif
#if OBF2_SHARP_SUN
	float3 OBF2World : TEXCOORD4;    // place in the world (OpenBF2_SunMap.hlsli)
#if !_HASSHADOW_
	float3 OBF2Shade : TEXCOORD5;    // as Color, but without the sun
#endif
#endif
#if OBF2_REALISM && OBF2_SM5
	scalar OBF2Foot : TEXCOORD8;     // shade of the level at the foot of the tree, 1 = in the sun
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 OBF2Clip : TEXCOORD6;     // place in the picture (OpenBF2_PlantLight.hlsli)
	float3 OBF2Side : TEXCOORD7;     // normal in the world
#endif
};

texture	DetailMap;
sampler DetailMapSampler = sampler_state
{
	Texture = (DetailMap);
	MipFilter = LINEAR;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	AddressU  = WRAP;
	AddressV  = WRAP;
	MipMapLodBias = 0;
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
 	"PositionPacked",
 	"NormalPacked8",
	"TBasePacked2D"
#ifndef BASEDIFFUSEONLY
	,"TDetailPacked2D"
#endif
};

VS_OUTPUT basicVertexShader
(
	vec4 inPos: POSITION0,
	vec3 normal: NORMAL,
	vec2 tex0	: TEXCOORD0
#ifndef BASEDIFFUSEONLY
	,vec2 tex1	: TEXCOORD1
#endif
)
{
	VS_OUTPUT Out = (VS_OUTPUT)0;

	inPos *= PosUnpack;
#if OBF2_TIER >= 2015 && OBF2_SM5
	if (OBF2WindParams.x > 0.0)
		inPos.xyz += OBF2_WindTree(inPos.y, ObjRadius, World);
#endif
	Out.Pos		= mul(vec4(inPos.xyz, 1), WorldViewProjection);
#if OBF2_SHARP_SUN
	Out.OBF2World = OBF2_SunMapWorld(Out.Pos);
#endif

	Out.Fog		= calcFog(OBF2_FogWay(Out.Pos));
	Out.Tex0	= tex0 * TexUnpack;
#ifndef BASEDIFFUSEONLY
	Out.Tex1	= tex1 * TexUnpack;
#endif

  	normal = normal * NormalUnpack.x + NormalUnpack.y;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Clip = Out.Pos;
	Out.OBF2Side = mul(normal, (float3x3)World);
#endif

	//scalar LdotN	= saturate( (dot(normal, -Lights[0].dir ) + 0.6 ) / 1.4 );
	scalar LdotN	= saturate( dot(normal, -Lights[0].dir ));
#if OBF2_REALISM && OBF2_SM5
	float2 obf2Crown = OBF2_Crown(inPos.xyz, -normalize(Lights[0].dir));      // shade of the crown, 1 with the switch realLight off
	#if OBF2_SHARP_SUN
		obf2Crown.x = lerp(obf2Crown.x, 1.0, OBF2_SunMapCovers(Out.OBF2World));      // where the sun map knows the leaves over the trunk, their shade is in it already
	#endif
	LdotN *= obf2Crown.x;
	float obf2Place = OBF2_TreePlace(OverGrowthAmbient);
	Out.OBF2Foot = obf2Place;
	#if OBF2_SHARP_SUN
		float obf2Sun = 1.0;                                         // the shade at the foot goes to the pixel shader (OBF2_SunMapPlantFoot)
	#else
		float obf2Sun = obf2Place;
	#endif
	obf2Crown.y *= OBF2_TRUNK_SKY;
	OBF2_TrunkGround();
	#if _HASSHADOW_
		Out.OBF2Sky = obf2Crown.y;
	#endif
#endif
	Out.Color.rgb = Lights[0].color * LdotN;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Color.rgb *= OBF2_CloudShadeClip(Out.Pos);   // cloud shadows: sun part only, the ambient comes after this
#endif
	Out.Color.a = Transparency;

#if _HASSHADOW_
	Out.TexShadow = calcShadowProjection(vec4(inPos.xyz, 1));
#else
	Out.Color.rgb += OverGrowthAmbient * 1 / CEXP(1);
	#if OBF2_REALISM && OBF2_SM5
		Out.OBF2Shade = 0.5 * OBF2_RealLight(OverGrowthAmbient.rgb, 0.0, obf2Crown.y * obf2Place, CEXP(Lights[0].color.rgb) * OBF2RealLight[1].w / (obf2Place * obf2Place) + OverGrowthAmbient.rgb / obf2Place) / CEXP(1);
		// Switch realLight. The trunk has no light map: the sky is what the crown leaves.
		Out.Color.rgb = OBF2_RealLight(CEXP(Out.Color.rgb), LdotN * obf2Sun * obf2Sun * OBF2_CloudShadeClip(Out.Pos), obf2Crown.y * obf2Sun, CEXP(Lights[0].color.rgb) * OBF2RealLight[1].w / (obf2Place * obf2Place) + OverGrowthAmbient.rgb / obf2Place) / CEXP(1);
	#elif OBF2_SHARP_SUN
		Out.OBF2Shade = 0.5 * OverGrowthAmbient.rgb / CEXP(1);
	#endif
#endif

	Out.Color = Out.Color * 0.5;

	return Out;
}

vec4 basicPixelShader(VS_OUTPUT VsOut) : COLOR
{
#if OBF2_SHARP_SUN
	#if OBF2_REALISM && OBF2_SM5
	float obf2Open = OBF2_SunMapPlantFoot(VsOut.OBF2World, OBF2_TRUNK_THICK, float2(VsOut.OBF2Foot * VsOut.OBF2Foot, OBF2_TRUNK_THICK));
	#else
	float obf2Open = OBF2_SunMapPlant(VsOut.OBF2World, OBF2_TRUNK_THICK);      // shade of houses and of the leaves over it, 1 with the switch sunMap off
	#endif
	#if !_HASSHADOW_
		obf2Open *= OBF2_ThingPlantIn(obf2Open, 1.0, VsOut.OBF2World);                          // switch thingShadows: soldiers and vehicles
		VsOut.Color.rgb = lerp(VsOut.OBF2Shade, VsOut.Color.rgb, obf2Open);
	#endif
#else
	const float obf2Open = 1.0;
#endif
	vec3 vertexColor = CEXP(VsOut.Color);
#ifdef BASEDIFFUSEONLY
	vec4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0);
#else
	vec4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0) * tex2D(DetailMapSampler, VsOut.Tex1);
#endif

#if _HASSHADOW_
#if OBF2_SHARP_SUN
	vertexColor.rgb *= OBF2_ThingPlantIn(obf2Open, getShadowFactor(ShadowMapSampler, VsOut.TexShadow, 1, PSVERSION).x, VsOut.OBF2World) * obf2Open;      // switch thingShadows
#else
	vertexColor.rgb *= getShadowFactor(ShadowMapSampler, VsOut.TexShadow, 1, PSVERSION) * obf2Open;
#endif
	#if OBF2_REALISM && OBF2_SM5
		vec3 obf2SunFull = CEXP(Lights[0].color.rgb);
		scalar obf2SunPart = 2 * obf2Lum(vertexColor.rgb) / max(obf2Lum(obf2SunFull), 0.004);
	#endif
	vertexColor.rgb += OverGrowthAmbient/2;
	#if OBF2_REALISM && OBF2_SM5
		OBF2_TrunkGround();
		scalar obf2Place = OBF2_TreePlace(OverGrowthAmbient);
		#if OBF2_SHARP_SUN
			scalar obf2Sun = 1.0, obf2Sky = lerp(obf2Place, 1.0, obf2Open);
		#else
			scalar obf2Sun = obf2Place, obf2Sky = obf2Place;
		#endif
		vertexColor.rgb = 0.5 * OBF2_RealLight(vertexColor.rgb * 2, obf2SunPart * obf2Sun * obf2Sun, VsOut.OBF2Sky * obf2Sky, obf2SunFull * OBF2RealLight[1].w / (obf2Place * obf2Place) + OverGrowthAmbient.rgb / obf2Place);      // switch realLight
	#endif
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
#if OBF2_TIER >= 2026
	vertexColor.rgb *= OBF2_NightAmbient(VsOut.OBF2Clip.w);
#endif
	vertexColor.rgb += OBF2_TrunkLamps(VsOut.OBF2Side, VsOut.OBF2Clip);
#endif
	//tl: use compressed color register to avoid this being compiled as a 2.0 shader.
	vec4 outCol = vec4(vertexColor.rgb * diffuseMap * 4, VsOut.Color.a * 2);
#if OBF2_REALISM && OBF2_SM5
	[branch] if (Transparency.x < 1.0 && OBF2_IsNight()) outCol.rgb = OBF2_AirOver(outCol.rgb, OBF2_LateLampAir(VsOut.OBF2Clip, OBF2_FogWay(VsOut.OBF2Clip)));
#endif
	return outCol;
};

string GlobalParameters[] =
{
#if _HASSHADOW_
	"ShadowMap",
#endif
	"FogRange",
	"FogColor"
};

string TemplateParameters[] = 
{
	"PosUnpack",
	"NormalUnpack",
	"TexUnpack",
#if OBF2_TIER >= 2015 && OBF2_SM5
	"ObjRadius",
#endif
#if OBF2_REALISM && OBF2_SM5 && OBF2_TIER >= 2020
	"OBF2CrownCentre",
	"OBF2CrownSize",
#endif
	"DiffuseMap"
#ifndef BASEDIFFUSEONLY
	,"DetailMap"
#endif
};

string InstanceParameters[] =
{
#if _HASSHADOW_
	"ShadowProjMat",
	"ShadowTrapMat",
#endif
	"WorldViewProjection",
#if OBF2_TIER >= 2015 && OBF2_SM5
	"World",
#endif
	"Transparency",
	"Lights",
	"OverGrowthAmbient"
};

technique defaultTechnique
{
	pass P0
	{
		vertexShader		= compile VSMODEL basicVertexShader();
#if 1
		TextureTransFormFlags[2] = PROJECTED;
		pixelShader			= compile PSMODEL basicPixelShader();
#else
		Sampler[0] = (DiffuseMapSampler);
		Sampler[1] = (DetailMapSampler);
		pixelShader	= asm 
		{
				ps_1_3
                def c0, 4, 4, 4, 2
                tex t0
                tex t1
                mul_x2 r0.xyz, t0, t1
                add r1.xyz, v0, v0
                mul_x2 r0.xyz, r0, r1
              + mov_x2 r0.w, v0.w
                //mul r0, r0, c0
         };
#endif

#ifdef ENABLE_WIREFRAME
		FillMode			= WireFrame;
#endif
		AlphaTestEnable = < AlphaTest >;
		AlphaRef		= 127; // temporary hack by johan because "m_shaderSettings.m_alphaTestRef = 127" somehow doesn't work
		fogenable		= true;
	}
}
