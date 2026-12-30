// bf2ce-enhanced override of retail 1.50 (bf2) RaShaderBM.fx: per-pixel gloss, bumps and reflection (2020+, SM5), many lights (2015+), strengths in OpenBF2_Strength.fxh.
#include "shaders/RaCommon.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaDefines (OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_SM5
#include "shaders/OpenBF2_Tangent.hlsli"   // parts of a model without a tangent
#endif
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderBM = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
// GGX (Trowbridge-Reitz) lobe with the same peak (1.0 at nh = 1) as a Blinn-Phong lobe of exponent `power`: alpha^2 = 2 / (power + 2). Only the tail
// changes (longer, softer). [CHOSEN]
scalar obf2Ggx(scalar nh, scalar power)
{
	scalar a2 = 2.0 / (power + 2.0);
	scalar d = nh * nh * (a2 - 1.0) + 1.0;
	return a2 * a2 / (d * d);
}
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
static float obf2ThingAsks = 1.0;       // ps() sets it
#define OBF2_THING_ASKS obf2ThingAsks   // the weapon in your own hands (OpenBF2_SunMap.hlsli)
#define OBF2_LAMPCONTACT 1      // solid surfaces: short shadows of lamps (OpenBF2_LampContact.hlsli)
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_Mirror.hlsli"
#include "shaders/OpenBF2_Surface.hlsli"
#include "shaders/OpenBF2_CloseDetail.hlsli"
#define OBF2_THINGRELIEF (_HASNORMALMAP_ && _HASPERPIXELLIGHTING_ && !_POINTLIGHT_ && !_HASDOT3ALPHATEST_)     // dents, plates and bolts with depth (switch parallax)
#include "shaders/OpenBF2_Parallax.hlsli"
#define OBF2_GREEN_WITH_HEIGHT 1.0      // green of a normal map that is right rises where the height rises downwards in the picture (as OBF2_ParallaxSide: the second tangent axis points against v)
#endif
#if OBF2_REALISM && OBF2_SM5
#define OBF2_SKYSHINE 1
#define OBF2_REALGLOSS 1             // switch realGloss
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#endif
#if OBF2_SHARP_SUN && OBF2_SM5
#include "shaders/OpenBF2_ThingShade.hlsli"
#include "shaders/OpenBF2_NightSide.hlsli"
#include "shaders/OpenBF2_MoonLight.hlsli"
#include "shaders/OpenBF2_SoftShadow.hlsli"
#include "shaders/OpenBF2_LodFade.hlsli"   // switch lodFade
#endif
#if OBF2_REALISM && OBF2_SM5
#include "shaders/OpenBF2_SkyShine.hlsli"
#endif
#include "shaders/RaShaderBMCommon.fx"
#if OBF2_REALISM && OBF2_SM5
// Worked out in place of the look-up in a cube with 8 bits a channel: smoother highlights, and one sampler less. With the mirror pictures (OpenBF2_LocalMirror.hlsli) 18 variants had 17 of 16.
vec3 obf2UnitLength(vec3 v) { return v * rsqrt(max(dot(v, v), 1e-8)); }
#define OBF2_NORMALIZE(v, how) obf2UnitLength(v)
#else
#define OBF2_NORMALIZE(v, how) fastNormalize(v, how)
#endif

// Dependencies and sanity checks
//Tmp
#ifndef _HASUVANIMATION_
#define _HASUVANIMATION_ 0
#endif
#ifndef _HASNORMALMAP_
#define _HASNORMALMAP_ 0
#endif
#ifndef _HASGIMAP_
#define _HASGIMAP_ 0
#endif
#ifndef _HASENVMAP_
#define _HASENVMAP_ 0
#endif
#if _HASENVMAP_
	#define _FRESNELVALUES_ 1
#else
	#define _FRESNELVALUES_ 0
#endif
#ifndef _USEHEMIMAP_
#define _USEHEMIMAP_ 0
#endif
#ifndef _HASSHADOW_
#define _HASSHADOW_ 0
#endif
#ifndef _HASCOLORMAPGLOSS_
#define _HASCOLORMAPGLOSS_ 0
#endif
#ifndef _HASDOT3ALPHATEST_
#define _HASDOT3ALPHATEST_ 0
#endif

//resolve illegal combo GI + ENVMAP
#if _HASGIMAP_ && _HASENVMAP_
 # define _HASENVMAP_ 0
#endif

// Lighting stuff
// tl: turn this off for lower rapath settings
#if RAPATH >= 2
	#define _USEPERPIXELNORMALIZE_ 0
	#define _USERENORMALIZEDTEXTURES_ 0
#else
	#define _USEPERPIXELNORMALIZE_ 1
	#define _USERENORMALIZEDTEXTURES_ 1
#endif

#if _HASNORMALMAP_ || _HASCOLORMAPGLOSS_
	// Need to do perpixel light for bumped material
	// and it's reasonable to have it for per-pixel glossing as well
	#define _HASPERPIXELLIGHTING_ 1
#else
	#define _HASPERPIXELLIGHTING_ 0
#endif

#if _POINTLIGHT_
	// Disable these code portions for point lights
	#define _HASGIMAP_ 0
	#define _HASENVMAP_ 0
	#define _USEHEMIMAP_ 0
	#define _HASSHADOW_ 0
	// Do per-pixel, and do not per-vertex normalize
	#define _HASPERPIXELLIGHTING_ 1
	#define _USEPERPIXELNORMALIZE_ 1
	#define _USERENORMALIZEDTEXTURES_ 0
	// We'd still like fresnel, though
	#define _FRESNELVALUES_ 1
#endif

#if OBF2_REALISM && OBF2_SM5
	#if _HASENVMAP_
		#define OBF2_GLOSSCUBE CubeMapSampler
	#endif
#include "shaders/OpenBF2_RealGloss.hlsli"   // after the lines above: it asks for _HASENVMAP_ and _HASNORMALMAP_
#endif

//tl: We now allocate color interpolators for vertex lighting to avoid redundant texture ops

// Setup interpolater mappings
#if _USEHEMIMAP_
	#define __HEMINTERPIDX 0
#endif
#if _HASSHADOW_
	#define __SHADOWINTERPIDX _USEHEMIMAP_
#endif
#if _FRESNELVALUES_
	#define __ENVMAPINTERPIDX _USEHEMIMAP_+_HASSHADOW_
#endif
#if _HASPERPIXELLIGHTING_
	#define __LVECINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_
	#define __HVECINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+1
	#if !_HASNORMALMAP_
		#define __WNORMALINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+2
	#endif
#else
//	#define __DIFFUSEINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_
//	#define __SPECULARINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+1
#endif
#if _HASSHADOWOCCLUSION_
	#define __OCCSHADOWINTERPIDX _USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+(2*_HASPERPIXELLIGHTING_)+(_HASPERPIXELLIGHTING_&&!_HASNORMALMAP_)
#endif

//#define MAX_INTERPS (_USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+2 + (_HASPERPIXELLIGHTING_&&!_HASNORMALMAP_) )
#define MAX_INTERPS (_USEHEMIMAP_+_HASSHADOW_+_FRESNELVALUES_+ (2*_HASPERPIXELLIGHTING_) + (_HASPERPIXELLIGHTING_&&!_HASNORMALMAP_) + _HASSHADOWOCCLUSION_)

// Rod's magic numbers ;-)
#define refractionIndexRatio 	0.15
#define R0	(pow(1.0 - refractionIndexRatio, 2.0) / pow(1.0 + refractionIndexRatio, 4.0))


struct BMVariableVSInput
{
   	vec4	Pos				: POSITION;    
	vec3	Normal			: NORMAL;
	vec4  	BlendIndices	: BLENDINDICES;  
	vec2	TexDiffuse		: TEXCOORD0;
	vec2	TexUVRotCenter	: TEXCOORD1;
	vec3 	Tan				: TANGENT;
};

struct BMVariableVSOutput
{
	vec4	HPos						: POSITION;
#if _POINTLIGHT_ || !_HASPERPIXELLIGHTING_
	vec4	SpecularLightOrPointFog	: COLOR1;
#endif
#if !_HASPERPIXELLIGHTING_
	vec4	DiffuseLight				: COLOR0;
#endif
	vec2	TexDiffuse					: TEXCOORD0;
#if MAX_INTERPS
	vec4	Interpolated[MAX_INTERPS]			: TEXCOORD1;
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
	float4	OBF2Clip					: TEXCOORD12;   // many lights: clip position (no vertex input changed)
#endif
	float	Fog						: FOG;
};

mat4x3 getSkinnedWorldMatrix(BMVariableVSInput input)
{
	int4 IndexVector = D3DCOLORtoUBYTE4(input.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;
	return GeomBones[IndexArray[0]];
}

mat3x3 getSkinnedUVMatrix(BMVariableVSInput input)
{
	int4 IndexVector = D3DCOLORtoUBYTE4(input.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;
	return (mat3x3)UserData.uvMatrix[IndexArray[3]];
}

float getBinormalFlipping(BMVariableVSInput input)
{
	int4 IndexVector = D3DCOLORtoUBYTE4(input.BlendIndices);
	int IndexArray[4] = (int[4])IndexVector;
	return 1.f + IndexArray[2] * -2.f;
}

vec4 getWorldPos(BMVariableVSInput input)
{
	vec4 unpackedPos = input.Pos * PosUnpack;
	return vec4(mul(unpackedPos, getSkinnedWorldMatrix(input)), 1);
}


vec3 getWorldNormal(BMVariableVSInput input)
{
	vec3 unpackedNormal = input.Normal * NormalUnpack.x + NormalUnpack.y;
	return mul(unpackedNormal, getSkinnedWorldMatrix(input)); //tl: We don't scale/shear objects
}

vec4 calcGroundUVAndLerp(BMVariableVSInput input)
{
	// HemiMapConstants: offset x/y heightmapsize z / hemilerpbias w

	vec4 GroundUVAndLerp = 0;
	GroundUVAndLerp.xy	= ((getWorldPos(input) + (HemiMapConstants.z/2) + getWorldNormal(input) * 1).xz - HemiMapConstants.xy) / HemiMapConstants.z;
	GroundUVAndLerp.y	= 1 - GroundUVAndLerp.y;
	
	// localHeight scale, 1 for top and 0 for bottom
	scalar localHeight = (getWorldPos(input).y - GeomBones[0][3][1]) * InvHemiHeightScale;
	
	scalar offset		= (localHeight * 2 - 1) + HeightOverTerrain;
	offset				= clamp(offset, -2 * (1 - HeightOverTerrain), 0.8); // For TL: seems like taking this like away doesn't change much, take it out?
	GroundUVAndLerp.z	= clamp((getWorldNormal(input).y + offset) * 0.5 + 0.5, 0, 0.9);

	return GroundUVAndLerp;
}

vec4 calcUVRotation(BMVariableVSInput input)
{
	// TODO: (ROD) Gotta rotate the tangent space as well as the uv
	vec2 uv = mul(vec3(input.TexUVRotCenter * TexUnpack, 1.0), getSkinnedUVMatrix(input)).xy + input.TexDiffuse * TexUnpack;
	return vec4(uv.x, uv.y, 0, 1);
}

mat3x3 createWorld2TanMat(BMVariableVSInput input)
{
	// Cross product * flip to create BiNormal
	float flip = getBinormalFlipping(input);
	vec3 unpackedNormal = input.Normal * NormalUnpack.x + NormalUnpack.y;
	vec3 unpackedTan = input.Tan * NormalUnpack.x + NormalUnpack.y;
#if OBF2_SM5
	unpackedTan = OBF2_TangentOf(unpackedTan, unpackedNormal);
#endif
	vec3 binormal = normalize(cross(unpackedTan, unpackedNormal)) * flip;

	// Need to calculate the WorldI based on each matBone skinning world matrix
	mat3x3 TanBasis = mat3x3(unpackedTan, binormal, unpackedNormal);

	// Calculate WorldTangent directly... inverse is the transpose for affine rotations
	mat3x3 worldI = transpose(mul(TanBasis, getSkinnedWorldMatrix(input)));

	return worldI;
}

// NOTE: This returns un-normalized for point, because point needs to be attenuated.
vec3 getLightVec(BMVariableVSInput input)
{
#if _POINTLIGHT_
	return (Lights[0].pos - getWorldPos(input).xyz);
#else
	vec3 lvec = -Lights[0].dir;
	#if _HASCOCKPIT_
		//tl: Skin lighting vector to part to create static cockpit lighting
		lvec = mul(lvec, getSkinnedWorldMatrix(input));
	#endif
	return lvec;
#endif
}

BMVariableVSOutput vs(BMVariableVSInput input)
{
	BMVariableVSOutput Out = (BMVariableVSOutput)0;

	Out.HPos = mul(getWorldPos(input), ViewProjection);	// output HPOS
#if OBF2_TIER >= 2015 && OBF2_SM5
	Out.OBF2Clip = Out.HPos;
#endif

#if _HASUVANIMATION_
	Out.TexDiffuse = calcUVRotation(input);				// pass-through rotate coords
#else
	Out.TexDiffuse = input.TexDiffuse * TexUnpack; 		// pass-through texcoord
#endif

#if _USEHEMIMAP_
	Out.Interpolated[__HEMINTERPIDX] = calcGroundUVAndLerp(input);
#endif

#if _HASSHADOW_
	Out.Interpolated[__SHADOWINTERPIDX] = calcShadowProjection(getWorldPos(input));
#endif
#if _HASSHADOWOCCLUSION_
	Out.Interpolated[__OCCSHADOWINTERPIDX] = calcShadowProjection(getWorldPos(input), -0.003, true);
#endif
	
	vec3 worldEyeVec = normalize(WorldSpaceCamPos.xyz - getWorldPos(input).xyz);
	
#if _HASPERPIXELLIGHTING_ && _HASNORMALMAP_					// Do tangent space bumped pixel lighting
	mat3x3 world2TanMat = createWorld2TanMat(input);
	vec3 tanEyeVec = mul(worldEyeVec, world2TanMat);
	vec3 tanLightVec = mul(getLightVec(input), world2TanMat);
	Out.Interpolated[__LVECINTERPIDX].xyz = tanLightVec;
	Out.Interpolated[__HVECINTERPIDX].xyz = normalize(tanLightVec) + normalize(tanEyeVec);	
	#if !_USEPERPIXELNORMALIZE_				// normalize HVec as well because pixel shader won't
		Out.Interpolated[__LVECINTERPIDX].xyz = normalize(tanLightVec);
		Out.Interpolated[__HVECINTERPIDX].xyz = normalize(Out.Interpolated[__HVECINTERPIDX].xyz);
	#endif	
#elif _HASPERPIXELLIGHTING_				// Do world space non-bumped pixel lighting
	//tl: Object space would be cheaper, but more cumbersome
	Out.Interpolated[__LVECINTERPIDX].xyz = getLightVec(input);
	Out.Interpolated[__HVECINTERPIDX].xyz = getLightVec(input) + normalize(WorldSpaceCamPos-getWorldPos(input));
	Out.Interpolated[__WNORMALINTERPIDX].xyz = getWorldNormal(input);
	#if !_USEPERPIXELNORMALIZE_			// normalize HVec as well because pixel shader won't
		Out.Interpolated[__HVECINTERPIDX].xyz = normalize(Out.Interpolated[__HVECINTERPIDX].xyz);
		Out.Interpolated[__WNORMALINTERPIDX].xyz = normalize(Out.Interpolated[__WNORMALINTERPIDX].xyz);
	#endif
#else 		// Do vertex lighting
	scalar ndotl = dot(getLightVec(input), getWorldNormal(input));
	//scalar ndoth = dot(normalize(getLightVec(input)+worldEyeVec), getWorldNormal(input));
	scalar vdotr = dot(reflect(-getLightVec(input), getWorldNormal(input)), worldEyeVec);
	vec4 lighting = lit(ndotl, vdotr, SpecularPower);
	#if _POINTLIGHT_
		scalar attenuation = length(Lights[0].pos - getWorldPos(input)) * Lights[0].attenuation;
		lighting.yz *= attenuation;
	#endif
	Out.DiffuseLight.xyz = lighting.y * Lights[0].color;
#if !_USEHEMIMAP_
	Out.DiffuseLight.xyz += Lights[0].color.w;
#endif
	Out.DiffuseLight.w = lighting.y;
	Out.DiffuseLight *= 0.5;
	Out.SpecularLightOrPointFog = lighting.z * Lights[0].specularColor;
	#if _HASSTATICGLOSS_
		Out.SpecularLightOrPointFog = clamp(Out.SpecularLightOrPointFog, 0, StaticGloss);
	#endif
	Out.SpecularLightOrPointFog *= 0.5;	
#endif

#if _FRESNELVALUES_
	Out.Interpolated[__ENVMAPINTERPIDX].xyz	= -reflect(worldEyeVec, getWorldNormal(input));
	Out.Interpolated[__ENVMAPINTERPIDX].w = pow((R0 + (1.0 - R0) * (1.0 - dot(worldEyeVec, getWorldNormal(input)))), 2);
#endif

#if _POINTLIGHT_
	Out.SpecularLightOrPointFog = calcFog(OBF2_FogWay(Out.HPos));
#else
	Out.Fog = calcFog(OBF2_FogWay(Out.HPos)); 		//always fog
#endif
	
	return Out;
}

vec4 ps(BMVariableVSOutput input) : COLOR
{
#if _FINDSHADER_
	return 1;
#endif
#if OBF2_SHARP_SUN && OBF2_SM5 && !_HASCOCKPIT_
	OBF2_LodFadeCut(input.OBF2Clip, OBF2SoftShadowParams.zw);      // switch lodFade
#endif
#if _POINTLIGHT_ && OBF2_TIER >= 2015 && OBF2_SM5
	if (OBF2_ManyLightsOn()) return 0;   // the many-lights path lights this light already (no double lighting)
#endif
	vec4 outColor = (vec4)1;

#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF && !_HASCOCKPIT_
	[branch] if (OBF2ParallaxParams.x > 0.0)
	{	// Mirrored halves of some weapons and vehicles have the wrong side of the binormal in their vertices, and their bumps were lit from the wrong side. As houses (OBF2_ParallaxSide). Not in a cockpit: its sun turns with it.
		float3 light = normalize(input.Interpolated[__LVECINTERPIDX].xyz), between = normalize(input.Interpolated[__HVECINTERPIDX].xyz);
		float side = OBF2_ParallaxSide(input.OBF2Clip, input.TexDiffuse.xy, 2.0 * dot(light, between) * between - light, light, normalize(-Lights[0].dir));
		input.Interpolated[__LVECINTERPIDX].y *= side;
		input.Interpolated[__HVECINTERPIDX].y *= side;
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF
	// Depth from a height map (switch parallax, OpenBF2_Parallax.hlsli). Mirrored halves of a vehicle need nothing special: the axes come from the picture as it lies on the screen.
	float2 obf2RawDx = ddx(input.TexDiffuse.xy), obf2RawDy = ddy(input.TexDiffuse.xy), obf2Lit = float2(1.0, 1.0);
	float3 obf2Place = float3(dot(OBF2ClipToWorld[0].xyz, input.OBF2Clip.xyw), dot(OBF2ClipToWorld[1].xyz, input.OBF2Clip.xyw), dot(OBF2ClipToWorld[2].xyz, input.OBF2Clip.xyw));      // from the camera
	float3 obf2Right = ddx(obf2Place), obf2Below = ddy(obf2Place);
	[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5)
	{
		float3 alongU, alongV, up;
		float2 full;
		OBF2_ParallaxAxes(obf2Place, obf2Right, obf2Below, obf2RawDx, obf2RawDy, OBF2HeightParams.x, alongU, alongV, up, full);
		[branch] if (full.x > 0.0)
		{
			float3 eye = -normalize(obf2Place);
			input.TexDiffuse.xy += OBF2_ParallaxShift(OBF2HeightMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy, full, tex2Dlod(OBF2HeightMapSampler, float4(0.5, 0.5, 0.0, 16.0)).a, float3(dot(eye, alongU), dot(eye, alongV), dot(eye, up)));
	#if OBF2_REALISM
			float3 sun = -OBF2SunDirection.xyz;
			obf2Lit.x = OBF2_ParallaxSun(OBF2HeightMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy, full, float3(dot(sun, alongU), dot(sun, alongV), dot(sun, up)));
			obf2Lit.y = OBF2_ParallaxSky(OBF2HeightMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy, full);
			obf2Relief *= obf2Lit.y;      // the light of the sky, switch realLight
	#endif
		}
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && (_HASNORMALMAP_ || _HASCOLORMAPGLOSS_)
	{	// not where the alpha is transparency: glass and the marks of a sight stay as they are
		float2 obf2Dx = ddx(input.TexDiffuse.xy), obf2Dy = ddy(input.TexDiffuse.xy);
		input.TexDiffuse.xy += OBF2_CloseMove(input.TexDiffuse.xy, obf2Dx, obf2Dy, abs(OBF2SurfaceRow.w), OBF2_CloseAmount(OBF2SurfaceParams.x > 0.5 ? OBF2SurfaceRow.x : 0.0, 1.0, 0.4));      // switch closeDetail. Only where a texel covers more than two pixels, so the finest mip level stays the right one
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF
	vec4 texDiffuse = tex2Dgrad(DiffuseMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy);      // the size of the pixel from before the move: no blurred line at the edge of a dent
#else
	vec4 texDiffuse = tex2D(DiffuseMapSampler, input.TexDiffuse);
#endif
#ifdef	DIFFUSE_CHANNEL
	return texDiffuse;
#endif

#if _HASPERPIXELLIGHTING_
	vec3 normal = 0;
	#if _HASNORMALMAP_
	#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF
		vec4 tanNormal = tex2Dgrad(NormalMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy);
	#else
		vec4 tanNormal = tex2D(NormalMapSampler, input.TexDiffuse);
	#endif
		tanNormal.xyz = tanNormal.xyz * 2 - 1;
	#if OBF2_TIER >= 2020 && OBF2_SM5
		if (OBF2SurfaceRow.w < 0.0) tanNormal.x = -tanNormal.x;      // this normal map was made with red the other way round (switch modelNormals)
	#endif
	#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF
		[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 1.5)
		{	// Parts of this map lean the wrong way (a line "name,h" in normals-turned.csv): the height map was made with them turned back, so its slope says which way.
			float2 obf2Step = max(abs(obf2RawDx) + abs(obf2RawDy), 1.0 / 1024.0);
			float2 slope = float2(tex2Dgrad(OBF2HeightMapSampler, input.TexDiffuse.xy + float2(obf2Step.x, 0.0), obf2RawDx, obf2RawDy).a - tex2Dgrad(OBF2HeightMapSampler, input.TexDiffuse.xy - float2(obf2Step.x, 0.0), obf2RawDx, obf2RawDy).a,
				tex2Dgrad(OBF2HeightMapSampler, input.TexDiffuse.xy + float2(0.0, obf2Step.y), obf2RawDx, obf2RawDy).a - tex2Dgrad(OBF2HeightMapSampler, input.TexDiffuse.xy - float2(0.0, obf2Step.y), obf2RawDx, obf2RawDy).a);
			float2 wanted = float2(-slope.x, OBF2_GREEN_WITH_HEIGHT * slope.y);
			tanNormal.xy = lerp(tanNormal.xy, abs(tanNormal.xy) * sign(wanted), saturate((abs(wanted) - 0.01) * 50.0));      // flat places keep the map
		}
	#endif
		#if _USERENORMALIZEDTEXTURES_
			tanNormal.xyz = normalize(tanNormal.xyz);
		#endif
		normal = tanNormal;
		#if OBF2_TIER >= 2020 && OBF2_SM5
			if (OBF2CloseDetail.x > 0.0) normal = normalize(normal - vec3(obf2Grain.yz * (OBF2_CLOSE_THING * OBF2_CloseAmount(OBF2SurfaceParams.x > 0.5 ? OBF2SurfaceRow.x : 0.0, 1.0, 0.4)), 0.0));      // switch closeDetail
		#endif
	#else
		normal = input.Interpolated[__WNORMALINTERPIDX];
		#if _USEPERPIXELNORMALIZE_
			normal = OBF2_NORMALIZE(normal, NRMCUBE);
		#endif
	#endif

	#ifdef NORMAL_CHANNEL
		return vec4(normal*0.5+0.5, 1);
	#endif

	vec3 lightVec = input.Interpolated[__LVECINTERPIDX];
	#if _POINTLIGHT_
		scalar attenuation = 1 - saturate(dot(lightVec,lightVec) * Lights[0].attenuation);
	#endif
	//tl: don't normalize if lvec is world space sun direction
	#if _USEPERPIXELNORMALIZE_ && (_HASNORMALMAP_ || _POINTLIGHT_)
		lightVec = OBF2_NORMALIZE(lightVec, NRMDONTCARE);
	#endif
	
#if OBF2_TIER >= 2020 && OBF2_SM5 && _HASNORMALMAP_ && !_POINTLIGHT_
	// Steeper bumps in the sunlight, z kept: see OBF2_METAL_BUMP. The gloss below uses the stock normal, so it does not sparkle more.
	// The extra relief ends where one pixel covers four texels of a 1024 normal map: farther away it would only be grain.
	vec2 obf2BumpUv = input.TexDiffuse * 1024.0;
	scalar obf2Close = saturate(1.0 - 0.5 * log2(max(max(length(ddx(obf2BumpUv)), length(ddy(obf2BumpUv))), 1.0)));
	#if OBF2_THINGRELIEF
		if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5) obf2Close = 0.0;      // the height map gives the depth
	#endif
	vec4 dot3Light = saturate(dot(lightVec, vec3(normal.xy * (1.0 + (OBF2_METAL_BUMP - 1.0) * obf2Close * saturate(1.0 - 2.0 * length(normal.xy))), normal.z)));
#else
	vec4 dot3Light = saturate(dot(lightVec, normal));
#endif

	vec3 halfVec = input.Interpolated[__HVECINTERPIDX];
	#if _USEPERPIXELNORMALIZE_
		halfVec = OBF2_NORMALIZE(halfVec, (NVIDIA || RAPATH < 1) ? NRMMATH : NRMCUBE);
	#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
	OBF2Surface obf2Surf = OBF2_ReadSurface(input.TexDiffuse, normal);          // roughness and metal, all 0 = the highlight as before
	{	// Switch specularAA. Before the gloss picture, which moves the roughness only
		scalar obf2Calm = OBF2_SpecTurn(normalize(normal) - normalize(halfVec));
	#if _HASNORMALMAP_
		#if OBF2_THINGRELIEF
			obf2Calm = max(obf2Calm, OBF2_SpecBumps(NormalMapSampler, input.TexDiffuse.xy, obf2RawDx, obf2RawDy, OBF2SurfaceRow.w));
		#else
			obf2Calm = max(obf2Calm, OBF2_SpecBumps(NormalMapSampler, input.TexDiffuse.xy, ddx(input.TexDiffuse.xy), ddy(input.TexDiffuse.xy), OBF2SurfaceRow.w));
		#endif
	#endif
		OBF2_SurfaceCalm(obf2Surf, obf2Calm);
	}
	#if OBF2_REALISM && !_POINTLIGHT_
		// Switch realGloss: the gloss picture moves the roughness. Its smallest mip level holds its mean.
		#if _HASCOLORMAPGLOSS_
			OBF2_GlossRough(obf2Surf, texDiffuse.a, OBF2SurfaceParams.w > 0.0 ? tex2Dlod(DiffuseMapSampler, vec4(input.TexDiffuse.xy, 0, 12)).a : texDiffuse.a);
		#elif !_HASSTATICGLOSS_ && _HASNORMALMAP_
			OBF2_GlossRough(obf2Surf, tanNormal.a, OBF2SurfaceParams.w > 0.0 ? tex2Dlod(NormalMapSampler, vec4(input.TexDiffuse.xy, 0, 12)).a : tanNormal.a);
		#endif
	#endif
	vec3 specular = OBF2_SurfaceLobe(saturate(dot(halfVec, normal)), 2.0 / (SpecularPower + 2.0), obf2Surf);   // replaces the SpecLUT64 lookup (same peak, longer tail)
	specular *= OBF2_SurfaceTint(texDiffuse.rgb, obf2Surf);
#else
	vec3 specular = tex2D(SpecLUT64Sampler, dot(halfVec, normal));
#endif

	#if _HASCOLORMAPGLOSS_
		scalar gloss = texDiffuse.a;
	#elif !_HASSTATICGLOSS_ && _HASNORMALMAP_
		scalar gloss = tanNormal.a;		
	#else
		scalar gloss = StaticGloss;
	#endif

	#if !_POINTLIGHT_
		dot3Light *= Lights[0].color;
	#endif

	specular *= gloss;
#if OBF2_TIER >= 2020 && OBF2_SM5 && !_POINTLIGHT_
	if (obf2Surf.a2 <= 0.0) specular *= OBF2_METAL_GLOSS;      // with known roughness the shape is right already
#endif

	#ifdef SHADOW_CHANNEL
		return vec4(dot3Light+specular, 1);
	#endif

#else
	vec3 dot3Light = input.DiffuseLight.rgb * 2;
	vec3 specular = input.SpecularLightOrPointFog.rgb * 2;

	#if _HASCOLORMAPGLOSS_
		vec3 gloss = texDiffuse.a;
	#else
		vec3 gloss = StaticGloss;
	#endif
	specular *= gloss;
#endif //perpixlight

#if OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_ && !_HASCOCKPIT_
	obf2ThingAsks = saturate(OBF2LodFade.w);      // 1, or 0 for the weapon in your own hands with ownBodyShadow
#endif
#if _HASSHADOW_
	scalar dirShadow = getShadowFactor(ShadowMapSampler, input.Interpolated[__SHADOWINTERPIDX]);
#if OBF2_SHARP_SUN && OBF2_SM5
#if OBF2_REALISM && !_POINTLIGHT_
	const bool obf2OldMap = OBF2_ThingStock(input.OBF2Clip);        // false: switch thingShadows answers further down
#else
	const bool obf2OldMap = true;                                    // "2026 faithful" darkens the light from all sides with this shadow too
#endif
	dirShadow = OBF2_ThingShadow(ShadowMapSampler, input.Interpolated[__SHADOWINTERPIDX], dirShadow, obf2OldMap);      // switch softShadows: no teeth at the edge
#endif
#else
	scalar dirShadow = 1.f;
#endif
#if OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_
	// Switch thingShadows, also where the game gives this thing no shadow map, for example too far away. The search costs up to three pictures, so it comes further down, when it is known whether the sun
	// gives this pixel anything. Only in "2026 faithful" a part without a hemi map needs it here: there it darkens the light from all sides too.
	#define OBF2_THINGS_LATE (OBF2_REALISM || _HASPERPIXELLIGHTING_ || _USEHEMIMAP_)
	obf2ThingSeat = 0.07;
	obf2ThingSelf = 1.0;
	#if !OBF2_THINGS_LATE
		dirShadow = OBF2_ThingPictures(dirShadow, input.OBF2Clip);
	#endif
#endif
// A thing near the camera with a normal map, a height map and a GI or environment map has 17 samplers with this one. 16 is the limit, and the thing would not be drawn at all. The sun map (switch sunMap)
// knows the houses round it better than this map of the original game, so these things go without it. Without sunMap they stand in the sun.
#if _HASSHADOWOCCLUSION_ && !(OBF2_REALISM && OBF2_SM5 && OBF2_THINGRELIEF && _HASSHADOW_ && _USEHEMIMAP_ && (_HASGIMAP_ || _HASENVMAP_))
	scalar dirOccShadow = getShadowFactor(ShadowOccluderMapSampler, input.Interpolated[__OCCSHADOWINTERPIDX]);
#else
	scalar dirOccShadow = 1.f;
#endif

#if _USEHEMIMAP_
	vec4 groundcolor	= tex2D(HemiMapSampler, input.Interpolated[__HEMINTERPIDX].xy);
 	vec3 hemicolor		= lerp(groundcolor, HemiMapSkyColor, input.Interpolated[__HEMINTERPIDX].z);
	#if _HASHEMIOCCLUSION_
		dirOccShadow = groundcolor.a;
	#endif
#elif _HASPERPIXELLIGHTING_
	scalar hemicolor = Lights[0].color.w;
#else
	//tl: by setting this to 0, hlsl will remove it from the compiled code (in an addition).
	//    for non-hemi'ed materials, a static ambient will be added to sun color in vertex shader
	const vec3 hemicolor = 0.0;
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5 && !_POINTLIGHT_
	const scalar obf2Clouds = OBF2_CloudShadeClip(input.OBF2Clip);   // cloud shadows
	#if !(OBF2_SHARP_SUN && OBF2_THINGS_LATE)
		dirShadow *= obf2Clouds;
	#endif
#endif
#if OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_
	// The colour of the sun can be darker when the vehicle stands in the shade. Take that out: the shade belongs to the sun of each pixel, and the sky stays.
#if OBF2_TIER >= 2026 && OBF2_SM5
	const scalar obf2Free = OBF2_IsNight() ? 1.0 : 1.0 / OBF2_SunHeld(Lights[0].attenuation);
#else
	const scalar obf2Free = 1.0 / OBF2_SunHeld(Lights[0].attenuation);
#endif
	#if !OBF2_REALISM
		const scalar obf2FixedShade = OBF2_IsNight() ? 1.0 : dirShadow * dirOccShadow;         // what the original game darkens the light from all sides with
	#endif
	#if _HASPERPIXELLIGHTING_
		const bool obf2Asked = any(dot3Light.rgb > 0.0) || any(specular > 0.0005);      // false: the sun gives nothing here, or less than a quarter of a step of the 255 of the screen
	#else
		const bool obf2Asked = input.DiffuseLight.w > 0.0 || any(specular * obf2Free > 0.0005);
	#endif
	if (!OBF2_IsNight()) dirOccShadow = OBF2_ThingSun(input.OBF2Clip, Lights[0].pos, dirOccShadow / obf2Free, Lights[0].specularColor.w, obf2Asked);
	#if !_HASPERPIXELLIGHTING_ && !_USEHEMIMAP_
		const scalar obf2Fixed = Lights[0].color.w;                     // light from all sides for a part without a hemi map. The vertex shader added it to the sun, but no shade takes it away
		dot3Light = input.DiffuseLight.w * 2 * Lights[0].color.rgb;
	#else
		const scalar obf2Fixed = 0.0;
	#endif
	dot3Light *= obf2Free;
	#if !_HASPERPIXELLIGHTING_
		specular *= obf2Free;           // only the vertex shader gives the highlight the colour of the sun. The highlight per pixel never had the shade in it, and became up to 1000 times too bright
	#endif
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && OBF2_THINGRELIEF
	dirOccShadow *= obf2Lit.x;       // small shadows of the relief
#endif
#if OBF2_SHARP_SUN && OBF2_SM5 && !_POINTLIGHT_ && OBF2_THINGS_LATE
	dirShadow = OBF2_ThingPicturesIf((obf2Asked || OBF2_IsNight()) && dirOccShadow > 0.0, dirShadow, input.OBF2Clip) * obf2Clouds;      // switch thingShadows: soldiers and vehicles, this one too
#endif
	// killing both spec and dot3 if we are in shadows
	dot3Light *= dirShadow * dirOccShadow;
	specular *= dirShadow * dirOccShadow;

#if _HASGIMAP_
	vec4 GI = tex2D(GIMapSampler, input.TexDiffuse);
#else
	const vec4 GI = 1;
#endif

#if OBF2_REALISM && OBF2_SM5 && !_POINTLIGHT_
	// Switch realLight. obf2More = what the light of sun and sky changes by.
	vec3 obf2Side = obf2SideOf(input.OBF2Clip);
	#if _HASPERPIXELLIGHTING_ && _HASNORMALMAP_ && !_HASCOCKPIT_
	{	// switch bumpLight. Not in a cockpit: its sun turns with it, so it does not tell where the sides look
		vec3 toSun = normalize(lightVec), toHalf = normalize(input.Interpolated[__HVECINTERPIDX].xyz);
		obf2Side = OBF2_BumpLight(input.OBF2Clip, normalize(normal), toSun, 2.0 * dot(toSun, toHalf) * toHalf - toSun, obf2Side, true);
	}
	#elif _HASPERPIXELLIGHTING_ && !_HASNORMALMAP_
		if (OBF2_BumpLightOn() && dot(normal, obf2Side) > 0.2) obf2Side = normalize(normal);
	#endif
	OBF2_UseBounceMap(input.OBF2Clip, obf2Side);
	vec3 obf2Hemi = hemicolor + obf2Fixed, obf2Stock = obf2Hemi + dot3Light.rgb;
	#if _HASPERPIXELLIGHTING_
		scalar obf2SunPart = obf2Lum(dot3Light.rgb) / max(obf2Lum(Lights[0].color.rgb) * obf2Free, 0.004);
	#else
		scalar obf2SunPart = input.DiffuseLight.w * 2 * dirShadow * dirOccShadow;
	#endif
	#if _USEHEMIMAP_
		vec3 obf2SkyOpen = HemiMapSkyColor.rgb;
		scalar obf2SkyPart = OBF2_SkyPart(groundcolor.rgb, HemiMapSkyColor, input.Interpolated[__HEMINTERPIDX].z);
		OBF2_GroundBounce(1.0 - input.Interpolated[__HEMINTERPIDX].z, groundcolor.a * saturate(2.0 * OBF2_RoofOpen(HemiMapSkyColor)));      // a = baked shadow on the ground
	#else
		vec3 obf2SkyOpen = Lights[0].color.w;
		scalar obf2SkyPart = max(OBF2_RoofOpen(HemiMapSkyColor), obf2Inside());
	#endif
	vec3 obf2Open = Lights[0].color.rgb * (obf2Free * OBF2RealLight[1].w) + obf2SkyOpen;
	#if _HASPERPIXELLIGHTING_
		#if _HASCOLORMAPGLOSS_
			OBF2_GlossUse(1.0);
		#else
			OBF2_GlossUse(texDiffuse.a);       // no gloss in the colour texture: its alpha means transparency
		#endif
		#if _HASENVMAP_
			vec3 obf2Even = OBF2_GlossEven(input.OBF2Clip, input.Interpolated[__ENVMAPINTERPIDX].xyz);
		#else
			vec3 obf2Even = obf2SideOf(input.OBF2Clip);
		#endif
		#if _USEHEMIMAP_
			scalar obf2GroundLit = groundcolor.a * saturate(2.0 * OBF2_RoofOpen(HemiMapSkyColor));
		#else
			scalar obf2GroundLit = saturate(2.0 * OBF2_RoofOpen(HemiMapSkyColor));
		#endif
		#if _USEHEMIMAP_
			const scalar obf2Up = 2.0 * input.Interpolated[__HEMINTERPIDX].z - 1.0;
		#else
			const scalar obf2Up = 0.0;
		#endif
		#if _HASENVMAP_
			const vec3 obf2Way = input.Interpolated[__ENVMAPINTERPIDX].xyz;
		#else
			const vec3 obf2Way = obf2Even;
		#endif
		OBF2_ThingMirrors(input.OBF2Clip, normal, normalize(lightVec), normalize(halfVec), obf2Up, obf2Even, obf2Surf, gloss, OBF2_RoofOpen(HemiMapSkyColor), obf2Relief, obf2GroundLit, texDiffuse.rgb, obf2Lum(obf2Open), obf2Way);      // switches skyShine, realGloss, streetMirror, localMirror
	#endif
	vec3 obf2More = OBF2_RealLight(obf2Stock, obf2SunPart, obf2SkyPart, obf2Open) - obf2Stock + obf2Fixed;
	specular *= OBF2_RealSunTint();
#endif
#if !_POINTLIGHT_ && OBF2_TIER >= 2015 && OBF2_SM5
#if OBF2_TIER >= 2026 && OBF2_SM5
	// At night the shadow of the moon takes light from all sides from a vehicle, as in the original game, and the distance takes light too. Lamps keep theirs.
	#if _HASPERPIXELLIGHTING_ && _HASNORMALMAP_ && !_HASCOCKPIT_
		OBF2_NightBumps(input.OBF2Clip, normalize(normal), vec3(0, 0, 1), normalize(lightVec), normalize(input.Interpolated[__HVECINTERPIDX].xyz));
	#elif _HASPERPIXELLIGHTING_ && !_HASNORMALMAP_
		OBF2_NightRound(input.OBF2Clip, normal, false);
	#endif
	const vec3 obf2Many = OBF2_ManyLights(input.OBF2Clip);   // many dynamic lights, 0 when off (units guess: true light units, as dot3Light)
	const scalar obf2NightPart = OBF2_NightMoon(dirShadow * dirOccShadow) * OBF2_NightAmbient(input.OBF2Clip.w);
	specular *= OBF2_NightAmbient(input.OBF2Clip.w);
	if (!OBF2_IsNight()) dot3Light.rgb += obf2Many;
#else
	dot3Light.rgb += OBF2_ManyLights(input.OBF2Clip);   // many dynamic lights, 0 when off (units guess: true light units, as dot3Light)
#endif
#endif
#if _POINTLIGHT_
	#if !_HASCOLORMAPGLOSS_
		// there is no gloss map so alpha means transparency
		outColor.rgb = dot3Light * texDiffuse.a;
	#else
		outColor.rgb = dot3Light;
	#endif
#else
	#if OBF2_REALISM && OBF2_SM5
		outColor.rgb = hemicolor + dot3Light + obf2More;
	#else
	outColor.rgb = hemicolor + dot3Light;
		#if OBF2_SHARP_SUN && OBF2_SM5
			outColor.rgb += obf2Fixed * obf2FixedShade;
		#endif
	#endif
	#if OBF2_TIER >= 2026 && OBF2_SM5
		#if OBF2_REALISM
		if (OBF2_IsNight()) outColor.rgb *= OBF2_NightSkyThing(input.OBF2Clip);      // switch backgroundLight
		#endif
		if (OBF2_IsNight()) outColor.rgb = outColor.rgb * obf2NightPart + obf2Many;
		#if OBF2_REALISM
			#if _HASPERPIXELLIGHTING_
				const scalar obf2Moon = saturate(dot(normalize(normal), normalize(lightVec)));
			#else
				const scalar obf2Moon = OBF2_MoonFacing(obf2SideOf(input.OBF2Clip));
			#endif
			outColor.rgb += OBF2Night[3].rgb * OBF2_MoonShare(input.OBF2Clip, obf2SideOf(input.OBF2Clip), obf2Moon * dirShadow * OBF2_NightAmbient(input.OBF2Clip.w));      // switch moonLight
			outColor.rgb += OBF2_NightBounce(input.OBF2Clip, OBF2_ThingRoundOr(obf2SideOf(input.OBF2Clip)), outColor.rgb, 1.0);      // night: light of the lamps from ground and walls
		#endif
	#endif
#endif

	vec4 diffuseCol = texDiffuse;
	
//#if 0	
#if _FRESNELVALUES_ && !_FORCE_1_4_SHADERS_ && !_FORCE_1_3_SHADERS_
	//tl: Will hlsl auto-distribute these into pre/vs/ps, or leave them as they are?
	scalar fres = input.Interpolated[__ENVMAPINTERPIDX].w;

	#if _HASENVMAP_
		// NOTE: eyePos.w is just a reflection scaling value. Why do we have this besides the reflectivity (gloss map)data?
		vec3 envmapColor = texCUBE(CubeMapSampler, input.Interpolated[__ENVMAPINTERPIDX].xyz);
	#if OBF2_REALISM && OBF2_SM5
		const scalar obf2Older = 1.0 - obf2GlossOn;      // switch realGloss: its mirror is in the light above (obf2More) already, in place of this picture. 1 = as without the switch
		#if _HASPERPIXELLIGHTING_
			envmapColor = OBF2_GlassSees(input.OBF2Clip, input.Interpolated[__ENVMAPINTERPIDX].xyz, obf2Even, envmapColor, outColor.rgb, obf2Open);      // switches skyMirror, streetMirror, localMirror
		#else
			envmapColor = OBF2_GlassSees(input.OBF2Clip, input.Interpolated[__ENVMAPINTERPIDX].xyz, obf2SideOf(input.OBF2Clip), envmapColor, outColor.rgb, obf2Open);
		#endif
		diffuseCol.rgb = lerp(diffuseCol, envmapColor, gloss / 4 * obf2Older);
	#else
		diffuseCol.rgb = lerp(diffuseCol, envmapColor, gloss / 4);
	#endif
	#if OBF2_TIER >= 2020 && OBF2_SM5
		// The stock reflection above stays. On top: the surroundings as lighter and darker areas (fres is 0.17 seen from the front, 1 seen from the side). Average zero.
		if (OBF2MirrorParams.x > 0.5)
		{
			vec3 obf2Dir = normalize(input.Interpolated[__ENVMAPINTERPIDX].xyz);
			scalar obf2Gloss = saturate(gloss.x);
			vec3 obf2Mirror = OBF2_METAL_REFLECTION * sqrt(obf2Gloss) * saturate(fres) * OBF2_MIRROR(CubeMapSampler, obf2Dir, obf2Gloss);
		#if OBF2_REALISM
			obf2Mirror *= (1.0 - obf2StreetSeen) * obf2Older * (OBF2_SkyIsThere() && OBF2RealLight[0].w > 0.0 ? 0.0 : 1.0);      // skyMirror: the picture above has the real clouds already
		#endif
			diffuseCol.rgb = max(diffuseCol.rgb + obf2Mirror, 0.5 * diffuseCol.rgb);
		}
	#endif
	#endif

	diffuseCol.a = lerp(diffuseCol.a, 1, fres);
#endif
//#endif

	outColor.rgb *= diffuseCol * GI;
	outColor.rgb += specular * GI;

#if _HASDOT3ALPHATEST_
	outColor.a = dot(texDiffuse.rgb, 1);
#else
	#if _HASCOLORMAPGLOSS_
		outColor.a = 1.f;
	#else
		outColor.a = diffuseCol.a;
	#endif
#endif

#if _POINTLIGHT_
	outColor.rgb *= attenuation * input.SpecularLightOrPointFog;
	outColor.a *= attenuation;
#endif

	outColor.a *= Transparency.a;
#if OBF2_SM5
	outColor.a = saturate(outColor.a);       // glass seen from inside goes over 1. A target of 8 bits stops that, a float target (openbf2.gfx.enhanced.floatScene) does not
#endif
#ifdef OBF2_GREY
	#if !_POINTLIGHT_
	outColor.rgb = OBF2_LightOnly(outColor.rgb);
	#endif
#endif
	return outColor;
}


technique Variable
{
	pass p0
	{
		VertexShader	= compile VSMODEL vs();
		PixelShader		= compile PSMODEL ps();

//#if NVIDIA && defined(PSVERSION) && PSVERSION <= 14
//		TextureTransformFlags[0] = PROJECTED;
//#endif

#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif

		AlphaTestEnable		= (AlphaTest);
		AlphaRef			= (AlphaTestRef);
#if _POINTLIGHT_
		AlphaBlendEnable	= true;
		SrcBlend			= SRCALPHA;
		DestBlend			= ONE;
		Fogenable			= false;		
#else
		AlphaBlendEnable	= ( AlphaBlendEnable );
		SrcBlend			= SRCALPHA;
		DestBlend			= INVSRCALPHA;
		ZWriteEnable		= (DepthWrite);
		Fogenable			= true;
#endif
		
	}
}
