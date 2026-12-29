// bf2ce-enhanced override of retail 1.50 (bf2) RaShaderSM.fx: only the per-pixel specular lobe changed (2020+, SM5).
//
// -- New, better, "cleaner" skinning code.
//

#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_SM5
#include "shaders/OpenBF2_Tangent.hlsli"   // parts of a model without a tangent
#endif
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderSM = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
// GGX (Trowbridge-Reitz) lobe with the same peak (1.0 at nh = 1) as a Blinn-Phong lobe of exponent `power`: alpha^2 = 2 / (power + 2). Only the tail
// changes (longer, softer). [CHOSEN]
// more = what a pixel adds to alpha^2 (switch specularAA): wider, and weaker by as much
#include "shaders/OpenBF2_SpecularAA.hlsli"
scalar obf2Ggx(scalar nh, scalar power, scalar more)
{
	scalar old = 2.0 / (power + 2.0), a2 = min(old + more, 1.0);
	scalar d = nh * nh * (a2 - 1.0) + 1.0;
	return old * a2 / (d * d);
}
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#if OBF2_TIER >= 2026
// Flags (obf2LampThrough): the shadow is asked for as if the cloth looked straight at the lamp, else the shadow of a lamp calls it the back of a wall and gives nothing, or a dark line where it turns away. And 0.2 m nearer to the lamp:
// the cloth moves and is one layer thin, so it would lie in its own shadow, triangle by triangle.
// OBF2_LAMP_CLOTH: and only things that stand still throw a shadow on it, see obf2LampOnlyStill.
#define OBF2_LAMP_CLOTH 1
#define OBF2_LAMP_OPEN(id, place, normal, dir) OBF2_LampShadow(id, place + dir * (obf2LampThrough > 0.0 ? 0.2 : 0.0), obf2LampThrough > 0.0 ? dir : normal)
#endif
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#endif
#if OBF2_REALISM && OBF2_SM5
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#endif
#if OBF2_SHARP_SUN && OBF2_SM5
#include "shaders/OpenBF2_ThingShade.hlsli"
#include "shaders/OpenBF2_NightSide.hlsli"
#include "shaders/OpenBF2_MoonLight.hlsli"
#include "shaders/OpenBF2_SoftShadow.hlsli"
#endif
#define OBF2_SOLDIERRELIEF (_HASNORMALMAP_ && !_POINTLIGHT_)     // pouches, straps and seams of the kits with depth (switch parallax)
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_SOLDIERRELIEF
#undef OBF2_PARALLAX_ROAD_HIGHEST
#define OBF2_PARALLAX_ROAD_HIGHEST 0.01      // metres: greatest height on a soldier, also where the table says more
#include "shaders/OpenBF2_Parallax.hlsli"
#endif
#include "shaders/RaShaderSMCommon.fx"

// Debug data
//#define _HASNORMALMAP_ 0
//#define _OBJSPACENORMALMAP_ 1
//#define _HASENVMAP_ 0

//#define _USEHEMIMAP_ 1
//#define _HASSHADOW_ 0

//#define _POINTLIGHT_ 0

// Dep.checks, etc
#if _POINTLIGHT_
	#define _HASENVMAP_ 0
	#define _USEHEMIMAP_ 0
	#define _HASSHADOW_ 0
#endif

//tl: Make this _not_ compile for ps1.3 && ATI because 1.4 is way more efficient in this case.
//    Do, however keep it compiling as ps1.3 for NVIDIA (because it's slower on NV3X in this shader :-|)
//    (yes, this _is_ ugly! kill me! No, really!)
#if PSVERSION == 13 && ATI
	FOOBAR
#endif

//tl: TEMP - REMOVEME! Force shadowed techniques on NVIDIA to 2.x shaders (in wait of feedback on HLSL tex2dproj bug)
#if NVIDIA && _HASSHADOW_ && PSVERSION < 20
	FOOBAR
#endif

//tl: Only allow 4 samples if model is 2.a/2.b
#if PSVERSION == 20
	#define NUMOCCLUSIONSAMPLES 1
#else
	#define NUMOCCLUSIONSAMPLES 4
#endif

// Only apply per-pixel hemi for rapath 0
#if _USEHEMIMAP_ && RAPATH == 0
	#define _USEPERPIXELHEMIMAP_ 1
#else
	#define _USEPERPIXELHEMIMAP_ 0
#endif
#define _USEPERPIXELNORMALIZE_ 1
#define _USERENORMALIZEDTEXTURES_ 1

// Always 2 for now, test with 1!
#define NUMBONES 2

struct SMVariableVSInput
{
	vec4	Pos 			: POSITION;    
	vec3	Normal 			: NORMAL;
	scalar	BlendWeights		: BLENDWEIGHT;
	vec4	BlendIndices 		: BLENDINDICES;    
	vec2	TexCoord0		: TEXCOORD0;
    	vec3	Tan			: TANGENT;
};

struct SMVariableVSOutput
{
	vec4	Pos					: POSITION;
	vec4	DiffuseAndHemiLerp	: COLOR0;
	vec3	Specular			: COLOR1;
	vec2	Tex0				: TEXCOORD0;
	vec3	GroundUVOrWPos		: TEXCOORD1;
#if _HASNORMALMAP_
	vec3	LightVec			: TEXCOORD2;
	#if _HASSHADOW_ || _HASSHADOWOCCLUSION_
		vec4	ShadowMat		: TEXCOORD4;
	#endif
#elif _HASSHADOW_ || _HASSHADOWOCCLUSION_
	vec4	ShadowMat			: TEXCOORD2;
#endif
	vec4	HalfVecAndOccShadow	: TEXCOORD3;
	scalar	Fog					: FOG;
#if OBF2_TIER >= 2015 && OBF2_SM5
	float4	OBF2Clip			: TEXCOORD12;   // many lights: clip position (no vertex input changed)
#endif

#if _USEPERPIXELHEMIMAP_
	// Used only for per-pixel hemi
	vec3	TexToWorld0			: TEXCOORD5;
	vec3	TexToWorld1			: TEXCOORD6;
	vec3	TexToWorld2			: TEXCOORD7;
#endif
};

scalar getBlendWeight(SMVariableVSInput input, uniform int bone)
{
	if(bone == 0)
		return input.BlendWeights;
	else
		return 1.0 - input.BlendWeights;
}

mat4x3 getBoneMatrix(SMVariableVSInput input, uniform int bone)
{
	// Compensate for lack of UBYTE4 on Geforce3
	int4 IndexVector = D3DCOLORtoUBYTE4(input.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;	
	return MatBones[IndexArray[bone]];
}

float getBinormalFlipping(SMVariableVSInput input)
{
	int4 IndexVector = D3DCOLORtoUBYTE4(input.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;	
	return 1.f + IndexArray[2] * -2.f;
}

mat3x3 getTangentBasis(SMVariableVSInput input)
{
	float flip = getBinormalFlipping(input);
#if OBF2_SM5
	input.Tan = OBF2_TangentOf(input.Tan, input.Normal);
#endif
	vec3 binormal = normalize(cross(input.Tan, input.Normal)) * flip;
	return mat3x3(input.Tan, binormal, input.Normal);
}

vec3 skinPos(SMVariableVSInput input, vec4 Vec, uniform int numBones = NUMBONES)
{
	vec3 skinnedPos = mul(Vec, getBoneMatrix(input, 0));
	if(numBones > 1)
	{
		skinnedPos *= getBlendWeight(input, 0);
		skinnedPos += mul(Vec, getBoneMatrix(input, 1)) * getBlendWeight(input, 1);
	}
	return skinnedPos;
}

vec3 skinVec(SMVariableVSInput input, vec3 Vec, uniform int numBones = NUMBONES)
{
	vec3 skinnedVec = mul(Vec, getBoneMatrix(input, 0));
	if(numBones > 1)
	{
		skinnedVec *= getBlendWeight(input, 0);
		skinnedVec += mul(Vec, getBoneMatrix(input, 1)) * getBlendWeight(input, 1);
	}
	return skinnedVec;
}

vec3 skinVecToObj(SMVariableVSInput input, vec3 Vec, uniform int numBones = NUMBONES)
{
	vec3 skinnedVec = mul(Vec, transpose(getBoneMatrix(input, 0)));
	if(numBones > 1)
	{
		skinnedVec *= getBlendWeight(input, 0);
		skinnedVec += mul(Vec, transpose(getBoneMatrix(input, 1))) * getBlendWeight(input, 1);
	}

	return skinnedVec;
}

vec3 skinVecToTan(SMVariableVSInput input, vec3 Vec, uniform int numBones = NUMBONES)
{
	mat3x3 tanBasis = getTangentBasis(input);

	mat3x3 toTangent0 = transpose(mul(tanBasis, getBoneMatrix(input, 0)));
	vec3 skinnedVec = mul(Vec, toTangent0);
	
	if(numBones > 1)
	{
		skinnedVec *= getBlendWeight(input, 0);
		mat3x3 toTangent1 = transpose(mul(tanBasis, getBoneMatrix(input, 1)));
		skinnedVec += mul(Vec, toTangent1) * getBlendWeight(input, 1);
	}

	return skinnedVec;
}

vec4 skinPosition(SMVariableVSInput input)
{
	return vec4(skinPos(input, input.Pos), 1);
}

vec3 skinNormal(SMVariableVSInput input, uniform int numBones = NUMBONES)
{
	vec3 skinnedNormal = skinVec(input, input.Normal);
	if(numBones > 1)
	{
		// Re-normalize skinned normal
		skinnedNormal = normalize(skinnedNormal);
	}
	return skinnedNormal;
}

vec4 getWorldPos(SMVariableVSInput input)
{
	return mul(skinPosition(input), World);
}

vec3 getWorldNormal(SMVariableVSInput input)
{
	return mul(skinNormal(input), World);
}

vec4 calcGroundUVAndLerp(vec3 wPos, vec3 wNormal)
{
	// HemiMapConstants: offset x/y heightmapsize z / hemilerpbias w

	vec4 GroundUVAndLerp = 0;
	GroundUVAndLerp.xy	= ((wPos + (HemiMapConstants.z/2) + wNormal).xz - HemiMapConstants.xy) / HemiMapConstants.z;
	GroundUVAndLerp.y	= 1 - GroundUVAndLerp.y;
	
	// localHeight scale, 1 for top and 0 for bottom
	scalar localHeight = (wPos.y - (World[3][1] - 0.5)) * 0.5/*InvHemiHeightScale*/;
	
	scalar offset		= (localHeight * 2 - 1) + HeightOverTerrain;
	offset				= clamp(offset, -2 * (1 - HeightOverTerrain), 0.8); // For TL: seems like taking this like away doesn't change much, take it out?
	GroundUVAndLerp.z	= clamp((wNormal.y + offset) * 0.5 + 0.5, 0, 0.9);
	
	return GroundUVAndLerp;
}

vec3 skinLightVec(SMVariableVSInput input, vec3 lVec)
{
#if _OBJSPACENORMALMAP_ || !_HASNORMALMAP_
	return skinVecToObj(input, lVec, 1);
#else
	return skinVecToTan(input, lVec, 1);
#endif
}

// NOTE: This returns un-normalized for point, because point needs to be attenuated.
vec3 getLightVec(SMVariableVSInput input)
{
#if _POINTLIGHT_
	return (Lights[0].pos - skinPosition(input).xyz);
#else
	return -Lights[0].dir;
#endif
}

SMVariableVSOutput vs(SMVariableVSInput input)
{
	SMVariableVSOutput Out = (SMVariableVSOutput)0;
	
	vec4 objSpacePosition = skinPosition(input);
	
	Out.Pos = mul(objSpacePosition, WorldViewProjection);
#if OBF2_TIER >= 2015 && OBF2_SM5
	Out.OBF2Clip = Out.Pos;
#endif
	Out.Tex0 = input.TexCoord0;
	
#if (_USEHEMIMAP_ && !_USEPERPIXELHEMIMAP_) || (_USEHEMIMAP_ && !_HASNORMALMAP_)
	Out.GroundUVOrWPos = calcGroundUVAndLerp(getWorldPos(input), getWorldNormal(input));
	Out.DiffuseAndHemiLerp.w = Out.GroundUVOrWPos.z;
#elif _USEPERPIXELHEMIMAP_
	#if _OBJSPACENORMALMAP_
		mat3x3 objToTexture0 = getBoneMatrix(input, 0);
	#else
		mat3x3 objToTexture0 = mul(getTangentBasis(input), getBoneMatrix(input, 0));
	#endif
	mat3x3 worldToTexture0 = mul(objToTexture0, World);
	worldToTexture0 = transpose(worldToTexture0);
	Out.TexToWorld0 = worldToTexture0[0];
	Out.TexToWorld1 = worldToTexture0[1];
	Out.TexToWorld2 = worldToTexture0[2];
	Out.GroundUVOrWPos = getWorldPos(input);
#endif

	vec3 objEyeVec = normalize(ObjectSpaceCamPos.xyz - objSpacePosition.xyz);
	vec3 lVec = skinLightVec(input, getLightVec(input));
	vec3 hVec = normalize(lVec) + normalize(skinLightVec(input, objEyeVec));
#if _HASNORMALMAP_
	Out.LightVec = lVec;
	#if !_POINTLIGHT_
		Out.LightVec = normalize(Out.LightVec);
		Out.Fog = calcFog(OBF2_FogWay(Out.Pos));
	#endif
	Out.HalfVecAndOccShadow.xyz = normalize(hVec);
#else
	vec4 lighting = lit(dot(normalize(lVec), input.Normal), dot(normalize(hVec), input.Normal), SpecularPower);
	Out.DiffuseAndHemiLerp.rgb = (lighting.y * Lights[0].color) * 0.5;
	#if (OBF2_REALISM || OBF2_TIER >= 2026) && OBF2_SM5 && !_POINTLIGHT_
		Out.HalfVecAndOccShadow.xyz = getWorldNormal(input);      // for cloth and for the lamps of a night, see the pixel shader
	#endif
	#if _POINTLIGHT_
		Out.Specular = (lighting.z * Lights[0].color * /*StaticGloss*/0.15) * 0.5;
	#else
		Out.Specular = (lighting.z * Lights[0].specularColor * /*StaticGloss*/0.15) * 0.5;
		Out.Fog = calcFog(OBF2_FogWay(Out.Pos));
	#endif
#endif
	
#if _HASSHADOW_ || _HASSHADOWOCCLUSION_
	Out.ShadowMat = calcShadowProjection(getWorldPos(input));
#endif
#if _HASSHADOWOCCLUSION_
	Out.HalfVecAndOccShadow.w = calcShadowProjection(getWorldPos(input), -0.003, true).z;
#endif

	return Out;
}

vec4 ps(SMVariableVSOutput input) : COLOR
{
#if _POINTLIGHT_ && OBF2_TIER >= 2015 && OBF2_SM5
	if (OBF2_ManyLightsOn()) return 0;   // the many-lights path lights this light already (no double lighting)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_SOLDIERRELIEF
	// Depth from a height map (switch parallax, OpenBF2_Parallax.hlsli). The axes come from the picture as it lies on the screen, so skinned and mirrored parts need nothing special.
	float2 obf2RawDx = ddx(input.Tex0), obf2RawDy = ddy(input.Tex0), obf2Lit = float2(1.0, 1.0);
	[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5)
	{
		float3 obf2Place = float3(dot(OBF2ClipToWorld[0].xyz, input.OBF2Clip.xyw), dot(OBF2ClipToWorld[1].xyz, input.OBF2Clip.xyw), dot(OBF2ClipToWorld[2].xyz, input.OBF2Clip.xyw));      // from the camera
		float3 alongU, alongV, up;
		float2 full;
		OBF2_ParallaxAxes(obf2Place, ddx(obf2Place), ddy(obf2Place), obf2RawDx, obf2RawDy, OBF2HeightParams.x, alongU, alongV, up, full);
		[branch] if (full.x > 0.0)
		{
			float3 eye = -normalize(obf2Place);
			input.Tex0 += OBF2_ParallaxShift(OBF2HeightMapSampler, input.Tex0, obf2RawDx, obf2RawDy, full, tex2Dlod(OBF2HeightMapSampler, float4(0.5, 0.5, 0.0, 16.0)).a, float3(dot(eye, alongU), dot(eye, alongV), dot(eye, up)));
	#if OBF2_REALISM
			float3 sun = -OBF2SunDirection.xyz;
			obf2Lit.x = OBF2_ParallaxSun(OBF2HeightMapSampler, input.Tex0, obf2RawDx, obf2RawDy, full, float3(dot(sun, alongU), dot(sun, alongV), dot(sun, up)));
			obf2Lit.y = OBF2_ParallaxSky(OBF2HeightMapSampler, input.Tex0, obf2RawDx, obf2RawDy, full);
			obf2Relief *= obf2Lit.y;      // the light of the sky, switch realLight
	#endif
		}
	}
#endif
#if _HASNORMALMAP_
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_SOLDIERRELIEF
	vec4 normal = tex2Dgrad(NormalMapSampler, input.Tex0, obf2RawDx, obf2RawDy);      // the size of the pixel from before the move: no blurred line at the edge of a pouch
#else
	vec4 normal = tex2D(NormalMapSampler, input.Tex0);
#endif
	normal.xyz = normal.xyz * 2 - 1;
	#if _USERENORMALIZEDTEXTURES_
		normal.xyz = normalize(normal.xyz);
	#endif

#ifdef NORMAL_CHANNEL
	return vec4(normal.xyz*0.5+0.5, 1);
#endif

	scalar gloss = normal.a;

	vec3 lightVec = input.LightVec;
	#if _POINTLIGHT_
		scalar attenuation = 1 - saturate(length(lightVec) * Lights[0].attenuation);
		lightVec = normalize(lightVec);
	#else
		const scalar attenuation = 1.0;
	#endif

	scalar dot3Light = saturate(dot(lightVec, normal));
#if OBF2_TIER >= 2020 && OBF2_SM5
	vec3 obf2Half = normalize(input.HalfVecAndOccShadow.xyz);
	scalar specular = obf2Ggx(saturate(dot(obf2Half, normal)), SpecularPower, OBF2_SpecTurn(normalize(normal.xyz) - obf2Half) * OBF2_SpecAA());
#else
	scalar specular = pow(saturate(dot(normalize(input.HalfVecAndOccShadow.xyz), normal)), SpecularPower);
#endif
	
	specular *= gloss;

	dot3Light *= attenuation;
	specular *= attenuation;
#endif	

// Remember, optimize for HWSM and ps1.3 (yes, it can be done!)
#if _HASSHADOW_
	scalar dirShadow = getShadowFactor(ShadowMapSampler, input.ShadowMat);
#if OBF2_SHARP_SUN && OBF2_SM5
#if OBF2_REALISM && !_POINTLIGHT_
	const bool obf2OldMap = OBF2_ThingStock(input.OBF2Clip);        // false: switch thingShadows answers further down
#else
	const bool obf2OldMap = true;                                    // "2026 faithful" darkens the light from all sides with this shadow too
#endif
	dirShadow = OBF2_ThingShadow(ShadowMapSampler, input.ShadowMat, dirShadow, obf2OldMap);      // switch softShadows: no teeth at the edge
#endif
#else
	scalar dirShadow = 1.0;
#endif

#if _HASSHADOWOCCLUSION_
	vec4 shadowOccMat = input.ShadowMat;
	shadowOccMat.z = input.HalfVecAndOccShadow.w;
	scalar dirOccShadow = getShadowFactor(ShadowOccluderMapSampler, shadowOccMat, NUMOCCLUSIONSAMPLES);
	#if !(OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_)
		dirShadow *= dirOccShadow;
	#endif
#endif

#if (_USEHEMIMAP_ && !_USEPERPIXELHEMIMAP_) || (_USEHEMIMAP_ && !_HASNORMALMAP_)
	vec4 groundcolor	= tex2D(HemiMapSampler, input.GroundUVOrWPos.xy);
 	vec3 hemicolor		= lerp(groundcolor, HemiMapSkyColor, input.DiffuseAndHemiLerp.w);
#elif _USEPERPIXELHEMIMAP_ && !_NOTHING_
	vec3 wNormal;
	wNormal.x = dot(input.TexToWorld0, normal);
	wNormal.y = dot(input.TexToWorld1, normal);
	wNormal.z = dot(input.TexToWorld2, normal);
	vec3 GroundUVAndLerp = calcGroundUVAndLerp(input.GroundUVOrWPos, wNormal);
	vec4 groundcolor	= tex2D(HemiMapSampler, GroundUVAndLerp.xy);
 	vec3 hemicolor		= lerp(groundcolor, HemiMapSkyColor, GroundUVAndLerp.z);
#else
	vec3 hemicolor = vec3(0.425,0.425,0.4); //"old"  -- expose a per-level "static hemi" value (ambient mod)
	vec4 groundcolor = 1;
#endif

#if OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_
	// The colour of the sun is darker when the soldier stands in the shade. Take that out: the shade belongs to the sun of each pixel, and the sky stays.
#if OBF2_TIER >= 2026 && OBF2_SM5
	const scalar obf2Free = OBF2_IsNight() ? 1.0 : 1.0 / OBF2_SunHeld(Lights[0].attenuation);
#else
	const scalar obf2Free = 1.0 / OBF2_SunHeld(Lights[0].attenuation);
#endif
	#if OBF2_REALISM && !_HASNORMALMAP_
	[branch] if (OBF2_Cloth(HemiMapSkyColor))
	{
		// Flags and washing lines: one layer of cloth that is seen from both sides, with normals for one side only. The original game gave the side of the normals the sun and left the other one dark, whichever
		// side the player saw. Here the side that is seen gets the sun when it looks at the sun, and else the part that shines through the cloth.
		vec3 obf2Up = normalize(input.HalfVecAndOccShadow.xyz), obf2Seen = obf2SideOf(input.OBF2Clip);
		scalar obf2Sun = dot(obf2Up, -OBF2SunDirection.xyz) * (dot(obf2Up, obf2Seen) < 0.0 ? -1.0 : 1.0);
		input.DiffuseAndHemiLerp.rgb = 0.5 * Lights[0].color.rgb * max(obf2Sun, OBF2_CLOTH_THROUGH * max(-obf2Sun, OBF2_CLOTH_FOLD));      // a fold that is seen edge-on to the sun is not black, as with the lamps of a night
		if (obf2Sun < 0.0) input.Specular = 0.0;
	}
	#endif
	#if _HASNORMALMAP_
		const bool obf2Asked = dot3Light > 0.0 || specular > 0.0005;      // false: the sun gives nothing here, or less than a quarter of a step of the 255 of the screen
	#else
		const bool obf2Asked = any(input.DiffuseAndHemiLerp.rgb > 0.0) || any(input.Specular > 0.0);
	#endif
	// The shade of the level as the original game knows it: its own map of the houses, or the shadow that is baked into the ground below. OBF2_ThingSun gives the better answer where it has one, as in
	// RaShaderBM. Both multiplied made a soldier at the edge of a shade dark twice.
	#if _HASHEMIOCCLUSION_
		const scalar obf2Stock = groundcolor.a;
	#elif _HASSHADOWOCCLUSION_
		const scalar obf2Stock = dirOccShadow;
	#else
		const scalar obf2Stock = 1.0;
	#endif
	const scalar obf2Level = OBF2_IsNight() ? obf2Stock : OBF2_ThingSun(input.OBF2Clip, Lights[0].pos, obf2Stock / obf2Free, Lights[0].specularColor.w, obf2Asked);
	// Switch thingShadows, also where the game gives this soldier no shadow map, for example too far away. Where the level lets no sun through there is nothing to search for.
	obf2ThingSelf = 1.0;
	dirShadow = OBF2_ThingPicturesIf(obf2Asked && obf2Level > 0.0, dirShadow, input.OBF2Clip);
	#if OBF2_REALISM
		#if _HASNORMALMAP_
			const scalar obf2Moon = saturate(dot3Light) * dirShadow;      // switch moonLight: how much this pixel gets, before the shadows of houses
		#else
			const scalar obf2Moon = OBF2_MoonFacing(obf2SideOf(input.OBF2Clip)) * dirShadow;
		#endif
	#endif
	dirShadow *= obf2Level;
#else
	const scalar obf2Free = 1.0;
#endif
#if OBF2_REALISM && OBF2_SM5
	// Switch realLight: the sky on open ground, and how much of it reaches this pixel.
	vec3 obf2Side = obf2SideOf(input.OBF2Clip);
	#if !_HASNORMALMAP_ && OBF2_SHARP_SUN && !_POINTLIGHT_
	[branch] if (OBF2_Cloth(HemiMapSkyColor))
	{	// a flag is soft: with the flat side of each triangle the light from the ground made hard corners in it
		vec3 obf2Round = normalize(input.HalfVecAndOccShadow.xyz);
		obf2Side = dot(obf2Round, obf2Side) < 0.0 ? -obf2Round : obf2Round;
	}
	#endif
	#if _HASNORMALMAP_
	[branch] if (OBF2_BumpLightOn())
	{	// switch bumpLight: round and with the bumps, not flat for each triangle
		vec3 toSun = normalize(input.LightVec), toHalf = normalize(input.HalfVecAndOccShadow.xyz);
		#if _OBJSPACENORMALMAP_
			vec3 plain = normalize(normal.xyz);
		#else
			vec3 plain = vec3(0, 0, 1);
		#endif
		float4 fine = obf2ToWorld(normalize(normal.xyz), plain, toSun, 2.0 * dot(toSun, toHalf) * toHalf - toSun, obf2RayTo(input.OBF2Clip), obf2Side);
		obf2Side = normalize(lerp(obf2Side, fine.xyz, fine.w));
	}
	#endif
	OBF2_UseBounceMap(input.OBF2Clip, obf2Side);
	#if (_USEHEMIMAP_ && !_USEPERPIXELHEMIMAP_) || (_USEHEMIMAP_ && !_HASNORMALMAP_) || (_USEPERPIXELHEMIMAP_ && !_NOTHING_)
		vec3 obf2SkyOpen = HemiMapSkyColor.rgb;
		#if _USEPERPIXELHEMIMAP_ && !_NOTHING_ && !((_USEHEMIMAP_ && !_USEPERPIXELHEMIMAP_) || (_USEHEMIMAP_ && !_HASNORMALMAP_))
			OBF2_GroundBounce(1.0 - GroundUVAndLerp.z, groundcolor.a * saturate(2.0 * OBF2_RoofOpen(HemiMapSkyColor)));
			scalar obf2SkyPart = OBF2_SkyPart(groundcolor.rgb, HemiMapSkyColor, GroundUVAndLerp.z);
		#else
			OBF2_GroundBounce(1.0 - input.DiffuseAndHemiLerp.w, groundcolor.a * saturate(2.0 * OBF2_RoofOpen(HemiMapSkyColor)));
			scalar obf2SkyPart = OBF2_SkyPart(groundcolor.rgb, HemiMapSkyColor, input.DiffuseAndHemiLerp.w);
		#endif
	#else
		vec3 obf2SkyOpen = hemicolor;
		scalar obf2SkyPart = max(OBF2_RoofOpen(HemiMapSkyColor), obf2Inside());
	#endif
	vec3 obf2Open = Lights[0].color.rgb * (obf2Free * OBF2RealLight[1].w) + obf2SkyOpen;
#endif
#if _HASHEMIOCCLUSION_ && !(OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_)
	dirShadow *= groundcolor.a;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_SOLDIERRELIEF
	dirShadow *= obf2Lit.x;       // small shadows of the relief
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5 && !_POINTLIGHT_
	dirShadow *= OBF2_CloudShadeClip(input.OBF2Clip);   // cloud shadows, the same value as the ground below
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_SOLDIERRELIEF
	vec4 diffuseTex = tex2Dgrad(DiffuseMapSampler, input.Tex0, obf2RawDx, obf2RawDy);
#else
	vec4 diffuseTex = tex2D(DiffuseMapSampler, input.Tex0);
#endif

#ifdef	DIFFUSE_CHANNEL
	return diffuseTex;
#endif
	vec4 outColor;
	
#if _HASNORMALMAP_
	dot3Light *= dirShadow;
	specular *= dirShadow;
#if !_POINTLIGHT_ && OBF2_TIER >= 2026 && OBF2_SM5
	specular *= OBF2_NightAmbient(input.OBF2Clip.w);
#endif
	
	#if _POINTLIGHT_
		outColor.rgb = dot3Light * Lights[0].color;
	#else
		outColor.rgb = (dot3Light * Lights[0].color) * obf2Free + hemicolor;
		#if OBF2_REALISM && OBF2_SM5
			outColor.rgb = OBF2_RealLight(outColor.rgb, dot3Light, obf2SkyPart, obf2Open);
		#endif
	#endif
	#ifdef SHADOW_CHANNEL
		return vec4(outColor.rgb, 1);
	#endif
#if !_POINTLIGHT_ && OBF2_TIER >= 2026 && OBF2_SM5
	outColor.rgb *= OBF2_NightAmbient(input.OBF2Clip.w);
	#if OBF2_REALISM
	if (OBF2_IsNight()) outColor.rgb *= OBF2_NightSkyThing(input.OBF2Clip);      // switch backgroundLight
	#endif
#endif
#if !_POINTLIGHT_ && OBF2_TIER >= 2015 && OBF2_SM5
#if OBF2_TIER >= 2026
	#if _OBJSPACENORMALMAP_
		OBF2_NightBumps(input.OBF2Clip, normalize(normal.xyz), normalize(normal.xyz), normalize(input.LightVec), normalize(input.HalfVecAndOccShadow.xyz));
	#else
		OBF2_NightBumps(input.OBF2Clip, normalize(normal.xyz), vec3(0, 0, 1), normalize(input.LightVec), normalize(input.HalfVecAndOccShadow.xyz));
	#endif
#endif
	outColor.rgb += OBF2_ManyLights(input.OBF2Clip);   // many dynamic lights, 0 when off (units guess: true light units, as dot3Light*Lights.color)
	#if OBF2_REALISM
	outColor.rgb += OBF2Night[3].rgb * OBF2_MoonShare(input.OBF2Clip, obf2SideOf(input.OBF2Clip), obf2Moon * OBF2_NightAmbient(input.OBF2Clip.w));      // switch moonLight
	outColor.rgb += OBF2_NightBounce(input.OBF2Clip, OBF2_ThingRoundOr(obf2SideOf(input.OBF2Clip)), outColor.rgb, 1.0);      // night: light of the lamps from ground and walls
	#endif
#endif
	outColor.rgb *= diffuseTex;
	#if _POINTLIGHT_
		outColor.rgb += specular * Lights[0].color;
	#else
		#if OBF2_REALISM && OBF2_SM5
		outColor.rgb += specular * Lights[0].specularColor.rgb * obf2Free * OBF2_RealSunTint();
		#else
		outColor.rgb += specular * Lights[0].specularColor.rgb * obf2Free;
		#endif
	#endif
#else
	#if _POINTLIGHT_
		outColor.rgb = input.DiffuseAndHemiLerp * 2;
	#else
		outColor.rgb = (input.DiffuseAndHemiLerp * 2) * dirShadow * obf2Free + hemicolor;
		#if OBF2_REALISM && OBF2_SM5
			outColor.rgb = OBF2_RealLight(outColor.rgb, 2 * dirShadow * obf2Lum(input.DiffuseAndHemiLerp.rgb) / max(obf2Lum(Lights[0].color.rgb), 0.004), obf2SkyPart, obf2Open);
		#endif
	#endif
#if !_POINTLIGHT_ && OBF2_TIER >= 2026 && OBF2_SM5
	outColor.rgb *= OBF2_NightAmbient(input.OBF2Clip.w);
	#if OBF2_REALISM
	if (OBF2_IsNight()) outColor.rgb *= OBF2_NightSkyThing(input.OBF2Clip);      // switch backgroundLight
	#endif
#endif
#if !_POINTLIGHT_ && OBF2_TIER >= 2015 && OBF2_SM5
#if OBF2_TIER >= 2026
	OBF2_NightRound(input.OBF2Clip, input.HalfVecAndOccShadow.xyz, HemiMapSkyColor.w > 1.5);      // above 1.5 = a flag, see OBF2_Cloth
#endif
	outColor.rgb += OBF2_ManyLights(input.OBF2Clip);   // many dynamic lights, 0 when off (units guess: true light units, as dot3Light*Lights.color)
	#if OBF2_REALISM
	outColor.rgb += OBF2Night[3].rgb * OBF2_MoonShare(input.OBF2Clip, obf2SideOf(input.OBF2Clip), obf2Moon * OBF2_NightAmbient(input.OBF2Clip.w));      // switch moonLight
	outColor.rgb += OBF2_NightBounce(input.OBF2Clip, OBF2_ThingRoundOr(obf2SideOf(input.OBF2Clip)), outColor.rgb, 1.0);      // night: light of the lamps from ground and walls
	#endif
#endif
	outColor.rgb *= diffuseTex;
#if !_POINTLIGHT_ && OBF2_TIER >= 2026 && OBF2_SM5
	dirShadow *= OBF2_NightAmbient(input.OBF2Clip.w);
#endif
	outColor.rgb += (input.Specular * 2) * dirShadow * obf2Free;
#endif

	outColor.a = diffuseTex.a*Transparency.a;

#ifdef OBF2_GREY
	#if !_POINTLIGHT_
	outColor.rgb = OBF2_LightOnly(outColor.rgb);
	#endif
#endif
	return outColor;
}

technique VariableTechnique
{
	pass
	{
		AlphaTestEnable		= (AlphaTest);
		AlphaRef			= (AlphaTestRef);
#if _POINTLIGHT_
		AlphaBlendEnable= TRUE;
		SrcBlend		= ONE;
		DestBlend		= ONE;
		fogenable = false;
#else
		AlphaBlendEnable	= FALSE;
		FogEnable		= TRUE;
#endif

		VertexShader = compile VSMODEL vs();
#if 1
		PixelShader = compile PSMODEL ps();
#elif 0
//tl: please leave this debug stuff in until we got a mail reply from microsoft.
        PixelShaderConstantF[0] = (Transparency);
        PixelShaderConstantF[1] = (HemiMapSkyColor);
        Sampler[0] = (DiffuseMapSampler);
        Sampler[1] = (HemiMapSampler);
		PixelShader = asm {
            //   Transparency      c0       1
            //   HemiMapSkyColor   c1       1
            //   DiffuseMapSampler s0       1
            //   HemiMapSampler    s1       1
            //
            
                ps_1_3
                tex t0
                tex t1
                lrp_d2 r0.xyz, v0.w, c1, t1
                add r0.xyz, r0, v0
              + mul r0.w, t0.w, c0.w
                mad_x2 r0.xyz, t0, r0, v1
		};
#elif 0
        PixelShaderConstantF[0] = (Transparency);
        Sampler[0] = (DiffuseMapSampler);
		PixelShader = asm {
                ps_1_3
                def c1, 0.212500006, 0.212500006, 0.200000003, 0
                tex t0
                add r0.xyz, v0, c1
              + mul r0.w, t0.w, c0.w
                mad_x2 r0.xyz, t0, r0, v1
		};
#endif
	}
}
