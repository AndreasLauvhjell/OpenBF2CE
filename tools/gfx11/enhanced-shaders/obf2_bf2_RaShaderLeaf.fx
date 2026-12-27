// bf2ce-enhanced override of the retail 1.50 (bf2) RaShaderLeaf.fx, for all leaf variants (LeafOG, LeafPointLight, LeafShadowed ... include this file by the stock name and get
// it through the redirect in Code/BF2/Geom/EnhancedShaderRedirect.cpp). Changes: (1) sunlight through the leaves, tier 2015+, weaker with the distance; (2) with OVERGROWTH && _HASSHADOW_ the ambient that the vertex shader scaled by the baked shadow
// is passed to the pixel shader (TEXCOORD2) instead of the unscaled uniform. Everything else, and every other user of this file, is unchanged.

// Speed to always add to wind, decrease for less movement
#define WIND_ADD 5

#define LEAF_MOVEMENT 1024

#ifndef _HASSHADOW_
#define _HASSHADOW_ 0
#endif

#include "shaders/dataTypes.fx"
#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderLeaf = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
// Switch sunMap: shade of houses, walls and other trees on the leaves, pixel by pixel. For distant trees too, so a tree does not get brighter where the game changes to the simple one.
#if OBF2_SHARP_SUN && !defined(_POINTLIGHT_)
#define OBF2_SUNMAP_LEAF 1
#else
#define OBF2_SUNMAP_LEAF 0
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#if OBF2_REALISM || OBF2_SUNMAP_LEAF
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_Crown.hlsli"
#if OBF2_SUNMAP_LEAF
#include "shaders/OpenBF2_SunMap.hlsli"
#endif
#endif
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#include "shaders/OpenBF2_Wind.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#define OBF2_LEAVES 1
#include "shaders/OpenBF2_PlantLight.hlsli"      // switch manyLights: lamps, fires and explosions
#endif
#if OBF2_REALISM && OBF2_SM5 && !defined(OVERGROWTH) && !defined(_POINTLIGHT_)
#define OBF2_LEAF_LATE 1          // night: a tree that fades in is drawn after the lit air (OpenBF2_LateLamps.hlsli)
#include "shaders/OpenBF2_FogLight.hlsli"
float4 OBF2FogLight[4];
#include "shaders/OpenBF2_LateLamps.hlsli"
#endif
// Also for distant trees (OVERGROWTH): OverGrowthCell's draw sets ObjectSpaceCamPos = camera - middle of the cell, in metres, and PosUnpack = metres per packed unit
// (submitCellStream in Geom/Overgrowth/OverGrowthCellRender.cpp). The vertices themselves stay packed there, so the view vector unpacks them.
#if OBF2_TIER >= 2015 && OBF2_SM5 && !defined(_POINTLIGHT_)
#define OBF2_LEAF_TRANSLUCENT 1
vec4 ObjectSpaceCamPos;   // object space camera position (bound like the Ra static meshes; listed in InstanceParameters below)
#endif
 
// Light level. The engine sets PSMODEL and PSVERSION as a pair: (ps_1_x, 13/14) gets the halved "Lights_1X" and CEXP(x) = 2x; (ps_2_x, 20+) gets the full "Lights" and CEXP(x) = x. Both give
// texture * (sun + ambient). RaShaderLeafShadowed.fx and RaShaderLeafOGShadowed.fx set PSVERSION 20 themselves, so the profile must follow; else the sun is halved with nothing to make up for it.
#if OBF2_SM5 && _HASSHADOW_ && defined(PSVERSION)
#if PSVERSION >= 20
#undef PSMODEL
#define PSMODEL ps_2_0
#endif
#endif

//vec3	TreeSkyColor;
vec4 	OverGrowthAmbient;
Light	Lights[1];
vec4	PosUnpack;
vec2	NormalUnpack;
scalar	TexUnpack;
scalar	ObjRadius = 2;
#if OBF2_TIER >= 2015 && OBF2_SM5
#define OBF2_LEAF_SIZE 2.0          // the original file never asks for ObjRadius (it is in no list below), so its movement always used this start value. Our wind reads the real one
#else
#define OBF2_LEAF_SIZE ObjRadius
#endif

// If we are not rendering the far away trees we don't need/want 2_0 shaders
#ifndef OVERGROWTH
	#define _FORCE_1_4_SHADERS_ 1
#endif

struct VS_OUTPUT
{
	vec4 Pos	: POSITION0;
	vec2 Tex0	: TEXCOORD0;
#if _HASSHADOW_
	vec4 TexShadow	: TEXCOORD1;
#endif
#if _HASSHADOW_ && defined(OVERGROWTH)
	vec4 BakedAmbient : TEXCOORD2;   // [bf2ce-enhanced] the vertex shader scales the ambient by the baked shadow (inPos.w); the pixel path must too
#endif
	vec4 Color  : COLOR0;
	scalar Fog	: FOG;
#if OBF2_REALISM && OBF2_SM5 && _HASSHADOW_ && !defined(_POINTLIGHT_)
	float2 OBF2Crown : TEXCOORD4;   // sky that is left inside the crown, direction of the leaf (OpenBF2_Crown.hlsli)
#endif
#if OBF2_LEAF_TRANSLUCENT
	float3 ViewObj : TEXCOORD3;   // [bf2ce-enhanced 2015+] object space vector camera -> vertex (sun is also in object space: Lights[0].dir)
#endif
#if OBF2_SUNMAP_LEAF
	float3 OBF2World : TEXCOORD5;    // place in the world (OpenBF2_SunMap.hlsli)
#if !_HASSHADOW_
	float3 OBF2Shade : TEXCOORD6;    // as Color, but without the sun
#endif
#if OBF2_REALISM
	float2 OBF2Foot : TEXCOORD9;     // share of the sun at the foot of the tree, metres of its own crown before this leaf (OBF2_SunMapPlantFoot)
#endif
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && !defined(_POINTLIGHT_)
	float4 OBF2Clip : TEXCOORD7;     // place in the picture (OpenBF2_PlantLight.hlsli)
	float3 OBF2Side : TEXCOORD8;     // normal in the world
#endif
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
#ifdef OVERGROWTH	//tl: TODO - Compress overgrowth patches as well.
 	"Position",
 	"Normal",
	"TBase2D"
#else
 	"PositionPacked",
 	"NormalPacked8",
	"TBasePacked2D"
#endif
};

VS_OUTPUT basicVertexShader
(
	vec4 inPos: POSITION0,
#if OBF2_TIER >= 2020 && OBF2_SM5 && defined(OVERGROWTH)
	vec4 normalLift: NORMAL,     // w = how far this point bends in the wind (OBF2_WindFar)
#else
	vec3 normal: NORMAL,
#endif
	vec2 tex0	: TEXCOORD0
)
{
	VS_OUTPUT Out = (VS_OUTPUT)0;
#if OBF2_TIER >= 2020 && OBF2_SM5 && defined(OVERGROWTH)
	vec3 normal = normalLift.xyz;
	if (OBF2WindParams.x > 0.0)
		inPos.xyz += OBF2_WindFar(normalLift.w, inPos.xyz, World);
#endif

#ifndef OVERGROWTH
	inPos *= PosUnpack;
	WindSpeed += WIND_ADD;
#if OBF2_TIER >= 2015 && OBF2_SM5
	if (OBF2WindParams.x > 0.0)
		inPos.xyz += OBF2_WindTree(inPos.y, ObjRadius, World) + OBF2_WindLeaf(inPos.xyz, World);   // the same bend as the trunk, so leaves stay on their branches
	else
#endif
	inPos.xyz +=  sin((GlobalTime / (OBF2_LEAF_SIZE + inPos.y)) * WindSpeed) * (OBF2_LEAF_SIZE + inPos.y) * (OBF2_LEAF_SIZE + inPos.y) / LEAF_MOVEMENT;// *  WindSpeed / 16384;//clamp(abs(inPos.z * inPos.x), 0, WindSpeed);
#endif
	Out.Pos		= mul(vec4(inPos.xyz, 1), WorldViewProjection);
#if OBF2_LEAF_TRANSLUCENT
#ifdef OVERGROWTH
	Out.ViewObj = inPos.xyz * PosUnpack.xyz - ObjectSpaceCamPos.xyz;
#else
	Out.ViewObj = inPos.xyz - ObjectSpaceCamPos.xyz;
#endif
#endif

#if OBF2_SUNMAP_LEAF
	Out.OBF2World = OBF2_SunMapWorld(Out.Pos);
#endif

	Out.Fog		= calcFog(OBF2_FogWay(Out.Pos));
	Out.Tex0	= tex0;

#ifdef OVERGROWTH
	Out.Tex0 /= 32767.0f;
 	normal = normal * 2.0f - 1.0f;
#else
  	normal = normal * NormalUnpack.x + NormalUnpack.y;
	Out.Tex0 *= TexUnpack;
#endif	
	
#if OBF2_TIER >= 2020 && OBF2_SM5 && !defined(_POINTLIGHT_)
	Out.OBF2Clip = Out.Pos;
	#ifdef OVERGROWTH
	Out.OBF2Side = normal;                                       // the cells of distant trees do not turn
	#else
	Out.OBF2Side = mul(normal, (float3x3)World);
	#endif
#endif

#ifdef _POINTLIGHT_
	vec3 lightVec = vec3(Lights[0].pos.xyz - inPos);
	float LdotN	= 1;//saturate( (dot(normal, -normalize(lightVec))));
#else
	scalar LdotN	= saturate( (dot(normal, -Lights[0].dir ) + 0.6 ) / 1.4 );
#endif

#if OBF2_REALISM && OBF2_SM5 && !defined(_POINTLIGHT_)
	// Switch realLight: shade inside the crown. With the switch off all of it is 1.
	vec3 obf2ToSun = -normalize(Lights[0].dir);
	#ifdef OVERGROWTH
		float3 obf2Far = OBF2_CrownFar(inPos.w);
		float obf2Baked = obf2Far.x;
		float2 obf2Crown = obf2Far.yz;
		inPos.w = obf2Baked * 32767;
		float obf2HasCrown = obf2CrownStrength() * OBF2RealLight[4].z;
	#else
		float obf2Baked = OBF2_TreePlace(OverGrowthAmbient);
		float2 obf2Crown = OBF2_Crown(inPos.xyz, obf2ToSun);
		float obf2HasCrown = OBF2CrownSize.w > 0.0 ? obf2CrownStrength() : 0.0;
	#endif
	#if OBF2_SUNMAP_LEAF
		// The shade at the foot of the tree goes to the pixel shader: the light here is that of a tree in the sun.
		bool obf2OwnSun = OBF2RealLight[0].w > 0.0;
		float obf2Sun = obf2OwnSun ? 1.0 : obf2Baked;
		#ifdef OVERGROWTH
			Out.OBF2Foot = float2(obf2OwnSun ? obf2Baked * obf2Baked : 1.0, OBF2_CrownEnd(obf2Far.y));
		#else
			Out.OBF2Foot = float2(obf2OwnSun ? obf2Baked * obf2Baked : 1.0, OBF2_CrownEnd(inPos.xyz, obf2ToSun));
		#endif
	#else
		float obf2Sun = obf2Baked;
	#endif
	LdotN = OBF2_CrownLeaf(LdotN, dot(normal, obf2ToSun), obf2HasCrown) * obf2Crown.x;
#if _HASSHADOW_
	Out.OBF2Crown = float2(obf2Crown.y, obf2HasCrown > 0.0 ? normal.y : 1.0);
#else
	// Light of the original game on open ground, and the parts of sun and sky at this leaf.
	vec3 obf2Open = CEXP(Lights[0].color.rgb) * saturate((OBF2RealLight[1].w + 0.6) / 1.4) + OverGrowthAmbient.rgb;
	#ifndef OVERGROWTH
		obf2Open = CEXP(Lights[0].color.rgb) * saturate((OBF2RealLight[1].w + 0.6) / 1.4) / (obf2Baked * obf2Baked) + OverGrowthAmbient.rgb / obf2Baked;
	#endif
	float obf2SunPart = LdotN * obf2Sun * obf2Sun * OBF2_CloudShadeClip(Out.Pos);
	OBF2_CrownGround(normal.y, obf2Baked, obf2HasCrown);
#endif
#endif

#ifdef OVERGROWTH
	#if OBF2_REALISM && OBF2_SM5 && !defined(_POINTLIGHT_)
	Out.Color.rgb = Lights[0].color * LdotN * obf2Sun * obf2Sun;
	#else
	Out.Color.rgb = Lights[0].color * (inPos.w / 32767) * LdotN* (inPos.w / 32767) ;
	#endif
	OverGrowthAmbient *= (inPos.w / 32767);
#else	
	Out.Color.rgb = Lights[0].color * LdotN;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && !defined(_POINTLIGHT_)
	Out.Color.rgb *= OBF2_CloudShadeClip(Out.Pos);   // cloud shadows: sun part only, the ambient comes below
#endif

#if _HASSHADOW_
	Out.TexShadow = calcShadowProjection(vec4(inPos.xyz, 1));
#if defined(OVERGROWTH)
	Out.BakedAmbient = OverGrowthAmbient;
#endif
#elif !defined(_POINTLIGHT_)
	Out.Color.rgb += OverGrowthAmbient * 1 / CEXP(1);
	#if OBF2_SUNMAP_LEAF
		#if OBF2_REALISM
		Out.OBF2Shade = 0.5 * OBF2_RealLight(OverGrowthAmbient.rgb, 0.0, obf2Baked * obf2Crown.y, obf2Open) / CEXP(1);
		#else
		Out.OBF2Shade = 0.5 * OverGrowthAmbient.rgb / CEXP(1);
		#endif
	#endif
	#if OBF2_REALISM && OBF2_SM5
		Out.Color.rgb = OBF2_RealLight(CEXP(Out.Color.rgb), obf2SunPart, obf2Sun * obf2Crown.y, obf2Open) / CEXP(1);
	#endif
#endif

#ifdef _POINTLIGHT_
	Out.Color.rgb *= 1 - saturate(dot(lightVec, lightVec) * Lights[0].attenuation);
	Out.Color.rgb *= calcFog(OBF2_FogWay(Out.Pos));
#if OBF2_TIER >= 2020 && OBF2_SM5
	if (OBF2_ManyLightsOn()) Out.Color.rgb = 0;                  // the main pass has this light already
#endif
#endif
	Out.Color.a = Transparency;
	Out.Color = Out.Color * 0.5;

	return Out;
}

#if _HASSHADOW_
// Share of the sun that soldiers and vehicles leave.
float obf2LeafMoving(VS_OUTPUT VsOut, float open)
{
	float moving = getShadowFactor(ShadowMapSampler, VsOut.TexShadow, 1, 20).x;
#if OBF2_SUNMAP_LEAF
	moving = OBF2_ThingPlantIn(open, moving, VsOut.OBF2World);       // switch thingShadows
#endif
	return moving;
}
#endif

vec4 basicPixelShader(VS_OUTPUT VsOut) : COLOR
{
	vec4 diffuseMap = tex2D(DiffuseMapSampler, VsOut.Tex0);
#if OBF2_TIER >= 2015 && OBF2_SM5
	{	// The alpha test comes after the shader. Much of a card of leaves is empty, so that part ends here, before the reads for light and shadow. The alpha is that of the last lines. Only what is quite empty
		// goes: for trees that fade away the engine draws everything above 0.
		float obf2Alpha = diffuseMap.a * VsOut.Color.a * 4;
	#if defined(OVERGROWTH) && HASALPHA2MASK
		obf2Alpha *= 2 * diffuseMap.a;
	#endif
		clip(obf2Alpha - 0.5 / 255.0);
	}
#endif
#if OBF2_SUNMAP_LEAF
	#if OBF2_REALISM
	float obf2Open = OBF2_SunMapPlantFoot(VsOut.OBF2World, OBF2_CrownDepth(), VsOut.OBF2Foot);
	#else
	float obf2Open = OBF2_SunMapPlant(VsOut.OBF2World, OBF2_CrownDepth());       // 1 with the switch sunMap off
	#endif
	#if !_HASSHADOW_
		obf2Open *= OBF2_ThingPlantIn(obf2Open, 1.0, VsOut.OBF2World);              // switch thingShadows: soldiers and vehicles
		VsOut.Color.rgb = lerp(VsOut.OBF2Shade, VsOut.Color.rgb, obf2Open);
	#endif
#else
	const float obf2Open = 1.0;
#endif
	vec4 vertexColor = vec4(CEXP(VsOut.Color.rgb), VsOut.Color.a*2);

	// texture * (sun + ambient), as the stock asm "mul_x4" in Direct3D 9 (see "Light level" above). No brightness factor belongs here.
	// The same for LeafOG, whose asm was always ps_1_3 with the halved light: CEXP follows whatever pair the engine takes for this HLSL.

#if OBF2_REALISM && OBF2_SM5 && _HASSHADOW_ && !defined(_POINTLIGHT_)
	#define OBF2_LEAF_REAL 1
	// Switch realLight, leaves with a moving shadow: sun, sky and shadow come together here and not in the lines further down.
	bool obf2IsReal = OBF2RealLight[0].w > 0.0;
	#if defined(OVERGROWTH)
		vec3 obf2Sky = CEXP(VsOut.BakedAmbient.rgb);
	#else
		vec3 obf2Sky = CEXP(OverGrowthAmbient.rgb);
	#endif
	float obf2Sunlit = obf2LeafMoving(VsOut, obf2Open) * obf2Open;
	if (obf2IsReal)
	{
		vec3 obf2SunFull = CEXP(Lights[0].color.rgb);
		vec3 obf2SkyFull = CEXP(OverGrowthAmbient.rgb);
		float obf2SkyPart = obf2Lum(obf2Sky) / max(obf2Lum(obf2SkyFull), 0.004), obf2SunHere = 1.0;
	#ifndef OVERGROWTH
		float obf2Place = OBF2_TreePlace(OverGrowthAmbient);
		obf2SkyPart *= obf2Place;
		obf2SunHere = obf2Place * obf2Place;
		obf2SkyFull /= obf2Place;
	#endif
	#if OBF2_SUNMAP_LEAF
		const float obf2SunShare = 1.0;                           // the shade at the foot is in obf2Open
		float obf2SkyHere = lerp(obf2SkyPart, 1.0, obf2Open);
	#else
		float obf2SunShare = obf2SunHere, obf2SkyHere = obf2SkyPart;
	#endif
		OBF2_CrownGround(VsOut.OBF2Crown.y, obf2SkyPart, VsOut.OBF2Crown.y < 1.0 ? obf2CrownStrength() : 0.0);
		vertexColor.rgb = 0.5 * OBF2_RealLight(vertexColor.rgb * 2 * obf2Sunlit + obf2Sky, 2 * obf2Sunlit * obf2SunShare * obf2Lum(vertexColor.rgb) / max(obf2Lum(obf2SunFull), 0.004),
			obf2SkyHere * VsOut.OBF2Crown.x, obf2SunFull / obf2SunHere * saturate((OBF2RealLight[1].w + 0.6) / 1.4) + obf2SkyFull);
	}
	else obf2Sunlit = 1.0;
#endif
#if OBF2_LEAF_TRANSLUCENT
	{	// Sunlight through the leaves: seen towards the sun the foliage glows (T = 1 when the view ray points at the sun). OBF2_LEAF_CENTRE is the value of T that keeps the
		// stock brightness.
		// Weaker with the distance: a whole crown lets less light through than one twig. Near and distant trees use the same curve, so nothing changes where one takes over from the other.
		float obf2Dist = length(VsOut.ViewObj);
		float obf2Toward = dot(VsOut.ViewObj, -Lights[0].dir.xyz) / max(obf2Dist, 0.01);
		float obf2T = saturate(obf2Toward);
		obf2T *= obf2T; obf2T *= obf2T;
		float obf2Sun = OBF2_LEAF_SUN * lerp(1.0, OBF2_LEAF_SUN_FAR, saturate((obf2Dist - 30.0) / 70.0));
		float obf2Glow = obf2Sun * (obf2T - OBF2_LEAF_CENTRE);
#if OBF2_REALISM
		float obf2Through = obf2CrownStrength();                     // crownShade with realLight: the light of a traced crown in place of the free choice below
		if (obf2Through > 0.0)
		{
#if OBF2_LEAF_REAL
			obf2Through *= obf2Sunlit;                               // in the shade of a house only the sky is left
#else
			obf2Through *= obf2Open;
#endif
			vertexColor.rgb *= lerp(1.0, OBF2_CrownThrough(clamp(obf2Toward, -1.0, 1.0)), obf2Through);
		}
		else
#endif
		if (obf2Glow > 0.0)
		{
			obf2Glow *= obf2Open;                                    // a leaf in the shade of a house does not glow
			// The light that comes through has the colour of the leaf, and the leaf bends softly towards OBF2_LEAF_SUN_TOP: it glows green and never turns white (bamboo towards the
			// sun, Songhua Stalemate, 2026-12-23). It is never darker than without this light.
			vec3 obf2Ambient = 0.0;                                  // what the lines below add
#if _HASSHADOW_
#if defined(OVERGROWTH)
			obf2Ambient = CEXP(VsOut.BakedAmbient.rgb)/2;
#else
			obf2Ambient = CEXP(OverGrowthAmbient).rgb/2;
#endif
#endif
#if OBF2_LEAF_REAL
			if (obf2IsReal) obf2Ambient = 0.0;                       // it is in the light already
			if (obf2IsReal) obf2Glow *= obf2Sunlit;                  // no sun, no light through the leaf
#endif
			vec3 obf2Tint = diffuseMap.rgb / max(max(diffuseMap.r, max(diffuseMap.g, diffuseMap.b)), 0.01);
			vec3 obf2Light = vertexColor.rgb * (1.0 + obf2Glow * obf2Tint) + obf2Ambient;
			vec3 obf2Lit = diffuseMap.rgb * obf2Light * 2;
			float obf2Peak = max(obf2Lit.r, max(obf2Lit.g, obf2Lit.b)), obf2Room = OBF2_LEAF_SUN_TOP - OBF2_LEAF_SUN_KNEE;
			if (obf2Peak > OBF2_LEAF_SUN_KNEE)
				obf2Light *= (OBF2_LEAF_SUN_KNEE + obf2Room * (1.0 - exp((OBF2_LEAF_SUN_KNEE - obf2Peak) / obf2Room))) / obf2Peak;
			vertexColor.rgb = max(obf2Light - obf2Ambient, vertexColor.rgb);
		}
		else
			vertexColor.rgb *= max(1.0 + obf2Glow, 0.0);
	}
#endif

#if _HASSHADOW_
#if OBF2_LEAF_REAL
	if (!obf2IsReal)
#endif
	{
	vertexColor.rgb *= obf2LeafMoving(VsOut, obf2Open) * obf2Open;
#if defined(OVERGROWTH)
	// Only our RaShaderLeafOGShadowed.fx comes here (PSVERSION 20, full light): texture * (sun * shadow + ambient), the stock LeafOG result at shadow factor 1.
	vertexColor.rgb += CEXP(VsOut.BakedAmbient.rgb)/2;
#else
	vertexColor.rgb += CEXP(OverGrowthAmbient)/2;
#endif
	}
#endif

#if OBF2_REALISM && OBF2_SM5 && !defined(_POINTLIGHT_)
	if (OBF2RealLight[0].w > 0.0)
	{
		// Leaves are painted for the light of the original game of their level. In white light the golden palms of an evening were green (Kubra Dam, Sharqi Peninsula). Half of that hue comes back, the brightness stays.
		vec3 obf2Stock = max(CEXP(Lights[0].color.rgb) * 0.7 + CEXP(OverGrowthAmbient.rgb), 0.01), obf2Ours = max(vertexColor.rgb, 0.001);
		vec3 obf2Turn = pow(clamp(obf2Stock * obf2Lum(obf2Ours) / (obf2Ours * obf2Lum(obf2Stock)), 0.7, 1.4), OBF2_LEAF_HUE * OBF2RealLight[0].w);
		vertexColor.rgb *= obf2Turn * (obf2Lum(obf2Ours) / obf2Lum(obf2Ours * obf2Turn));
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && !defined(_POINTLIGHT_)
#if OBF2_TIER >= 2026
	vertexColor.rgb *= OBF2_NightAmbient(VsOut.OBF2Clip.w);
#endif
	vertexColor.rgb += OBF2_LeafLamps(VsOut.OBF2Side, VsOut.OBF2Clip);
#endif
	//tl: use compressed color register to avoid this being compiled as a 2.0 shader.
	vec4 outCol = diffuseMap * vertexColor * 2;
#if OBF2_LEAF_LATE
	[branch] if (Transparency.x < 1.0 && OBF2_IsNight()) outCol.rgb = OBF2_AirOver(outCol.rgb, OBF2_LateLampAir(VsOut.OBF2Clip, OBF2_FogWay(VsOut.OBF2Clip)));
#endif
	
#if defined(OVERGROWTH) && HASALPHA2MASK
	outCol.a *= 2 * diffuseMap.a;
#endif

	return outCol;
};

string GlobalParameters[] =
{
#if _HASSHADOW_
	"ShadowMap",
#endif
	"GlobalTime",
	"FogRange",
#ifndef _POINTLIGHT_
	"FogColor"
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
	"WindSpeed",
	"Lights",
#if OBF2_LEAF_TRANSLUCENT
	"ObjectSpaceCamPos",
#endif
#ifndef _POINTLIGHT_
	"OverGrowthAmbient"
#endif
};

string TemplateParameters[] = 
{
	"DiffuseMap",
	"PosUnpack",
	"NormalUnpack",
#if OBF2_TIER >= 2015 && OBF2_SM5
	"ObjRadius",
#endif
#if OBF2_SUNMAP_LEAF
	"OBF2CrownCentre",
	"OBF2CrownSize",
#endif
	"TexUnpack"
};

technique defaultTechnique
{
	pass P0
	{
		vertexShader		= compile VSMODEL basicVertexShader();
#if _HASSHADOW_
	#if !NVIDIA || defined(OVERGROWTH)   // [bf2ce-enhanced] the asm below adds the unscaled ambient, which is wrong for overgrowth
		pixelShader			= compile PSMODEL basicPixelShader();
	#else
		TextureTransformFlags[1] = PROJECTED;
		Sampler[0] = (DiffuseMapSampler);
		Sampler[1] = (ShadowMapSampler);
		PixelShaderConstantF[0] = (OverGrowthAmbient);
		pixelShader = asm
		{
			ps_1_3
			tex t0
			tex t1
			mul_x4 r0.xyz, v0, t1
			add r0.xyz, r0, c0
			mul r0.xyz, r0, t0
			+mul_x4 r0.w, v0.w, t0.w
		#if defined(OVERGROWTH) && HASALPHA2MASK
			mul_x2 r0.w, r0.w, t0.w
		#endif
		};
	#endif
#else
	#if OBF2_LEAF_TRANSLUCENT
			pixelShader			= compile PSMODEL basicPixelShader();   // [bf2ce-enhanced 2015+] same maths as the ps_1_3 asm below (x4 of colour * texture), plus the sun translucency
	#elif 0
			pixelShader			= compile PSMODEL basicPixelShader();
	#else
			Sampler[0] = (DiffuseMapSampler);
			pixelShader = asm
			{
				ps_1_3
				tex t0
#ifdef _POINTLIGHT_
				add r0.rgb, v0, v0
				+mov r0.a, v0.a
				mul_x4 r0, t0, r0
#else
				mul_x4 r0, t0, v0
#endif
			#if defined(OVERGROWTH) && HASALPHA2MASK
				mul_x2 r0.a, r0.a, t0.a
			#endif
			};
	#endif
#endif
#ifdef ENABLE_WIREFRAME
		FillMode			= WireFrame;
#endif

#if HASALPHA2MASK
		Alpha2Mask = 1;
#endif

		AlphaTestEnable		= true;

		AlphaRef			= 127;
		SrcBlend			= < srcBlend >;
		DestBlend			= < destBlend >;

#ifdef _POINTLIGHT_
		FogEnable			= false;
		AlphaBlendEnable	= true;
	SrcBlend			= one;
	DestBlend			= one;
#else
		AlphaBlendEnable	= false;
		FogEnable			= true;
#endif
		CullMode			= NONE;
	}
}
