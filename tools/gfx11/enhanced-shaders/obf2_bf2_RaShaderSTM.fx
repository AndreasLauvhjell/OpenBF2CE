// bf2ce-enhanced override of retail 1.50 (bf2) RaShaderSTM.fx: only getSpecularPixelLighting changed (tier gated). xpack variant NOT covered (see note 09).
//#define _FORCE_1_4_SHADERS_ 1

#if _FORCE_1_4_SHADERS_ || _FORCE_1_3_SHADERS_
	//#include "shaders/STM1_4.fx"

	// 1_4 settings
	// remove features
	#define _CRACK_ 		0
	#define  _PARALLAXDETAIL_ 	0
	#define  _NBASE_		0
	#define  _NDETAIL_		0
	#define  _CRACK_		0
	#define  _NCRACK_		0
	#define  _SHADOW_		0
	#define _USESPECULAR_ 		0
	#define _USEPERPIXELNORMALIZE_	0
#else
	// Quality settings.
	#if RAPATH <= 1
		#define _USEPERPIXELNORMALIZE_ 		1
	#else
		#define _USEPERPIXELNORMALIZE_ 		0
	#endif
	
	// if we want to run the same path on 1_4 we should disable this.
	#define _USERENORMALIZEDTEXTURES_ 	1
	#define _USESPECULAR_  1
	//#define USEVERTEXSPECULAR 1
#endif

#include "shaders/RaCommon.fx"
#include "shaders/OpenBF2_Tier.fxh"   // after RaCommon (RaDefines defines OBF2_SM5)
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_SM5
#include "shaders/OpenBF2_Tangent.hlsli"   // parts of a model without a tangent
#endif
#if OBF2_TIER > 2005
int OBF2_Active_bf2_RaShaderSTM = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#define OBF2_LAMPBESIDE 1       // houses: which of their surfaces keep the baked light round a lamp (OpenBF2_ManyLightsTex.hlsli)
#define OBF2_LAMPCONTACT 1      // solid surfaces: short shadows of lamps (OpenBF2_LampContact.hlsli)
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_Mirror.hlsli"
#include "shaders/OpenBF2_Surface.hlsli"
float4 OBF2SunDirection;       // from the sun to the scene, world space
#include "shaders/OpenBF2_Parallax.hlsli"
#include "shaders/OpenBF2_RoundEnds.hlsli"   // switch roundEnds
#include "shaders/OpenBF2_CloseDetail.hlsli"
#include "shaders/OpenBF2_DepthLift.hlsli"
#include "shaders/OpenBF2_SoftShadow.hlsli"
#if OBF2_SHARP_SUN && OBF2_SM5
#include "shaders/OpenBF2_LodFade.hlsli"   // switch lodFade
#endif
#if OBF2_SHARP_SUN
#include "shaders/OpenBF2_SunMap.hlsli"
#include "shaders/OpenBF2_MoonLight.hlsli"
#endif
#ifndef OBF2_SWITCHSTATE
#define OBF2_SWITCHSTATE
float4 OBF2SwitchState;        // x = 1: the contact shadow draws the corners (Geom/EnhancedTextures.cpp)
#endif
#if OBF2_REALISM
#define OBF2_REALLIGHT_WALL 1
#define OBF2_SKYSHINE 1
#define OBF2_REALGLOSS 1             // switch realGloss
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#include "shaders/OpenBF2_ObjectLight.hlsli"   // switch objectLight
#include "shaders/OpenBF2_SkyShine.hlsli"
#if !(_CRACK_ || _NCRACK_)
#define OBF2_WALLSKY 1                // switch skyMirror. Walls with cracks have no sampler left for it (16 is the limit)
#endif
#include "shaders/OpenBF2_RealGloss.hlsli"
static float obf2Joint = 1.0;  // how much of the sky and the surroundings this point of the relief sees (OBF2_ParallaxSky), 1 = as much as the flat wall
#endif
#endif
#include "shaders/RaShaderSTMCommon.fx"

#define skyNormal 	vec3(0.78,0.52,0.65)


//tl: Alias packed data indices to regular indices:
#ifdef TexBasePackedInd
	#define TexBaseInd	TexBasePackedInd
#endif
#ifdef TexDetailPackedInd
	#define TexDetailInd	TexDetailPackedInd
#endif
#ifdef TexDirtPackedInd
	#define TexDirtInd	TexDirtPackedInd
#endif
#ifdef TexCrackPackedInd
	#define TexCrackInd	TexCrackPackedInd
#endif
#ifdef TexLightMapPackedInd
	#define TexLightMapInd	TexLightMapPackedInd
#endif

#if ( _NBASE_||_NDETAIL_ || _NCRACK_ || _PARALLAXDETAIL_)
	#define PERPIXEL
#else
	#define _CRACK_  0 // We do not allow crack if we run on the non per pixel path.
#endif

#define MPSMODEL PSMODEL

struct VS_IN
{
	vec4 Pos					: POSITION;
	vec3 Normal					: NORMAL;
	vec3 Tan					: TANGENT;
	vec4 TexSets[NUM_TEXSETS]			: TEXCOORD0;
};

//
// setup interpolators
//
#ifdef PERPIXEL
	#define __LVEC_INTER 0
	#define __EYEVEC_INTER 1
	#define __TEXBASE_INTER 2
#else
	#define __LVEC_INTER 0
	#define __EYEVEC_INTER 1
	//#define __NORMAL_INTER 2
	#define __TEXBASE_INTER 2
#endif


	#define __TEXLMAP_INTER __TEXBASE_INTER + _LIGHTMAP_
#if	(_DETAIL_||_NDETAIL_||_PARALLAXDETAIL_)
	#define __TEXDETAIL_INTER __TEXLMAP_INTER + 1
#else
	#define __TEXDETAIL_INTER __TEXLMAP_INTER
#endif

#if	_SHADOW_
	#define __TEXSHADOW_INTER __TEXDETAIL_INTER+1
#else
	#define __TEXSHADOW_INTER __TEXDETAIL_INTER
#endif

#if	_DIRT_
	#define __TEXDIRT_INTER __TEXSHADOW_INTER + 1
#else
	#define __TEXDIRT_INTER __TEXSHADOW_INTER
#endif

#if	(_CRACK_||_NCRACK_)
	#define __TEXCRACK_INTER __TEXDIRT_INTER+1
#else
	#define __TEXCRACK_INTER __TEXDIRT_INTER
#endif

#define MAX_INTERPS __TEXCRACK_INTER + 1

struct VS_OUT
{
	vec4 Pos					: POSITION0;
	vec4 InvDotAndLightAtt				: COLOR0;
	vec4 ColorOrPointLightFog			: COLOR1;
	vec4 Interpolated[MAX_INTERPS]			: TEXCOORD0;
#if OBF2_TIER >= 2015 && OBF2_SM5
	float4 OBF2Clip					: TEXCOORD12;   // clip position for the many-lights path (Sm5Link varying count: first-build-day check)
#endif
	
	scalar Fog					: FOG;
};

// common vars
Light		Lights[NUM_LIGHTS];

float getBinormalFlipping(VS_IN input)
{
	// OpenBF2 (depthLift): Pos.w also holds the layers above a wall, see OpenBF2_DepthLift.hlsli. The rest of the division by 2 is the flag of the original game.
	return 1.f + (input.Pos.w - 2.f * floor(input.Pos.w * 0.5f + 0.25f)) * -2.f;
}

mat3x3 getTanBasisTranspose(VS_IN input, vec3 Normal, vec3 Tan)
{
	// Cross product to create BiNormal
	float flip = getBinormalFlipping(input);
#if OBF2_SM5
	Tan = OBF2_TangentOf(Tan, Normal);
#endif
	vec3 binormal = normalize(cross(Tan, Normal)) * flip;
	
	// calculate the objI
	return transpose(mat3x3(Tan, binormal, Normal));
}

vec3 getVectorTo(vec3 vertexPos, vec3 camPos)
{
	return camPos - vertexPos;
}

//
// common vertex shader methods
//
VS_OUT 
vsStaticMesh(VS_IN indata)
{
	VS_OUT Out = (VS_OUT)0;
 
 	// output position early
 	vec4 unpackedPos = float4(indata.Pos.xyz,1) * PosUnpack;
 	Out.Pos	= mul(unpackedPos, WorldViewProjection);
#if OBF2_TIER >= 2015 && OBF2_SM5
	Out.OBF2Clip = Out.Pos;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Pos.z -= OBF2_DepthLift(Out.Pos.w, ObjectSpaceCamPos.w, indata.Pos.w);    // OpenBF2_DepthLift.hlsli
#endif
	vec3 unpackedNormal = indata.Normal * NormalUnpack.x + NormalUnpack.y;
	#if _POINTLIGHT_
		vec3 unpackedTan = indata.Tan * NormalUnpack.x + NormalUnpack.y;
		mat3x3 objI = getTanBasisTranspose(indata, unpackedNormal, unpackedTan);
	
		Out.Interpolated[__EYEVEC_INTER].rgb = mul(getVectorTo(unpackedPos, ObjectSpaceCamPos), objI);
		Out.Interpolated[__LVEC_INTER].rgb = mul(getVectorTo(unpackedPos, Lights[0].pos), objI);

		// Transform eye pos to tangent space	
		#if (!_USEPERPIXELNORMALIZE_)
			Out.Interpolated[__EYEVEC_INTER].rgb = normalize(Out.Interpolated[__EYEVEC_INTER].rgb);
		#endif
	
		Out.InvDotAndLightAtt.b = Lights[0].attenuation;						
	#else
		#ifdef PERPIXEL
			vec3 unpackedTan = indata.Tan * NormalUnpack.x + NormalUnpack.y;
			mat3x3 objI = getTanBasisTranspose(indata, unpackedNormal, unpackedTan);
		
			Out.Interpolated[__EYEVEC_INTER].rgb = mul(getVectorTo(unpackedPos, ObjectSpaceCamPos), objI);
			Out.Interpolated[__LVEC_INTER].rgb = mul(-Lights[0].dir, objI);
			
			// Transform eye pos to tangent space	
			#if (!_USEPERPIXELNORMALIZE_)
				Out.Interpolated[__EYEVEC_INTER].rgb = normalize(Out.Interpolated[__EYEVEC_INTER].rgb);
				Out.Interpolated[__LVEC_INTER].rgb = normalize(Out.Interpolated[__LVEC_INTER].rgb);
			#endif
		
			Out.InvDotAndLightAtt.a = 1-(saturate(dot(unpackedNormal*0.2, -Lights[0].dir)));
			Out.InvDotAndLightAtt.b = Lights[0].attenuation;
		#else

			#ifdef USEVERTEXSPECULAR
				scalar ndotl = dot(-Lights[0].dir, unpackedNormal);
				scalar vdotr = dot(reflect(Lights[0].dir, unpackedNormal), normalize(getVectorTo(unpackedPos, ObjectSpaceCamPos)));
				vec4 lighting = lit(ndotl, vdotr, 32);
				//Out.Interpolated[__NORMAL_INTER].rgb = lighting.z * CEXP(StaticSpecularColor);	
			#else
				vec3 unpackedTan = indata.Tan * NormalUnpack.x + NormalUnpack.y;
				mat3x3 objI = getTanBasisTranspose(indata, unpackedNormal, unpackedTan);
			
				Out.Interpolated[__EYEVEC_INTER].rgb = mul(getVectorTo(unpackedPos, ObjectSpaceCamPos), objI);
				Out.Interpolated[__LVEC_INTER].rgb = mul(-Lights[0].dir, objI);

				//Out.Interpolated[__EYEVEC_INTER].rgb = getVectorTo(unpackedPos, ObjectSpaceCamPos);
				//Out.Interpolated[__LVEC_INTER].rgb = -Lights[0].dir;
				#if (!_USEPERPIXELNORMALIZE_)
					Out.Interpolated[__EYEVEC_INTER].rgb = normalize(Out.Interpolated[__EYEVEC_INTER].rgb);
					Out.Interpolated[__LVEC_INTER].rgb = normalize(Out.Interpolated[__LVEC_INTER].rgb);
				#endif
				
			#endif
						
			scalar invDot = 1-saturate(dot(unpackedNormal*0.2, -Lights[0].dir));
			Out.InvDotAndLightAtt.rgb = skyNormal.z * CEXP(StaticSkyColor) * invDot;
			Out.ColorOrPointLightFog.rgb =  saturate(dot(unpackedNormal, -Lights[0].dir))*CEXP(Lights[0].color);
		#endif
	#endif
	
	#if	_LIGHTMAP_
		 Out.Interpolated[__TEXLMAP_INTER].xy =  indata.TexSets[TexLightMapInd].xy * TexUnpack * abs(LightMapOffset.xy) + LightMapOffset.zw;      // negative = a page of the switch objectLight
	#endif
	
	#if	_BASE_
		Out.Interpolated[__TEXBASE_INTER].xy = indata.TexSets[TexBaseInd].xy * TexUnpack;
	#endif
	
	#if (_DETAIL_ || _NDETAIL_)
		Out.Interpolated[__TEXDETAIL_INTER].xy = indata.TexSets[TexDetailInd].xy * TexUnpack;
	#endif
	
	#if _DIRT_
		Out.Interpolated[__TEXDIRT_INTER].xy = indata.TexSets[TexDirtInd].xy * TexUnpack;
	#endif
	
	#if _CRACK_
		Out.Interpolated[__TEXCRACK_INTER].xy = indata.TexSets[TexCrackInd].xy * TexUnpack;
	#endif 
	
	#if _SHADOW_
		Out.Interpolated[__TEXSHADOW_INTER] = calcShadowProjectionExact(unpackedPos);
	#endif
	 
	 #if _POINTLIGHT_
		Out.ColorOrPointLightFog.a = OBF2_FogCorner(Out.Pos);
	#else
		Out.Fog = OBF2_FogCorner(Out.Pos);      // with radialFog in the pixel shader, see psStaticMesh
	#if OBF2_TIER >= 2026 && OBF2_SM5
		Out.ColorOrPointLightFog.a = OBF2_NightAmbient(Out.Pos.w);      // at the corners of the wall, as in the original: a long wall keeps light far away, and nobody hides better in front of it
	#endif
	#endif

	return Out;
}

#if _PARALLAXDETAIL_
float2 
calculateParallaxCoordinatesFromAlpha(vec2 inHeightTexCoords, sampler2D inHeightSampler, vec4 inScaleBias, vec3 inEyeVecNormalized)
{
	vec2 height = tex2D(inHeightSampler, inHeightTexCoords).aa;
	float2 eyeVecN = inEyeVecNormalized.xy * vec2(1,-1);
	vec4 fakeBias = vec4(FH2_HARDCODED_PARALLAX_BIAS, FH2_HARDCODED_PARALLAX_BIAS, 0.0, 0.0);
	height = height * fakeBias.xy + fakeBias.wz;
	return inHeightTexCoords + height * eyeVecN.xy;
}
#endif


// Depth from a height map (OpenBF2_Parallax.hlsli). Not for alpha tested materials: the holes of a fence or a window must stay where they are.
#if OBF2_TIER >= 2020 && OBF2_SM5 && defined(PERPIXEL) && (_NDETAIL_ || _PARALLAXDETAIL_ || _NBASE_) && !_ALPHATEST_
#define OBF2_PARALLAX 1
#if _NDETAIL_ || _PARALLAXDETAIL_
#define OBF2_HEIGHT_INTER __TEXDETAIL_INTER      // the height belongs to the normal map, so it uses the same coordinates
#else
#define OBF2_HEIGHT_INTER __TEXBASE_INTER
#endif
static float obf2Raised = 1.0;     // how much of the height map this place gets: 0 on the short ends of sandbag walls, and where its coordinates are squeezed (meshes of far houses)
static float2 obf2Dx, obf2Dy;      // size of the pixel in these coordinates before the move. Read with them: at the edge of a brick the move jumps, and the picture there would get blurred
static float2 obf2BaseDx, obf2BaseDy, obf2DirtDx, obf2DirtDy, obf2CrackDx, obf2CrackDy, obf2OwnDx, obf2OwnDy;      // the same for the other coordinates that move with the relief
static float2 obf2BaseMove = float2(0.0, 0.0);      // how far the relief moved the base picture
#define OBF2_TEX(s, uv) tex2Dgrad(s, uv, obf2Dx, obf2Dy)
#define OBF2_TEXBASE(s, uv) tex2Dgrad(s, uv, obf2BaseDx, obf2BaseDy)
#define OBF2_TEXDIRT(s, uv) tex2Dgrad(s, uv, obf2DirtDx, obf2DirtDy)
#define OBF2_TEXCRACK(s, uv) tex2Dgrad(s, uv, obf2CrackDx, obf2CrackDy)
#define OBF2_TEXOWN(s, uv) tex2Dgrad(s, uv, obf2OwnDx, obf2OwnDy)
#define OBF2_DETAIL_FOLLOWS (_DETAIL_ && !_NDETAIL_ && !_PARALLAXDETAIL_)      // the height belongs to the base texture, and the detail texture lies on the same wall

void obf2ApplyParallax(inout VS_OUT indata, float3 eye)
{
	float2 uv = indata.Interpolated[OBF2_HEIGHT_INTER].xy;
	obf2Dx = ddx(uv); obf2Dy = ddy(uv);
	obf2BaseDx = ddx(indata.Interpolated[__TEXBASE_INTER].xy); obf2BaseDy = ddy(indata.Interpolated[__TEXBASE_INTER].xy);
#if _DIRT_
	obf2DirtDx = ddx(indata.Interpolated[__TEXDIRT_INTER].xy); obf2DirtDy = ddy(indata.Interpolated[__TEXDIRT_INTER].xy);
#endif
#if _CRACK_ || _NCRACK_
	obf2CrackDx = ddx(indata.Interpolated[__TEXCRACK_INTER].xy); obf2CrackDy = ddy(indata.Interpolated[__TEXCRACK_INTER].xy);
#endif
#if OBF2_DETAIL_FOLLOWS
	obf2OwnDx = ddx(indata.Interpolated[__TEXDETAIL_INTER].xy); obf2OwnDy = ddy(indata.Interpolated[__TEXDETAIL_INTER].xy);
#endif
	if (OBF2ParallaxParams.x <= 0.0 && OBF2CloseDetail.x <= 0.0) return;
	float2 shift = float2(0.0, 0.0);
	float3 obf2Place = float3(dot(OBF2ClipToWorld[0].xyz, indata.OBF2Clip.xyw), dot(OBF2ClipToWorld[1].xyz, indata.OBF2Clip.xyw), dot(OBF2ClipToWorld[2].xyz, indata.OBF2Clip.xyw));
	float3 obf2PlaceDx = ddx(obf2Place), obf2PlaceDy = ddy(obf2Place);
	float2 obf2Full = OBF2HeightParams.xy;
#if _PARALLAXDETAIL_
	if (OBF2HeightParams.z <= 0.5) obf2Full = ParallaxScaleBias.xy;
#endif
	obf2Raised = OBF2_ParallaxSane(obf2PlaceDx, obf2PlaceDy, obf2Dx, obf2Dy, obf2Full);
#if _NDETAIL_ || _PARALLAXDETAIL_
	if (OBF2_RoundEndHere(uv.x) > 0.5) obf2Raised = 0.0;      // the flat end of a sandbag wall (switch roundEnds)
#endif
	[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5 && obf2Raised > 0.0) shift = obf2Raised * OBF2_ParallaxShift(OBF2HeightMapSampler, uv, obf2Dx, obf2Dy, OBF2HeightParams.xy, -1.0, eye);
#if _PARALLAXDETAIL_
	else if (OBF2ParallaxParams.x > 0.0 && obf2Raised > 0.0) shift = obf2Raised * OBF2_ParallaxShift(NormalMapSampler, uv, obf2Dx, obf2Dy, ParallaxScaleBias.xy, 0.5, eye);      // the height of the original game, with the depth its authors set
#endif
	[branch] if (OBF2CloseDetail.x > 0.0)      // switch closeDetail: a pulled picture gets grains that are as long as wide on the wall
		OBF2_CloseStretch(obf2PlaceDx, obf2PlaceDy, obf2Dx, obf2Dy, OBF2SurfaceRow.w);
	shift += OBF2_CloseMove(uv + shift, obf2Dx, obf2Dy, OBF2SurfaceRow.w, OBF2_CloseAmount(OBF2SurfaceParams.x > 0.5 ? OBF2SurfaceRow.x : 0.0, 1.0, 0.6));      // switch closeDetail
	[branch] if (dot(shift, shift) > 0.0)
	{
	indata.Interpolated[OBF2_HEIGHT_INTER].xy = uv + shift;
#if _BASE_ && (_NDETAIL_ || _PARALLAXDETAIL_)
	obf2BaseMove = OBF2_ParallaxFollow(shift, obf2Dx, obf2Dy, obf2BaseDx, obf2BaseDy);
	indata.Interpolated[__TEXBASE_INTER].xy += obf2BaseMove;
#endif
#if _DIRT_
	indata.Interpolated[__TEXDIRT_INTER].xy += OBF2_ParallaxFollow(shift, obf2Dx, obf2Dy, obf2DirtDx, obf2DirtDy);
#endif
#if _CRACK_ || _NCRACK_
	indata.Interpolated[__TEXCRACK_INTER].xy += OBF2_ParallaxFollow(shift, obf2Dx, obf2Dy, obf2CrackDx, obf2CrackDy);
#endif
#if OBF2_DETAIL_FOLLOWS
	indata.Interpolated[__TEXDETAIL_INTER].xy += OBF2_ParallaxFollow(shift, obf2Dx, obf2Dy, obf2OwnDx, obf2OwnDy);
#endif
	}
}
#else
#define OBF2_PARALLAX 0
#define OBF2_TEX(s, uv) tex2D(s, uv)
#define OBF2_TEXBASE(s, uv) tex2D(s, uv)
#define OBF2_TEXDIRT(s, uv) tex2D(s, uv)
#define OBF2_TEXCRACK(s, uv) tex2D(s, uv)
#define OBF2_TEXOWN(s, uv) tex2D(s, uv)
#endif

// The direction of v on this triangle, see OBF2_ParallaxSide. Part of the switch parallax.
#if OBF2_TIER >= 2020 && OBF2_SM5 && defined(PERPIXEL) && (_NDETAIL_ || _PARALLAXDETAIL_ || _NBASE_)
#define OBF2_SIDE 1
void obf2TurnSide(inout VS_OUT indata)
{
	[branch] if (OBF2ParallaxParams.x > 0.0)
	{
#if _NDETAIL_ || _PARALLAXDETAIL_
		float2 uv = indata.Interpolated[__TEXDETAIL_INTER].xy;
#else
		float2 uv = indata.Interpolated[__TEXBASE_INTER].xy;
#endif
		float3 eye = normalize(indata.Interpolated[__EYEVEC_INTER].rgb);
#if _POINTLIGHT_
		float side = OBF2_ParallaxSide(indata.OBF2Clip, uv, eye, float3(0.0, 0.0, 0.0), float3(0.0, 0.0, 0.0));      // the lamp is near: its direction in the world is not known here
#else
		float side = OBF2_ParallaxSide(indata.OBF2Clip, uv, eye, normalize(indata.Interpolated[__LVEC_INTER].rgb), -OBF2SunDirection.xyz);
#endif
		indata.Interpolated[__EYEVEC_INTER].y *= side;
		indata.Interpolated[__LVEC_INTER].y *= side;
	}
}
#else
#define OBF2_SIDE 0
#endif

vec4 
getCompositeDiffuse(VS_OUT indata, vec3 normTanEyeVec, out scalar gloss)
{
	//vec4 base, detail, dirt, crack;
	vec4 totalDiffuse = 0;
	gloss = StaticGloss;
	
#if _BASE_
	totalDiffuse = OBF2_TEXBASE(DiffuseMapSampler, indata.Interpolated[__TEXBASE_INTER].xy);
#if OBF2_PARALLAX && (_NDETAIL_ || _PARALLAXDETAIL_)
	// The base picture holds many parts side by side. At the edge of a wall the move goes over into the part beside it: a thin orange line down the corner of the sandbags on Fushe Pass. Where the colour is
	// another one than at the place of the original game, that place counts. So paint with a clear edge lies still, and only soft colours go with the relief.
	[branch] if (dot(obf2BaseMove, obf2BaseMove) > 0.0)
	{
		vec4 still = OBF2_TEXBASE(DiffuseMapSampler, indata.Interpolated[__TEXBASE_INTER].xy - obf2BaseMove);
		vec3 apart = abs(totalDiffuse.rgb - still.rgb) / max(totalDiffuse.rgb + still.rgb, 0.08);
		totalDiffuse = lerp(totalDiffuse, still, smoothstep(0.25, 0.5, max(apart.r, max(apart.g, apart.b))));
	}
#endif
#endif

#if _PARALLAXDETAIL_
	vec2 obf2DetailUv = indata.Interpolated[__TEXDETAIL_INTER].xy;
#if OBF2_PARALLAX
	if (OBF2ParallaxParams.x <= 0.0)
#endif
		obf2DetailUv = calculateParallaxCoordinatesFromAlpha(obf2DetailUv, NormalMapSampler, ParallaxScaleBias, normTanEyeVec);
	vec4 detail = OBF2_TEX(DetailMapSampler, obf2DetailUv);
#elif _DETAIL_
#if _NDETAIL_
	vec4 detail = OBF2_TEX(DetailMapSampler, indata.Interpolated[__TEXDETAIL_INTER].xy);
#else
	vec4 detail = OBF2_TEXOWN(DetailMapSampler, indata.Interpolated[__TEXDETAIL_INTER].xy);
#endif
#endif

#if (_DETAIL_|| _PARALLAXDETAIL_)
	//tl: assumes base has .a = 1 (which should be the case)
//	totalDiffuse.rgb *= detail.rgb;
	totalDiffuse *= detail;
	#if (!_ALPHATEST_)
		gloss = detail.a;
		totalDiffuse.a = Transparency.a;
	#else
		totalDiffuse.a *= Transparency.a;
	#endif
#else
	totalDiffuse.a *= Transparency.a;
#endif		

#if _DIRT_
	totalDiffuse.rgb *= OBF2_TEXDIRT(DirtMapSampler, indata.Interpolated[__TEXDIRT_INTER].xy).rgb;
#endif
		
#if _CRACK_
	vec4 crack = OBF2_TEXCRACK(CrackMapSampler, indata.Interpolated[__TEXCRACK_INTER].xy);
	totalDiffuse.rgb = lerp(totalDiffuse.rgb, crack.rgb, crack.a);
#endif
	
	return totalDiffuse;
}

vec3 reNormalize(vec3 t)
{
	return normalize(t);
	//vec3 tempVec = t;
	//return (tempVec * (1 - saturate(dot(tempVec, tempVec))) + tempVec * 2)/2;
	
	//vec3 tempVec = 0.5*(t);
	//return (tempVec * (1 - saturate(dot(tempVec, tempVec))) + tempVec * 2)/2;
	
}

// This also includes the composite gloss map
vec3 
getCompositeNormals(VS_OUT indata, vec3 normTanEyeVec)
{
	vec3 totalNormal = 0;
	
	#if	_NBASE_
		totalNormal = OBF2_TEXBASE(NormalMapSampler, indata.Interpolated[__TEXBASE_INTER].xy);
	#endif

	#if _PARALLAXDETAIL_
		vec2 obf2NormalUv = indata.Interpolated[__TEXDETAIL_INTER].xy;
	#if OBF2_PARALLAX
		if (OBF2ParallaxParams.x <= 0.0)
	#endif
			obf2NormalUv = calculateParallaxCoordinatesFromAlpha(obf2NormalUv, NormalMapSampler, ParallaxScaleBias, normTanEyeVec);
		totalNormal = OBF2_TEX(NormalMapSampler, obf2NormalUv);
	#elif _NDETAIL_
		totalNormal = OBF2_TEX(NormalMapSampler, indata.Interpolated[__TEXDETAIL_INTER].xy);
	#endif

	#if _NCRACK_
		vec4 cracknormal = OBF2_TEXCRACK(CrackNormalMapSampler, indata.Interpolated[__TEXCRACK_INTER].xy);
		scalar crackmask = OBF2_TEXCRACK(CrackMapSampler, indata.Interpolated[__TEXCRACK_INTER].xy).a;
		totalNormal = lerp(totalNormal, cracknormal.rgb, crackmask);
	#endif

	#if _USERENORMALIZEDTEXTURES_
		totalNormal.xyz = normalize(totalNormal.xyz * 2 - 1);
	#else
		totalNormal.xyz = totalNormal.xyz * 2 - 1;
	#endif

	return totalNormal;
}


vec3 
getLightmap(VS_OUT indata)
{
	#if _LIGHTMAP_
	#if OBF2_TIER >= 2020 && OBF2_SM5
		// Contact shade: more contrast in the baked sky light (blue channel; darker under roofs and in corners, a little lighter in the open). Sun (g) and lamps (r) stay.
	#if OBF2_REALISM
		float4 obf2Texel = tex2D(LightMapSampler, indata.Interpolated[__TEXLMAP_INTER].xy);
		vec3 obf2Lm = obf2Texel.rgb;
		if (LightMapOffset.x < 0.0) obf2Texel.gb = OBF2_ObjectLightEven(LightMapSampler, indata.Interpolated[__TEXLMAP_INTER].xy, obf2Texel.gb, LightMapOffset.y < 0.0);
		if (LightMapOffset.x < 0.0) obf2Lm = OBF2_ObjectLight(obf2Texel, OBF2_FlatNormal(indata.OBF2Clip));      // switch objectLight
		if (OBF2RealLight[0].w <= 0.0 && OBF2SwitchState.x < 0.5 && !OBF2_IsNight())      // OBF2_RealWall reads the light map as it is, and the contact shadow draws the corners itself
	#else
		vec3 obf2Lm = tex2D(LightMapSampler, indata.Interpolated[__TEXLMAP_INTER].xy);
		if (OBF2SwitchState.x < 0.5 && !OBF2_IsNight())
	#endif
		obf2Lm.b *= 1.0 + OBF2_WALL_SKY_DEPTH * (obf2Lm.b - OBF2_WALL_SKY_CENTRE);
		return obf2Lm;
	#else
		return  tex2D(LightMapSampler, indata.Interpolated[__TEXLMAP_INTER].xy);
	#endif
	#elif OBF2_SHARP_SUN && OBF2_SM5
	#if _DIRT_ && _CRACK_ && _NCRACK_ && _SHADOW_ && !_ALPHATEST_
		return vec3(1, OBF2_HillSun(OBF2_SunMapWorld(indata.OBF2Clip)), 1);      // the one kind of wall with 17 samplers (16 is the limit): beyond the sun map it knows the mountains, not the houses
	#else
		return vec3(1, min(OBF2_HillSun(OBF2_SunMapWorld(indata.OBF2Clip)), OBF2_FarSun(OBF2_SunMapWorld(indata.OBF2Clip), 4.0)), 1);      // no light map: it does not know the mountains (switch hillShade)
	#endif
	#else
		return vec3(1,1,1);
	#endif
}

#if OBF2_REALISM && OBF2_SM5
// Switch realLight. stock = sun and sky of the original game, without lamps. sun = N.L times the shadows, face = N.L of the flat wall without shadows.
vec3 obf2RealLight(vec3 stock, scalar sun, scalar blue, float4 clip, scalar face)
{
	vec3 sunColour = CEXP(Lights[0].color);
	vec3 skyColour = CEXP(StaticSkyColor);
	float3 flat = OBF2_FlatNormal(clip);
	OBF2_UseBounceMap(clip, flat);      // with switch bumpLight OBF2_BumpLight has the bumps already
#if _LIGHTMAP_
	obf2BakedWall = 1.0;
#endif
	return OBF2_RealWall(stock, sun, obf2BakedOpenWall(blue), flat, sunColour * OBF2RealLight[1].w + skyNormal.z * skyColour, face);
}
#endif

vec3
getDiffuseVertexLighting(vec3 lightmap, VS_OUT indata)
{
#if 	_LIGHTMAP_
	vec3 diffuse = indata.ColorOrPointLightFog.rgb;
	vec3 bumpedSky = lightmap.b * indata.InvDotAndLightAtt.rgb;
	
	// we add ambient here as well to get correct ambient for surfaces parallel to the sun
	vec3 bumpedDiff = diffuse + bumpedSky;
	diffuse = lerp(bumpedSky, bumpedDiff, lightmap.g);
#if OBF2_REALISM && OBF2_SM5
	scalar obf2Face = obf2Lum(indata.ColorOrPointLightFog.rgb) / max(obf2Lum((vec3)CEXP(Lights[0].color)), 0.004);
	diffuse = obf2RealLight(diffuse, lightmap.g * obf2Face, lightmap.b, indata.OBF2Clip, obf2Face);
#endif
#if OBF2_TIER >= 2026 && OBF2_SM5
	lightmap.r *= OBF2_NightLamps();
#endif
	diffuse += lightmap.r * SinglePointColor;
	
#else
	vec3 diffuse =	indata.ColorOrPointLightFog.rgb;
	vec3 bumpedSky = indata.InvDotAndLightAtt.rgb;

	diffuse *= lightmap.g;
	diffuse += bumpedSky;
#if OBF2_REALISM && OBF2_SM5
	scalar obf2Face = obf2Lum(indata.ColorOrPointLightFog.rgb) / max(obf2Lum((vec3)CEXP(Lights[0].color)), 0.004);
	diffuse = obf2RealLight(diffuse, lightmap.g * obf2Face, lightmap.b, indata.OBF2Clip, obf2Face);
#endif
#endif

	return diffuse;
}


#if OBF2_REALISM && OBF2_SM5
// A normal map tilts most of its pixels away from the wall, and the relief throws small shadows. Both took light away from the whole wall: the sunny side of a wall of sandbags had 0.59 of the light of open
// ground where the traced one has 0.79. The relief moves light, it does not eat it, so its mean goes back: the smallest level of a normal map holds the mean of its normals, that of a height map its mean
// share of open sky. A flat texture gives 1.
scalar obf2SunKept(VS_OUT indata)
{
	scalar kept = 1.0;
#if _NDETAIL_ || _PARALLAXDETAIL_
	vec3 mean = tex2Dlod(NormalMapSampler, vec4(indata.Interpolated[__TEXDETAIL_INTER].xy, 0, 12)).xyz * 2 - 1;
	kept = clamp(mean.z, 0.7, 1.0);
#elif _NBASE_
	vec3 mean = tex2Dlod(NormalMapSampler, vec4(indata.Interpolated[__TEXBASE_INTER].xy, 0, 12)).xyz * 2 - 1;
	kept = clamp(mean.z, 0.7, 1.0);
#endif
#if OBF2_PARALLAX
	[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2ParallaxParams.y > 0.0 && OBF2HeightParams.z > 0.5)
	{
		obf2Deeper = max(OBF2HeightParams.z, 1.0);
		scalar open = tex2Dlod(OBF2HeightMapSampler, vec4(indata.Interpolated[OBF2_HEIGHT_INTER].xy, 0, 12)).g;
		if (open > 0.02) kept *= lerp(1.0, saturate(obf2OpenOf(open)), 0.5 * obf2Raised);      // where the relief is off (short ends of sandbag walls) it takes no light either
	}
#endif
	return min(1.0 / kept, 1.4);
}
#endif

vec3 
getDiffusePixelLighting(vec3 lightmap, vec3 compNormals, vec3 normalizedLightVec, VS_OUT indata)
{
	vec3 diffuse = saturate(dot(compNormals, normalizedLightVec)) * CEXP(Lights[0].color);
	//pre-calc: lightmap.b *= invDot
	vec3 bumpedSky = lightmap.b * dot(compNormals, skyNormal) * CEXP(StaticSkyColor);
#if OBF2_REALISM && OBF2_SM5
	bumpedSky *= obf2Joint;
#endif
	diffuse = bumpedSky + diffuse*lightmap.g;
#if OBF2_REALISM && OBF2_SM5
	// The ribs of corrugated iron and the joints of bricks show in the shade too: the original game gives the light of the sky a direction on the bumps, and so do we, a little softer.
	obf2Relief = lerp(1.0, clamp(dot(compNormals, skyNormal) / skyNormal.z, 0.2, 1.8), OBF2_REAL_RELIEF);
	// Switch bumpLight: not from the top of the texture as there, but from where it really comes.
	OBF2_BumpLight(indata.OBF2Clip, normalize(compNormals), normalize(normalizedLightVec), normalize(indata.Interpolated[__EYEVEC_INTER].rgb), OBF2_FlatNormal(indata.OBF2Clip), false);
	obf2Relief = lerp(obf2Relief, 1.0, obf2FineShare) * obf2Joint;
	scalar obf2Face = saturate(normalizedLightVec.z);
	obf2FlatSun = lightmap.g * obf2Face;
	obf2FlatStock = obf2Lum(lightmap.b * skyNormal.z * CEXP(StaticSkyColor) + obf2FlatSun * CEXP(Lights[0].color));
	diffuse = obf2RealLight(diffuse, lightmap.g * saturate(dot(compNormals, normalizedLightVec)) * obf2SunKept(indata), lightmap.b, indata.OBF2Clip, obf2Face);
#endif

#if OBF2_TIER >= 2026 && OBF2_SM5
	lightmap.r *= OBF2_NightLamps();
#endif
	diffuse += lightmap.r * CEXP(SinglePointColor); //tl: Jonas, disable once we know which materials are actually affected.
	
	return diffuse;
}

#if OBF2_TIER >= 2020 && OBF2_SM5
static OBF2Surface obf2Surf = (OBF2Surface)0;     // roughness and metal of this pixel, set once in obf2WallColour. All 0 = the highlight as before
#endif

scalar 
getSpecularPixelLighting(vec3 lightmap, vec3 compNormals, vec3 normalizedLightVec, vec3 eyeVec, scalar gloss)
{
	vec3 halfVec = normalize(normalizedLightVec + eyeVec);
	scalar specular = saturate(dot(compNormals.xyz, halfVec));

	// todo dep texlookup for spec
	specular = pow(specular, 32);
	
#if OBF2_TIER >= 2020 && OBF2_SM5
	// GGX (Trowbridge-Reitz) lobe in place of the pow(nh, 32) lobe, normalised to 1.0 at nh = 1 so the peak equals the retail peak and only the tail
	// changes (longer, softer). alpha^2 = 0.0576 (alpha 0.24) corresponds to the retail exponent of about 32. [CHOSEN] Uses the halfVec above.
	// With known roughness (OpenBF2_Surface.hlsli) the shape follows it.
	specular = OBF2_SurfaceLobe(saturate(dot(compNormals.xyz, halfVec)), 0.0576, obf2Surf);
#endif
#if OBF2_TIER >= 2010
	// Schlick-style grazing boost: 1 at normal incidence (so head-on surfaces keep the retail value), up to 1 + K at grazing angles.
	// Only a multiplier on the existing specular term, which is already masked by the sun shadow below. [CHOSEN K]
	{
		scalar obf2Facing = 1.0 - saturate(dot(compNormals.xyz, eyeVec));
		scalar obf2F2 = obf2Facing * obf2Facing;
	#if OBF2_TIER >= 2020 && OBF2_SM5
		obf2F2 *= sqrt(saturate(1.0 - obf2Surf.metal));   // metal is strong from the front already
	#endif
	#if OBF2_TIER >= 2020 && OBF2_SM5
		if (obf2Surf.a2 <= 0.0)      // with known roughness the shape is right already
	#endif
		specular *= OBF2_WALL_GLOSS * (1.0 + OBF2_WALL_GRAZING * obf2F2 * obf2F2);
	}
#endif

	// mask
	specular *= lightmap.g * gloss;
		
	return specular;
}


vec3
getPointPixelLighting(VS_OUT indata, vec3 compNormal, vec3 normLightVec, vec3 normEyeVec, scalar gloss)
{
	vec3 pointDiff = saturate(dot(compNormal.xyz, normLightVec)) * Lights[0].color;
	vec3 lightPos = indata.Interpolated[__LVEC_INTER].rgb;
	scalar sat = 1.0 - saturate(dot(lightPos, lightPos) * indata.InvDotAndLightAtt.b);

	#if _USESPECULAR_
		scalar specular = getSpecularPixelLighting(1, compNormal, normLightVec, normEyeVec, gloss);
		pointDiff += specular * CEXP(StaticSpecularColor);
	#endif

	return saturate(pointDiff * sat * indata.ColorOrPointLightFog.a * OBF2_FogLeft(indata.OBF2Clip));
}



vec4 
obf2WallColour(VS_OUT indata)
{
//scalar x = 0.5;
//return vec4(x,x,x,1);
//return 1;
#if _FINDSHADER_
	return vec4(1,1,0.4,1);
#endif

	scalar gloss;
	vec4 FinalColor;
#if OBF2_SIDE
	obf2TurnSide(indata);
#endif

#if _POINTLIGHT_
	#if _FORCE_1_4_SHADERS_
		// precaution.
		return 0;
	#endif
	#if OBF2_TIER >= 2015 && OBF2_SM5
		if (OBF2_ManyLightsOn()) return 0;   // the many-lights path lights this light already (no double lighting)
	#endif
	vec3 normEyeVec = indata.Interpolated[__EYEVEC_INTER].rgb;
	vec3 normLightVec = indata.Interpolated[__LVEC_INTER].rgb;
	
	#if	_USEPERPIXELNORMALIZE_	
		normEyeVec = normalize(normEyeVec);
	#endif
	
	// here we must do it since we upload the unnormalized lightvec
	#if	_USEPERPIXELNORMALIZE_	
		normLightVec = normalize(normLightVec);
	#endif
	#if OBF2_PARALLAX
		obf2ApplyParallax(indata, normalize(normEyeVec));
	#endif
	FinalColor = getCompositeDiffuse(indata, normEyeVec, gloss);
	
	#ifdef PERPIXEL
		vec3 compNormals = getCompositeNormals(indata, normEyeVec);
	#else
		vec3 compNormals = vec3(0,0,1);
	#endif
	
	vec3 diffuse = getPointPixelLighting(indata, compNormals, normLightVec, normEyeVec, gloss);
	
	FinalColor.rgb = 2*(FinalColor * diffuse);
	
	return FinalColor;
#else	//if _POINTLIGHT_

	#ifdef PERPIXEL
		vec3 normEyeVec = indata.Interpolated[__EYEVEC_INTER].rgb;
		#if	_USEPERPIXELNORMALIZE_	
			normEyeVec = normalize(normEyeVec);
		#endif
		
		vec3 normLightVec = indata.Interpolated[__LVEC_INTER].rgb;
		#if	_USEPERPIXELNORMALIZE_	
			normLightVec = normalize(normLightVec);
		#endif
			
		#if OBF2_PARALLAX
			obf2ApplyParallax(indata, normalize(normEyeVec));
		#endif
		FinalColor = getCompositeDiffuse(indata, normEyeVec, gloss);
		
		#ifdef	DIFFUSE_CHANNEL
			return float4(FinalColor.rgb,1);
		#endif
		
		vec3 compNormals = getCompositeNormals(indata, normEyeVec);
		
		
		// directional light + lightmap etc	
		vec3 lightmap = getLightmap(indata);
#if OBF2_TIER >= 2026 && OBF2_SM5
	#if !_LIGHTMAP_
		if (OBF2_IsNight()) lightmap = vec3(0, 1, 1);      // no light map: no baked lamp
	#endif
		scalar obf2Moon = OBF2_NightBefore(lightmap);      // green is no sun at night
	#if OBF2_REALISM
		lightmap.b = OBF2_NightSkyWall(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), lightmap.b);      // switch backgroundLight
	#endif
#endif
#if OBF2_SHARP_SUN
		lightmap.g = OBF2_SunMapOver(lightmap.g, OBF2_SunMapWorld(indata.OBF2Clip), OBF2_SunMapNormal(indata.OBF2Clip), OBF2_SunMapSpan(OBF2_SunMapWorld(indata.OBF2Clip)));      // switch sunMap
#endif
#if OBF2_REALISM && OBF2_SM5
		scalar obf2Baked = lightmap.g;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
		[branch] if (lightmap.g > 0.0) lightmap.g *= OBF2_CloudShadeClip(indata.OBF2Clip);   // cloud shadows: g is the baked sunlight
#endif
#if OBF2_PARALLAX && OBF2_REALISM
		// Small shadows of the relief: in the joints between bricks, behind the folds of sandbags.
		[branch] if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5)
		{
			obf2Deeper = max(OBF2HeightParams.z, 1.0);
			obf2Joint = lerp(1.0, OBF2_ParallaxSky(OBF2HeightMapSampler, indata.Interpolated[OBF2_HEIGHT_INTER].xy, obf2Dx, obf2Dy, OBF2HeightParams.xy), obf2Raised);
			[branch] if (lightmap.g * obf2Raised > 0.004 && !OBF2_IsNight()) lightmap.g *= lerp(1.0, OBF2_ParallaxSunFrom(OBF2HeightMapSampler, indata.Interpolated[OBF2_HEIGHT_INTER].xy, obf2Dx, obf2Dy, OBF2HeightParams.xy, normalize(normLightVec), obf2HeightHere), obf2Raised);      // OBF2_ParallaxSky has read the height here
		}
#endif
		
		#if _SHADOW_
#if OBF2_REALISM && OBF2_SM5
			{	// The light map and the moving shadow map both hold the shadow of a house: the darker one counts, not the product of the two.
				scalar obf2Moving;
				if (OBF2SoftShadowParams.x > 0.0) obf2Moving = OBF2_SoftShadowOf(OBF2_ThingStock(indata.OBF2Clip) ? lightmap.g : 0.0, ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], ShadowTrapMat, ShadowProjMat, indata.OBF2Clip);   // openbf2.gfx.enhanced.softShadows
				else obf2Moving = getShadowFactorExact(ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], 3).x;
#if OBF2_SHARP_SUN
				obf2Moving = OBF2_ThingPicturesIn(lightmap.g, obf2Moving, indata.OBF2Clip);       // switch thingShadows
#endif
				lightmap.g *= min(obf2Baked, obf2Moving) / max(obf2Baked, 0.004);
			}
#else
#if OBF2_TIER >= 2020 && OBF2_SM5
			if (OBF2SoftShadowParams.x > 0.0)   // openbf2.gfx.enhanced.softShadows
				lightmap.g *= OBF2_SoftShadowOf(lightmap.g, ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], ShadowTrapMat, ShadowProjMat, indata.OBF2Clip);
			else
#endif
			lightmap.g *= getShadowFactorExact(ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], 3);
#endif
#elif OBF2_REALISM && OBF2_SHARP_SUN && OBF2_SM5
			{	// The game gives a house the moving shadow map only when it finds a thing close by. The shadow of a helicopter with a low sun falls on a house far from it, and the ground beside has it.
				scalar obf2Moving = OBF2_ThingPicturesIn(lightmap.g, 1.0, indata.OBF2Clip);       // switch thingShadows
				lightmap.g *= min(obf2Baked, obf2Moving) / max(obf2Baked, 0.004);
			}
		#endif
#if OBF2_TIER >= 2026 && OBF2_SM5
		OBF2_NightAfterFar(lightmap, obf2Moon, indata.ColorOrPointLightFog.a);
#endif
	
#if OBF2_TIER >= 2020 && OBF2_SM5
		// Steeper bumps in the light of sun and sky. Slopes average to 0 over a normal map and z is kept, so the average brightness of the wall stays. Slopes that are
		// steep already (0.5 and more) stay as they are. Bumps and cavity end where a pixel covers 4 texels of a 512 texture: the joints of a brick wall 30 m away are then smaller
		// than a pixel and gave hard dark lines.
	#if _NDETAIL_ || _PARALLAXDETAIL_
		vec2 obf2BumpUv = indata.Interpolated[__TEXDETAIL_INTER].xy * 512.0;
	#else
		vec2 obf2BumpUv = indata.Interpolated[__TEXBASE_INTER].xy * 512.0;
	#endif
	#if OBF2_PARALLAX
		scalar obf2Close = saturate(1.0 - 0.5 * log2(max(512.0 * max(length(obf2Dx), length(obf2Dy)), 1.0)));      // before the move: the same value without its jumps
	#else
		scalar obf2Close = saturate(1.0 - 0.5 * log2(max(max(length(ddx(obf2BumpUv)), length(ddy(obf2BumpUv))), 1.0)));
	#endif
		// All that needs the normal, the gloss and the size of the pixel comes before the mirrors and the lamps: their searches hold many values, and each one more that has to wait beside them takes room for other pixels away.
		scalar obf2Slope = length(compNormals.xy);
	#if _USESPECULAR_
		scalar obf2Specular = 0.0;
	#endif
		scalar obf2Bumps = 1.0;
	#if OBF2_PARALLAX
		if (OBF2ParallaxParams.x > 0.0 && OBF2HeightParams.z > 0.5) obf2Bumps = 0.0;      // the height map gives the depth: no stronger bumps and no dark slopes on top
	#endif
	#if _DETAIL_ || _PARALLAXDETAIL_
		obf2Surf = OBF2_ReadSurface(indata.Interpolated[__TEXDETAIL_INTER].xy, compNormals);
	#else
		obf2Surf = OBF2_ReadSurface(indata.Interpolated[__TEXBASE_INTER].xy, compNormals);
	#endif
	{	// Switch specularAA. Before the gloss picture, which moves the roughness only
		scalar obf2Calm = OBF2_SpecTurn(normalize(compNormals) - normalize(normLightVec + normEyeVec));
	#if OBF2_PARALLAX && (_NDETAIL_ || _PARALLAXDETAIL_)
		obf2Calm = max(obf2Calm, OBF2_SpecBumps(NormalMapSampler, indata.Interpolated[__TEXDETAIL_INTER].xy, obf2Dx, obf2Dy, OBF2SurfaceRow.w));
	#elif _NDETAIL_ || _PARALLAXDETAIL_
		obf2Calm = max(obf2Calm, OBF2_SpecBumps(NormalMapSampler, indata.Interpolated[__TEXDETAIL_INTER].xy, ddx(indata.Interpolated[__TEXDETAIL_INTER].xy), ddy(indata.Interpolated[__TEXDETAIL_INTER].xy), OBF2SurfaceRow.w));
	#elif _NBASE_
		obf2Calm = max(obf2Calm, OBF2_SpecBumps(NormalMapSampler, indata.Interpolated[__TEXBASE_INTER].xy, ddx(indata.Interpolated[__TEXBASE_INTER].xy), ddy(indata.Interpolated[__TEXBASE_INTER].xy), OBF2SurfaceRow.w));
	#endif
		OBF2_SurfaceCalm(obf2Surf, obf2Calm);
	}
	#if OBF2_REALISM
		// Switch realGloss: one mirror by roughness and metal. The smallest mip level of the texture with the gloss holds its mean.
		#if (_DETAIL_ || _PARALLAXDETAIL_) && !_ALPHATEST_
			OBF2_GlossRough(obf2Surf, gloss, OBF2SurfaceParams.w > 0.0 ? tex2Dlod(DetailMapSampler, vec4(indata.Interpolated[__TEXDETAIL_INTER].xy, 0, 12)).a : gloss);
		#endif
		OBF2_RoofRough(obf2Surf, OBF2_FlatNormal(indata.OBF2Clip).y);
	#endif
		OBF2_SurfaceRust(obf2Surf, FinalColor.rgb);
	#if _USESPECULAR_
		[branch] if (lightmap.g * gloss > 0.0) obf2Specular = getSpecularPixelLighting(lightmap, compNormals, normLightVec, normEyeVec, gloss);
	#endif
		vec3 obf2Bump = vec3(compNormals.xy * (1.0 + (OBF2_WALL_BUMP - 1.0) * obf2Bumps * obf2Close * saturate(1.0 - 2.0 * obf2Slope)), compNormals.z);
	#if OBF2_PARALLAX
		scalar obf2Rough = OBF2_CloseAmount(OBF2SurfaceParams.x > 0.5 ? OBF2SurfaceRow.x : 0.0, gloss, 0.6);
		obf2Bump.xy -= obf2Grain.yz * (OBF2_CLOSE_WALL * obf2Rough);
		scalar obf2Tone = OBF2_CloseTone(obf2Rough);
	#endif
	#if (_NDETAIL_ || _PARALLAXDETAIL_) && !_ALPHATEST_
	#if OBF2_PARALLAX
		float2 obf2EndDx = obf2Dx, obf2EndDy = obf2Dy;
	#else
		float2 obf2EndDx = ddx(indata.Interpolated[__TEXDETAIL_INTER].xy), obf2EndDy = ddy(indata.Interpolated[__TEXDETAIL_INTER].xy);
	#endif
		float obf2EndDet = obf2EndDx.x * obf2EndDy.y - obf2EndDx.y * obf2EndDy.x;
		float3 obf2SunPerU = abs(obf2EndDet) > 1e-14 ? (ddx(indata.Interpolated[__LVEC_INTER].rgb) * obf2EndDy.y - ddy(indata.Interpolated[__LVEC_INTER].rgb) * obf2EndDx.y) / obf2EndDet : float3(0.0, 0.0, 0.0);
		scalar obf2Round = OBF2_RoundEnd(indata.Interpolated[__TEXDETAIL_INTER].x, normLightVec, obf2SunPerU, obf2Bump);      // switch roundEnds
	#endif
		scalar obf2Cavity = 1.0 - clamp(OBF2_WALL_CAVITY * obf2Bumps * obf2Close * (obf2Slope - 0.04), -0.04, 0.12);
	#if OBF2_REALISM
		OBF2_GlossUse(1.0);
	#if _ALPHATEST_
		// Wire fences, gratings, railings: a wire is round and not a pane, so it does not get lighter when the fence is seen along its length, and it mirrors all round it. As a pane its wire shone blue and white from the sky.
		const scalar obf2Across = 0.6, obf2Turned = 1.0;
	#else
		scalar obf2Across = saturate(dot(compNormals, normEyeVec)), obf2Turned = obf2Slope;
	#endif
		OBF2_WallMirrors(indata.OBF2Clip, obf2Across, obf2Turned, OBF2_FlatNormal(indata.OBF2Clip), obf2Surf, gloss, lightmap.b, lightmap.g, FinalColor.rgb, obf2Lum(CEXP(Lights[0].color) * OBF2RealLight[1].w + skyNormal.z * CEXP(StaticSkyColor)));      // switches realGloss, skyShine, streetMirror, localMirror
	#endif
	#if OBF2_PARALLAX
		FinalColor.rgb *= obf2Tone;
	#endif
		vec3 diffuse = getDiffusePixelLighting(lightmap, obf2Bump, normLightVec, indata);
	#if (_NDETAIL_ || _PARALLAXDETAIL_) && !_ALPHATEST_
		diffuse *= obf2Round;
	#endif
#else
		vec3 diffuse = getDiffusePixelLighting(lightmap, compNormals.rgb, normLightVec, indata);
#endif
			
		#ifdef	SHADOW_CHANNEL		
			return float4(diffuse,1);
		#endif
		
#if OBF2_TIER >= 2015 && OBF2_SM5
	#if _LIGHTMAP_
		obf2LampsBaked = 1.0;
	#endif
	#if OBF2_REALISM
		OBF2_NightWallBumps(indata.OBF2Clip, normalize(obf2Bump), normalize(normLightVec), normalize(normEyeVec), OBF2SunDirection.xyz, OBF2_FlatNormal(indata.OBF2Clip));      // switch bumpLight at night
	#endif
		diffuse += 0.5 * OBF2_ManyLights(indata.OBF2Clip);   // many dynamic lights, 0 when off (units guess: final = 2*albedo*diffuse)
	#if OBF2_TIER >= 2026 && _LIGHTMAP_
		diffuse = OBF2_NightMoving(diffuse, lightmap.r, OBF2_NightLamps() * SinglePointColor.rgb);
		diffuse = max(diffuse - obf2LampsTaken * (1.0 - obf2LampsHere * smoothstep(0.5, 0.8, lightmap.r)) * lightmap.r * SinglePointColor.rgb, 0.0);      // switch lampDirection: the lamp lights the wall itself. Its glass, and the bright spot on the wall beside it, keep their baked light
	#endif
	#if OBF2_REALISM
		diffuse += 0.5 * OBF2Night[3].rgb * OBF2_MoonShare(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), OBF2_MoonFacing(OBF2_FlatNormal(indata.OBF2Clip)) * lightmap.g * obf2NightMoonSeen);      // switch moonLight
		diffuse += OBF2_NightBounce(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), diffuse, 0.5);      // night: light of the lamps from ground and walls
	#endif
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
		vec3 obf2Albedo = FinalColor.rgb;
#endif
		FinalColor.rgb *= 2 * diffuse;
		
#if OBF2_TIER >= 2020 && OBF2_SM5
		// Cavity: slopes a little darker, flat parts a little lighter, around the average slope of the stock normal maps (0.04). This is NOT contact occlusion between
		// objects (that needs the depth of the scene).
		FinalColor.rgb *= obf2Cavity;
#endif
		
		#if _USESPECULAR_
		#if OBF2_TIER >= 2020 && OBF2_SM5
			scalar specular = obf2Specular;
		#else
			scalar specular = 0.0;
			[branch] if (lightmap.g * gloss > 0.0) specular = getSpecularPixelLighting(lightmap, compNormals, normLightVec, normEyeVec, gloss);
		#endif
			#if OBF2_REALISM && OBF2_SM5
				FinalColor.rgb += specular * CEXP(StaticSpecularColor) * OBF2_SurfaceTint(obf2Albedo, obf2Surf) * OBF2_RealSunTint();
			#elif OBF2_TIER >= 2020 && OBF2_SM5
				FinalColor.rgb += specular * CEXP(StaticSpecularColor) * OBF2_SurfaceTint(obf2Albedo, obf2Surf);
			#else
				FinalColor.rgb += specular * CEXP(StaticSpecularColor);
			#endif
		#endif
#if OBF2_TIER >= 2020 && OBF2_SM5 && !OBF2_REALISM
		// Windows and metal show the surroundings as lighter and darker areas. Average zero, see OpenBF2_Mirror.hlsli. In "2026 realistic" the pictures of the level (switch localMirror) have the place of this map.
		vec3 obf2Mirrored = OBF2_WallMirror(indata.OBF2Clip, gloss, saturate(1.25 * lightmap.b));
		FinalColor.rgb = max(FinalColor.rgb + obf2Mirrored, 0.5 * FinalColor.rgb);
#endif
		
	#else //if PERPIXEL
	
		FinalColor = getCompositeDiffuse(indata, 0, gloss);

		#ifdef	DIFFUSE_CHANNEL
			return float4(FinalColor.rgb,1);
		#endif
		
		vec3 lightmap = getLightmap(indata);
#if OBF2_TIER >= 2026 && OBF2_SM5
	#if !_LIGHTMAP_
		if (OBF2_IsNight()) lightmap = vec3(0, 1, 1);      // no light map: no baked lamp
	#endif
		scalar obf2Moon = OBF2_NightBefore(lightmap);      // green is no sun at night
	#if OBF2_REALISM
		lightmap.b = OBF2_NightSkyWall(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), lightmap.b);      // switch backgroundLight
	#endif
#endif
#if OBF2_SHARP_SUN
		lightmap.g = OBF2_SunMapOver(lightmap.g, OBF2_SunMapWorld(indata.OBF2Clip), OBF2_SunMapNormal(indata.OBF2Clip), OBF2_SunMapSpan(OBF2_SunMapWorld(indata.OBF2Clip)));      // switch sunMap
#endif
#if OBF2_REALISM && OBF2_SM5
		scalar obf2Baked = lightmap.g;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
		[branch] if (lightmap.g > 0.0) lightmap.g *= OBF2_CloudShadeClip(indata.OBF2Clip);   // cloud shadows: g is the baked sunlight
#endif
	
		#if _SHADOW_
#if OBF2_REALISM && OBF2_SM5
			{	// The light map and the moving shadow map both hold the shadow of a house: the darker one counts, not the product of the two.
				scalar obf2Moving;
				if (OBF2SoftShadowParams.x > 0.0) obf2Moving = OBF2_SoftShadowOf(OBF2_ThingStock(indata.OBF2Clip) ? lightmap.g : 0.0, ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], ShadowTrapMat, ShadowProjMat, indata.OBF2Clip);   // openbf2.gfx.enhanced.softShadows
				else obf2Moving = getShadowFactor(ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], 3).x;
#if OBF2_SHARP_SUN
				obf2Moving = OBF2_ThingPicturesIn(lightmap.g, obf2Moving, indata.OBF2Clip);       // switch thingShadows
#endif
				lightmap.g *= min(obf2Baked, obf2Moving) / max(obf2Baked, 0.004);
			}
#else
#if OBF2_TIER >= 2020 && OBF2_SM5
			if (OBF2SoftShadowParams.x > 0.0)   // openbf2.gfx.enhanced.softShadows
				lightmap.g *= OBF2_SoftShadowOf(lightmap.g, ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], ShadowTrapMat, ShadowProjMat, indata.OBF2Clip);
			else
#endif
			lightmap.g *= getShadowFactor(ShadowMapSampler, indata.Interpolated[__TEXSHADOW_INTER], 3);		
#endif
#elif OBF2_REALISM && OBF2_SHARP_SUN && OBF2_SM5
			{	// The game gives a house the moving shadow map only when it finds a thing close by. The shadow of a helicopter with a low sun falls on a house far from it, and the ground beside has it.
				scalar obf2Moving = OBF2_ThingPicturesIn(lightmap.g, 1.0, indata.OBF2Clip);       // switch thingShadows
				lightmap.g *= min(obf2Baked, obf2Moving) / max(obf2Baked, 0.004);
			}
		#endif
#if OBF2_TIER >= 2026 && OBF2_SM5
		OBF2_NightAfterFar(lightmap, obf2Moon, indata.ColorOrPointLightFog.a);
#endif

#if OBF2_REALISM && OBF2_SM5
		OBF2_WallShine(indata.OBF2Clip, -1.0, obf2Surf, lightmap.b, 2.0 * FinalColor.rgb);      // switch skyShine
#endif
		vec3 diffuse = getDiffuseVertexLighting(lightmap, indata);

		#ifdef	SHADOW_CHANNEL		
			return float4(diffuse,1);
		#endif

#if OBF2_TIER >= 2015 && OBF2_SM5
	#if _LIGHTMAP_
		obf2LampsBaked = 1.0;
	#endif
		diffuse += 0.5 * OBF2_ManyLights(indata.OBF2Clip);   // many dynamic lights, 0 when off (units guess: final = 2*albedo*diffuse)
	#if OBF2_TIER >= 2026 && _LIGHTMAP_
		diffuse = OBF2_NightMoving(diffuse, lightmap.r, OBF2_NightLamps() * SinglePointColor.rgb);
		diffuse = max(diffuse - obf2LampsTaken * (1.0 - obf2LampsHere * smoothstep(0.5, 0.8, lightmap.r)) * lightmap.r * SinglePointColor.rgb, 0.0);      // switch lampDirection: the lamp lights the wall itself. Its glass, and the bright spot on the wall beside it, keep their baked light
	#endif
	#if OBF2_REALISM
		diffuse += 0.5 * OBF2Night[3].rgb * OBF2_MoonShare(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), OBF2_MoonFacing(OBF2_FlatNormal(indata.OBF2Clip)) * lightmap.g * obf2NightMoonSeen);      // switch moonLight
		diffuse += OBF2_NightBounce(indata.OBF2Clip, OBF2_FlatNormal(indata.OBF2Clip), diffuse, 0.5);      // night: light of the lamps from ground and walls
	#endif
#endif
		FinalColor.rgb *= 2 * diffuse;

#if !_FORCE_1_3_SHADERS_
		#if _USESPECULAR_
			#ifdef USEVERTEXSPECULAR			
				FinalColor.rgb += indata.Interpolated[__NORMAL_INTER].rgb;
			#else
				vec3 normEyeVec = indata.Interpolated[__EYEVEC_INTER].rgb;
				#if	_USEPERPIXELNORMALIZE_	
					normEyeVec = normalize(normEyeVec);
				#endif
				vec3 normLightVec = indata.Interpolated[__LVEC_INTER].rgb;
			
				//scalar specular = getSpecularPixelLighting(lightmap, vec4(normalize(indata.Interpolated[__NORMAL_INTER].rgb), StaticGloss), normLightVec, normEyeVec);
				scalar specular = getSpecularPixelLighting(lightmap, vec4(0.f,0.f,1.f, StaticGloss), normLightVec, normEyeVec, gloss);
				FinalColor.rgb += specular * CEXP(StaticSpecularColor);
			#endif
		#endif //if _USESPECULAR_
	#endif //if PERPIXEL
#endif
#endif //if _POINTLIGHT_

	return FinalColor;
};

vec4 psStaticMesh(VS_OUT indata) : COLOR
{
#if OBF2_SHARP_SUN && OBF2_SM5
	OBF2_LodFadeCut(indata.OBF2Clip, OBF2SoftShadowParams.zw);      // switch lodFade
#endif
	vec4 colour = obf2WallColour(indata);
#if !_POINTLIGHT_
	colour.rgb = OBF2_FogHere(colour.rgb, indata.OBF2Clip);      // switch radialFog
#ifdef OBF2_GREY
	colour.rgb = OBF2_LightOnly(colour.rgb);
#endif
#endif
	return colour;
}

technique defaultTechnique
{
	pass P0
	{
		vertexShader	= compile vs_1_1 vsStaticMesh();
		pixelShader		= compile MPSMODEL psStaticMesh();

		ZFunc = LESS;

// In wait of NV driver hack...
//#if NVIDIA && defined(PSVERSION) && PSVERSION <= 14
//		TextureTransformFlags[0] = PROJECTED;
//#endif

#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif

#if _POINTLIGHT_
		ZFunc			= LessEqual;
		AlphaBlendEnable= true;
		SrcBlend		= ONE;
		DestBlend		= ONE;
		fogenable		= false;
#else
		fogenable		= true;
#endif
		AlphaTestEnable = < AlphaTest >;
		AlphaRef = 127; // temporary hack by johan because "m_shaderSettings.m_alphaTestRef = 127" somehow doesn't work
	}
}
//#endif
