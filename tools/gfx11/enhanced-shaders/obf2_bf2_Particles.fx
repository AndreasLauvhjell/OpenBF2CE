#line 2 "Particles.fx"
// bf2ce-enhanced override of retail 1.50 (bf2) Particles.fx (not xpack): lit smoke from the many dynamic lights (2015+, SM5).
// Particles with a light factor (smoke, dust; lightFactor = m_color1AndLightFactor.a) pick up the lights near the particle CENTRE, weighted by the
// factor, without a normal (billboards: scatter term). With the switch off the added term is 0.
// 2020+: smoke and dust get a sun side and a shadow side (OBF2_SMOKE_SUN, zero on average), and end softly at solid things (switch softParticles).
#include "shaders/FXCommon.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_Particles = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#include "shaders/OpenBF2_SmokeSwitch.hlsli"
#endif
#if OBF2_REALISM && OBF2_SM5
#include "shaders/OpenBF2_SmokeLight.hlsli"
#include "shaders/OpenBF2_WheelDust.hlsli"
#include "shaders/OpenBF2_SmokeAir.hlsli"
#define OBF2_LATEFOG_QUICK
#include "shaders/OpenBF2_LateFog.hlsli"
#include "shaders/OpenBF2_SixWaySmoke.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_SoftSmoke.hlsli"
#include "shaders/OpenBF2_SmokeLayers.hlsli"
#include "shaders/OpenBF2_SmokeLightMap.hlsli"
	#define OBF2_SOFT(input) OBF2_SoftSmoke(input.OBF2Clip, input.OBF2WPos.w)
// Smoke and dust as balls in the sunlight. OBF2Ball = place on the picture (-1..1, view space, so the turning of the texture does not turn the light), sun in view space in OBF2ToSun.
// Ball normal n = (x, y, -sqrt(1 - x*x - y*y)); the average of n over the disc is (0, 0, -2/3), so dot(n, sun) minus dot(average, sun) is zero on average.
// lit = how much sun the particle gets (from the hemi map, as the stock light), factor = its light factor (0 for fire and sparks: unchanged).
float4 OBF2SunDirection;       // from the sun to the scene, world space
float OBF2SmokeCorners : OBF2SmokeCorners;      // nothing sets it. It tells openbf2.gfx.smokeCorners that OBF2Ball is right inside the square too (Geom/ParticleSystem/ParticleRendererCorners.inl)
float OBF2_SmokeSun(float2 ball, float3 toSun, float lit, float factor)
{
	float z = sqrt(saturate(1.0 - dot(ball, ball)));
	return max(1.0 + OBF2_SMOKE_SUN * lit * factor * (dot(ball, toSun.xy) - (z - 0.6667) * toSun.z), 0.3);
}
#if OBF2_REALISM
	// "2026 realistic": the ball is lit by the real sun and sky inside calcParticleLighting (OpenBF2_SmokeLight.hlsli). The term below is for the switch realLight 0.
	#define OBF2_SUNNY(input, lit) lerp(OBF2_SmokeSun(input.OBF2Ball, input.OBF2ToSun.xyz, saturate((lit) + input.animBFactorAndLMapIntOffset.b), input.lightFactorAndAlphaBlend.a), 1.0, OBF2_SMOKELIGHT_ON ? OBF2RealLight[0].w : 1.0)
	// Not for fire (light factor 0) and not for the empty corners of a picture.
	#define OBF2_FIRE(input) [branch] if (OBF2SwitchState.z > 0.5 && input.lightFactorAndAlphaBlend.a < 0.05) \
		color.rgb = OBF2_FireLight(color.rgb, tex2Dlod(diffuseSampler, float4(input.texCoords0, 0, 5)).rgb * input.color.rgb);
	#define OBF2_SMOKESHAPE(input, shown) float2 obf2Ball = input.OBF2Ball; float4 obf2Slope = float4(ddx(input.texCoords0), ddy(input.texCoords0)); \
	[branch] if ((shown) && OBF2_SMOKELIGHT_ON && input.lightFactorAndAlphaBlend.a * input.lightFactorAndAlphaBlend.b * color.a > 0.002) { \
		OBF2_SmokeLine(input.OBF2Clip, input.OBF2Air.y, input.OBF2WPos.w, OBF2_SoftSmokeBehind(input.OBF2Clip)); \
		OBF2_SmokeBall(input.OBF2Ball, input.OBF2ToSun.xyz, input.OBF2ToSun.w); \
		[branch] if (OBF2SixOn > 0.5) OBF2_SixWaySmoke(input.texCoords0, input.texCoords1, obf2Slope, input.animBFactorAndLMapIntOffset.a, input.OBF2Air.zw, \
			input.OBF2ToSun.xyz, input.OBF2ToSun.w, color.rgb, obf2Ball); \
		OBF2_SmokeRoom(obf2Ball, input.OBF2Clip); }
	// The same with what vsParticleFast knows (switch smokeLightFast 2)
	static float4 obf2FastSunX = float4(0.0, 0.0, 0.0, 0.0), obf2FastSunY = float4(1.0, 1.0, 1.0, 1.0), obf2FastMiddle = float4(0.0, 0.0, 0.0, 0.0), obf2FastRim = float4(0.0, 0.0, 0.0, 0.0);
	static float3 obf2FastRight = float3(0.0, 0.0, 0.0), obf2FastUp = float3(0.0, 0.0, 0.0);
	#define OBF2_SMOKESHAPE_FAST(input, shown) float2 obf2Ball = input.OBF2Ball; float4 obf2Slope = float4(ddx(input.texCoords0), ddy(input.texCoords0)); \
	[branch] if ((shown) && OBF2_SMOKELIGHT_ON && input.lightFactorAndAlphaBlend.a * input.lightFactorAndAlphaBlend.b * color.a > 0.002) { \
		OBF2_SmokeBallFast(input.OBF2Ball, input.OBF2Clip, input.OBF2ToSun.xyz, input.OBF2ToSun.w, obf2FastSunX, obf2FastSunY, obf2FastRim.w); \
		[branch] if (OBF2SixOn > 0.5) OBF2_SixWaySmoke(input.texCoords0, input.texCoords1, obf2Slope, input.animBFactorAndLMapIntOffset.a, input.OBF2Air.zw, \
			input.OBF2ToSun.xyz, input.OBF2ToSun.w, color.rgb, obf2Ball); \
		obf2SmokeAround = float4(OBF2_SmokeLamps(obf2Ball, obf2FastMiddle.rgb, obf2FastRight, obf2FastUp, obf2FastRim.rgb), obf2FastMiddle.w); }
#else
	#define OBF2_SUNNY(input, lit) (OBF2_SMOKELIGHT_ON ? OBF2_SmokeSun(input.OBF2Ball, input.OBF2ToSun, saturate((lit) + input.animBFactorAndLMapIntOffset.b), input.lightFactorAndAlphaBlend.a) : 1.0)
	#define OBF2_SMOKESHAPE(input, shown)
	#define OBF2_FIRE(input)
#endif
#else
	#define OBF2_SOFT(input) 1.0
	#define OBF2_SUNNY(input, lit) 1.0
	#define OBF2_SMOKESHAPE(input, shown)
	#define OBF2_FIRE(input)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#include "shaders/OpenBF2_SmokeLamps.hlsli"
	// What vsParticleFewLamps hands to psParticleHighFewLamps, besides VS_PARTICLE_OUTPUT
#if OBF2_REALISM
	#define OBF2_LAMPS_PASSED(how) how float3 obf2Middle : TEXCOORD11, how float3 obf2Right : TEXCOORD12, how float3 obf2Up : TEXCOORD13, how float3 obf2Rim : TEXCOORD14
	// What vsParticleFast hands to psParticleHighFast besides that
	#define OBF2_WORLD_PASSED(how) how float4 obf2SunX : TEXCOORD15, how float4 obf2SunY : TEXCOORD16, how float4 obf2RoomMiddle : TEXCOORD17, how float3 obf2RoomRight : TEXCOORD18, how float3 obf2RoomUp : TEXCOORD19, how float4 obf2RoomRim : TEXCOORD20
#else
	#define OBF2_LAMPS_PASSED(how) how float3 obf2Middle : TEXCOORD11
#endif
#endif
  
// UNIFORM INPUTS
// constant array
struct TemplateParameters {
	float4 m_uvRangeLMapIntensiyAndParticleMaxSize;
	float4 m_lightColorAndRandomIntensity;
	float4 m_color1AndLightFactor;
	float4 m_color2;
	float4 m_colorBlendGraph;
	float4 m_transparencyGraph;
	float4 m_sizeGraph;
};


// TODO: change the value 10 to the approprite max value for the current hardware, need to make this a variable
TemplateParameters tParameters[10] : TemplateParameters;

struct appdata
{
    float3	pos : POSITION;    
    float2	ageFactorAndGraphIndex : TEXCOORD0;
    float3 	randomSizeAlphaAndIntensityBlendFactor : TEXCOORD1;
    float2	displaceCoords : TEXCOORD2;
    float2 	intensityAndRandomIntensity : TEXCOORD3;    
    float2	rotation : TEXCOORD4;    
    float4	uvOffsets : TEXCOORD5;
    float2	texCoords : TEXCOORD6;
};


struct VS_PARTICLE_OUTPUT {
	vec4 HPos		: POSITION;
	vec4 color		: TEXCOORD0;
	vec2 texCoords0	: TEXCOORD1;
	vec2 texCoords1	: TEXCOORD2;
#if OBF2_TIER >= 2020 && OBF2_SM5
	vec4 texCoords2	: TEXCOORD3;   // z = OBF2_SmokeSlice
#else
	vec2 texCoords2	: TEXCOORD3;
#endif
	vec4 lightFactorAndAlphaBlend	: COLOR0;
	vec4 animBFactorAndLMapIntOffset : COLOR1;
	scalar Fog		: FOG;
#if OBF2_TIER >= 2015 && OBF2_SM5
	float4 OBF2WPos	: TEXCOORD4;   // particle centre (world), size in metres
	float4 OBF2Clip	: TEXCOORD5;   // clip position of the vertex (pixel xy for the light tile)
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	float2 OBF2Ball	: TEXCOORD6;
#if OBF2_REALISM
	float4 OBF2ToSun : TEXCOORD7;   // w = up
#else
	float3 OBF2ToSun : TEXCOORD7;
#endif
#endif
#if OBF2_REALISM && OBF2_SM5
	float4 OBF2Fog : TEXCOORD8;   // OBF2_LateFogAt
	float4 OBF2Air : TEXCOORD9;   // x is free, another number for each picture, sine and cosine of its turn
	float4 OBF2Cloud : TEXCOORD10;   // OBF2_CloudKind, age 0..1, a number of the picture that never changes
	float3 OBF2Dust : TEXCOORD21;   // OBF2_LateDust
#endif
	
};

VS_PARTICLE_OUTPUT vsParticle(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP,  uniform TemplateParameters templ[10])
{
#if OBF2_TIER >= 2020 && OBF2_SM5
	float obf2Slice = OBF2_SmokeSlice(input.ageFactorAndGraphIndex.y);
#endif
#if OBF2_REALISM && OBF2_SM5
	input.pos += OBF2_SmokeAir(input.pos, input.ageFactorAndGraphIndex.x, templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.w + input.randomSizeAlphaAndIntensityBlendFactor.x,
	                           templ[input.ageFactorAndGraphIndex.y].m_color1AndLightFactor.a);      // rotors and jets blow it aside
#endif
	vec4 pos = mul(vec4(input.pos.xyz,1), myWV);
	VS_PARTICLE_OUTPUT Out = (VS_PARTICLE_OUTPUT)0;
		
	// Compute Cubic polynomial factors.
	vec4 pc = {input.ageFactorAndGraphIndex[0]*input.ageFactorAndGraphIndex[0]*input.ageFactorAndGraphIndex[0], input.ageFactorAndGraphIndex[0]*input.ageFactorAndGraphIndex[0], input.ageFactorAndGraphIndex[0], 1.f};

	scalar colorBlendFactor = min(dot(templ[input.ageFactorAndGraphIndex.y].m_colorBlendGraph, pc), 1);
	vec3 color = colorBlendFactor * templ[input.ageFactorAndGraphIndex.y].m_color2.rgb;
	color += (1 - colorBlendFactor) * templ[input.ageFactorAndGraphIndex.y].m_color1AndLightFactor.rgb;
	Out.color.rgb = ((color * input.intensityAndRandomIntensity[0]) + input.intensityAndRandomIntensity[1])/2;

	scalar alphaBlendFactor = min(dot(templ[input.ageFactorAndGraphIndex.y].m_transparencyGraph, pc), 1);
	Out.lightFactorAndAlphaBlend.b = alphaBlendFactor * input.randomSizeAlphaAndIntensityBlendFactor[1];
	
	Out.animBFactorAndLMapIntOffset.a = input.randomSizeAlphaAndIntensityBlendFactor[2];
	Out.animBFactorAndLMapIntOffset.b = saturate(clamp((input.pos.y - hemiShadowAltitude) / 10.f, 0.f, 1.0f) + templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.z);
			
	// comput size of particle using the constants of the templ[input.ageFactorAndGraphIndex.y]ate (mSizeGraph)
	scalar size = min(dot(templ[input.ageFactorAndGraphIndex.y].m_sizeGraph, pc), 1) * templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.w;
	size += input.randomSizeAlphaAndIntensityBlendFactor.x;

	// displace vertex
	vec2 rotation = input.rotation*OneOverShort;
	pos.x = (input.displaceCoords.x * size) + pos.x;
	pos.y = (input.displaceCoords.y * size) + pos.y;

	Out.HPos = mul(pos, myWP);

	// compute texcoords	
	// Rotate and scale to correct u,v space and zoom in.
	vec2 texCoords = input.texCoords.xy * OneOverShort;
	vec2 rotatedTexCoords = float2(texCoords.x * rotation.y - texCoords.y * rotation.x, texCoords.x * rotation.x + texCoords.y * rotation.y);
	rotatedTexCoords *= templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.xy * uvScale;

	// Bias texcoords.
	rotatedTexCoords.x += templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.x;
	rotatedTexCoords.y = templ[input.ageFactorAndGraphIndex.y].m_uvRangeLMapIntensiyAndParticleMaxSize.y - rotatedTexCoords.y;
	rotatedTexCoords *= 0.5f;

	// Offset texcoords
	vec4 uvOffsets = input.uvOffsets * OneOverShort;
	Out.texCoords0 = rotatedTexCoords + uvOffsets.xy;
	Out.texCoords1 = rotatedTexCoords + uvOffsets.zw;
		 
	
	// hemi lookup coords
	Out.texCoords2.xy = ((input.pos + (hemiMapInfo.z/2)).xz - hemiMapInfo.xy) / hemiMapInfo.z;	
 	Out.texCoords2.y = 1 - Out.texCoords2.y;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.texCoords2.z = obf2Slice;
#endif

 	Out.lightFactorAndAlphaBlend.a = templ[input.ageFactorAndGraphIndex.y].m_color1AndLightFactor.a;
 	Out.Fog = calcFog(OBF2_FogWay(Out.HPos)); 	 
#if OBF2_REALISM && OBF2_SM5
	float obf2Dust;
	Out.OBF2Fog = OBF2_LateFogAt(float3(dot(OBF2ClipToWorld[0].xyz, Out.HPos.xyw), dot(OBF2ClipToWorld[1].xyz, Out.HPos.xyw), dot(OBF2ClipToWorld[2].xyz, Out.HPos.xyw)),
	                             -OBF2SunDirection.xyz, Out.Fog, Out.HPos, obf2Dust);
	Out.OBF2Dust = OBF2_LateDust(obf2Dust);
	Out.Fog = OBF2_LateFogFixed(Out.Fog);
	Out.OBF2Air.zw = rotation;
	Out.OBF2Air.y = frac(dot(float3(input.randomSizeAlphaAndIntensityBlendFactor.x, uvOffsets.xy), float3(91.7, 37.3, 59.1)));
	Out.OBF2Cloud = float4(OBF2_CloudKind(templ[input.ageFactorAndGraphIndex.y].m_lightColorAndRandomIntensity), saturate(input.ageFactorAndGraphIndex.x),
	                       frac(dot(float2(input.randomSizeAlphaAndIntensityBlendFactor.x, input.intensityAndRandomIntensity.y), float2(91.7, 137.3))));
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
	Out.OBF2WPos = float4(input.pos.xyz, size);
	Out.OBF2Clip = Out.HPos;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.OBF2Ball = input.texCoords.xy * OneOverShort;   // place on the picture, before its texture turns: the corners are -1 and 1, and openbf2.gfx.smokeCorners has points between them
#if OBF2_REALISM
	Out.OBF2ToSun = OBF2_SmokeAxes(mul(vec4(input.pos.xyz,1), myWV).xyz, mul(float4(-OBF2SunDirection.xyz, 0), myWV).xyz, mul(float4(0, 1, 0, 0), myWV).xyz);
#else
	Out.OBF2ToSun = mul(float4(-OBF2SunDirection.xyz, 0), myWV).xyz;
#endif
	Out.HPos.z = OBF2_SoftSmokeDepth(Out.HPos, size, myWP[3][2]);   // switch softParticles, else unchanged
#endif

	return Out;
}

#if OBF2_TIER >= 2015 && OBF2_SM5
// Switch smokeLightFast: the light of the lamps at a few places of the picture, for psParticleHighFewLamps
VS_PARTICLE_OUTPUT vsParticleFewLamps(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP, uniform TemplateParameters templ[10], OBF2_LAMPS_PASSED(out))
{
	VS_PARTICLE_OUTPUT Out = vsParticle(input, myWV, myWP, templ);
	float3 obf2View = mul(vec4(Out.OBF2WPos.xyz, 1), myWV).xyz;
	float obf2Turn = frac(input.randomSizeAlphaAndIntensityBlendFactor.x * 91.7);
#if OBF2_REALISM
	OBF2_SmokeLampsVertex(Out.OBF2WPos, obf2View, myWP, Out.lightFactorAndAlphaBlend.a * Out.lightFactorAndAlphaBlend.b, obf2Turn, obf2Middle, obf2Right, obf2Up, obf2Rim);
#else
	OBF2_SmokeLampsVertex(Out.OBF2WPos, obf2View, myWP, Out.lightFactorAndAlphaBlend.a * Out.lightFactorAndAlphaBlend.b, obf2Turn, obf2Middle);
#endif
	return Out;
}
#if OBF2_REALISM
// Switch smokeLightFast 2: the shade of houses and the light of sky and walls too, for psParticleHighFast
VS_PARTICLE_OUTPUT vsParticleFast(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP, uniform TemplateParameters templ[10], OBF2_LAMPS_PASSED(out), OBF2_WORLD_PASSED(out))
{
	VS_PARTICLE_OUTPUT Out = vsParticleFewLamps(input, myWV, myWP, templ, obf2Middle, obf2Right, obf2Up, obf2Rim);
	float3 middle, rim;
	float2 known;
	OBF2_SmokeWorldVertex(Out.OBF2WPos, mul(vec4(Out.OBF2WPos.xyz, 1), myWV).xyz, myWP, Out.lightFactorAndAlphaBlend.a * Out.lightFactorAndAlphaBlend.b, obf2SunX, obf2SunY, middle, obf2RoomRight, obf2RoomUp, rim, known);
	obf2RoomMiddle = float4(middle, known.x);
	obf2RoomRim = float4(rim, known.y);
	return Out;
}
#endif
#endif


#define LOW 
//#define MED
//#define HIGH

vec4 psParticle(VS_PARTICLE_OUTPUT input) : COLOR
{

	float4 tDiffuse = tex2D( diffuseSampler, input.texCoords0);  
#ifndef LOW	  
	float4 tDiffuse2 = tex2D( diffuseSampler2, input.texCoords1);
#endif	

#ifdef HIGH	
	float4 tLut = tex2D( lutSampler, input.texCoords2.xy);
#else
	float4 tLut = 1;
#endif
	
#ifndef LOW	  	
	float4 color = lerp(tDiffuse, tDiffuse2, input.animBFactorAndLMapIntOffset.a);
	color.rgb *=  calcParticleLighting(tLut.a, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a);
#else
	float4 color = tDiffuse;
#endif	
	color.rgb *= 2*input.color.rgb;


	color.a *= input.lightFactorAndAlphaBlend.b;

	// use me if we decide to sort by blendMode
	//color.rgb *= color.a;
		
	return color;	
}

vec4 psParticleLow(VS_PARTICLE_OUTPUT input) : COLOR
{
	vec4 color = tex2D( diffuseSampler, input.texCoords0);  
#if OBF2_TIER >= 2015 && OBF2_SM5
	// Many dynamic lights on a lit particle: tint = 2*colour + light*factor (0 light = retail). Scatter term (normal 0), see OpenBF2_ManyLightsTex.hlsli.
	float3 obf2Ml = OBF2_SmokeLampsAt(input.OBF2WPos.xyz, input.OBF2Clip) * input.lightFactorAndAlphaBlend.a;
#else
	const float3 obf2Ml = 0;
#endif
	color.rgb *= 2*input.color.rgb * OBF2_SUNNY(input, 1) + obf2Ml;
	OBF2_FIRE(input)
	color.a *= input.lightFactorAndAlphaBlend.b;
#if OBF2_REALISM && OBF2_SM5
	OBF2_CloudShape(color, input.OBF2Ball, input.OBF2ToSun.xy, input.OBF2Cloud.xy, input.OBF2Cloud.z, input.OBF2Cloud.w, input.OBF2WPos.w);
#endif
	color.a *= OBF2_SOFT(input);
#if OBF2_REALISM && OBF2_SM5
	color.rgb = OBF2_LateFogQuick(color.rgb, input.OBF2Fog, input.OBF2Dust);
#endif
		
	return color;	
}

vec4 psParticleMedium(VS_PARTICLE_OUTPUT input) : COLOR
{
	vec4 tDiffuse = tex2D( diffuseSampler, input.texCoords0);  
	vec4 tDiffuse2 = tex2D( diffuseSampler2, input.texCoords1);
	
	vec4 color = lerp(tDiffuse, tDiffuse2, input.animBFactorAndLMapIntOffset.a);
	OBF2_SMOKESHAPE(input, true);
#if OBF2_REALISM && OBF2_SM5
	// The light of lamps, fires and explosions comes on top of sun and sky. Before, it was multiplied with them, so a fire hardly lit the smoke in the shade of a house, and black smoke shone like white smoke.
	float3 obf2Light = calcParticleLighting(1, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a) * OBF2_SUNNY(input, 1);
	[branch] if (input.lightFactorAndAlphaBlend.a * input.lightFactorAndAlphaBlend.b * color.a > 0.002)
		obf2Light += OBF2_SmokeLampsAt(input.OBF2WPos.xyz + OBF2_SmokeSide(obf2Ball, input.OBF2Clip) * (0.5 * input.OBF2WPos.w), input.OBF2Clip) * obf2SmokeOpen * input.lightFactorAndAlphaBlend.a;
	color.rgb *= 2*input.color.rgb * obf2Light;
#else
	color.rgb *=  calcParticleLighting(1, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a);
#if OBF2_TIER >= 2015 && OBF2_SM5
	// Many dynamic lights on a lit particle: tint = 2*colour + light*factor (0 light = retail). Scatter term (normal 0), see OpenBF2_ManyLightsTex.hlsli.
	float3 obf2Ml = OBF2_SmokeLampsAt(input.OBF2WPos.xyz, input.OBF2Clip) * input.lightFactorAndAlphaBlend.a;
#else
	const float3 obf2Ml = 0;
#endif
	color.rgb *= 2*input.color.rgb * OBF2_SUNNY(input, 1) + obf2Ml;
#endif
	OBF2_FIRE(input)
	color.a *= input.lightFactorAndAlphaBlend.b;
#if OBF2_REALISM && OBF2_SM5
	OBF2_CloudShape(color, input.OBF2Ball, input.OBF2ToSun.xy, input.OBF2Cloud.xy, input.OBF2Cloud.z, input.OBF2Cloud.w, input.OBF2WPos.w);
#endif
	color.a *= OBF2_SOFT(input);
#if OBF2_REALISM && OBF2_SM5
	color.rgb = OBF2_LateFogQuick(color.rgb, input.OBF2Fog, input.OBF2Dust);
#endif
		
	return color;	
}

#if OBF2_TIER >= 2020 && OBF2_SM5
// The alpha that the finished picture has (the same steps as at the end of obf2ParticleHigh). alpha = that of the textures.
float OBF2_SmokeCover(VS_PARTICLE_OUTPUT input, float alpha)
{
	float4 color = float4(0, 0, 0, alpha * input.lightFactorAndAlphaBlend.b);
#if OBF2_REALISM
	OBF2_CloudShape(color, input.OBF2Ball, input.OBF2ToSun.xy, input.OBF2Cloud.xy, input.OBF2Cloud.z, input.OBF2Cloud.w, input.OBF2WPos.w);
#endif
	return color.a * OBF2_SOFT(input);
}

// Switch openbf2.gfx.smokeLayers (OpenBF2_SmokeLayers.hlsli): how thick the smoke of each slice is
VS_PARTICLE_OUTPUT vsSmokeLayers(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP, uniform TemplateParameters templ[10])
{
	VS_PARTICLE_OUTPUT Out = vsParticle(input, myWV, myWP, templ);
	Out.HPos = OBF2_SmokeSlicePlace(Out.HPos, Out.texCoords2.z);
	return Out;
}

float4 psSmokeLayers(VS_PARTICLE_OUTPUT input) : COLOR
{
	float alpha = lerp(tex2D(diffuseSampler, input.texCoords0).a, tex2D(diffuseSampler2, input.texCoords1).a, input.animBFactorAndLMapIntOffset.a);
	alpha = min(saturate(OBF2_SmokeCover(input, alpha)), 0.999);
	return float4(-log(1.0 - alpha) * OBF2_SmokeInField(input.OBF2Clip), 0, 0, 0);
}

// ... and the first slice that nobody sees. Drawn with the six vertices of any picture: the corners of its texture are the corners of the target.
struct OBF2_SMOKEFIND_OUTPUT { float4 HPos : POSITION; float2 at : TEXCOORD0; };
OBF2_SMOKEFIND_OUTPUT vsSmokeFind(appdata input)
{
	OBF2_SMOKEFIND_OUTPUT Out;
	float2 corner = input.texCoords > 0.0 ? 1.0 : -1.0;
	Out.HPos = OBF2SmokeLayers.x < 0.5 ? float4(0, 0, 0, 0) : float4(corner, 0, 1);
	Out.at = corner * float2(0.5, -0.5) + 0.5;
	return Out;
}
float4 psSmokeFind(OBF2_SMOKEFIND_OUTPUT input) : COLOR { return float4(OBF2_SmokeFirstHidden(input.at), 0, 0, 1); }
#endif

// few = the light of the lamps comes from the vertex shader (obf2Lamps: middle, right, up, rim), else it is searched here.
vec4 obf2ParticleHigh(VS_PARTICLE_OUTPUT input, float4x3 obf2Lamps, const bool few, const bool fast)
{
	vec4 tDiffuse = tex2D( diffuseSampler, input.texCoords0);  
	vec4 tDiffuse2 = tex2D( diffuseSampler2, input.texCoords1);
	vec4 tLut = tex2D( lutSampler, input.texCoords2.xy);
	
	vec4 color = lerp(tDiffuse, tDiffuse2, input.animBFactorAndLMapIntOffset.a);
#if OBF2_TIER >= 2020 && OBF2_SM5
	bool obf2Hidden = OBF2_SmokeHidden(input.OBF2Clip, input.texCoords2.z);      // switch openbf2.gfx.smokeLayers
	// No light also where nothing is to see: the corners of the picture and the holes in it. The blend adds nothing for alpha 0, so the picture is the same. The alpha is worked out for all below.
#if OBF2_REALISM
	float2 obf2BallSeen;
	if (fast) { OBF2_SMOKESHAPE_FAST(input, !obf2Hidden) obf2BallSeen = obf2Ball; }
	else { OBF2_SMOKESHAPE(input, !obf2Hidden) obf2BallSeen = obf2Ball; }
	[branch] if (obf2Hidden || color.a * input.lightFactorAndAlphaBlend.b <= min(OBF2AirPattern.z, 0.0)) color.rgb = 0; else {      // the constant is never below 0. It marks all smoke shaders, see rhi/RhiReflect.cpp
#else
	[branch] if (obf2Hidden || color.a * input.lightFactorAndAlphaBlend.b <= 0.0) color.rgb = 0; else {
#endif
#endif
#if OBF2_REALISM && OBF2_SM5
	// The light of lamps, fires and explosions comes on top of sun and sky. Before, it was multiplied with them, so a fire hardly lit the smoke in the shade of a house, and black smoke shone like white smoke.
	float3 obf2Light = calcParticleLighting(tLut.a, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a) * OBF2_SUNNY(input, tLut.a);
	if (few) obf2Light += OBF2_SmokeLamps(obf2BallSeen, obf2Lamps[0], obf2Lamps[1], obf2Lamps[2], obf2Lamps[3]) * obf2SmokeOpen * input.lightFactorAndAlphaBlend.a;
	else [branch] if (input.lightFactorAndAlphaBlend.a * input.lightFactorAndAlphaBlend.b * color.a > 0.002)
		obf2Light += OBF2_SmokeLampsAt(input.OBF2WPos.xyz + OBF2_SmokeSide(obf2BallSeen, input.OBF2Clip) * (0.5 * input.OBF2WPos.w), input.OBF2Clip) * obf2SmokeOpen * input.lightFactorAndAlphaBlend.a;
	color.rgb *= 2*input.color.rgb * obf2Light;
#else
	color.rgb *=  calcParticleLighting(tLut.a, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a);
#if OBF2_TIER >= 2015 && OBF2_SM5
	// Many dynamic lights on a lit particle: tint = 2*colour + light*factor (0 light = retail). Scatter term (normal 0), see OpenBF2_ManyLightsTex.hlsli.
	float3 obf2Ml = (few ? obf2Lamps[0] : OBF2_SmokeLampsAt(input.OBF2WPos.xyz, input.OBF2Clip)) * input.lightFactorAndAlphaBlend.a;
#else
	const float3 obf2Ml = 0;
#endif
	color.rgb *= 2*input.color.rgb * OBF2_SUNNY(input, tLut.a) + obf2Ml;
#endif
	OBF2_FIRE(input)
#if OBF2_TIER >= 2020 && OBF2_SM5
	}
#endif
	color.a *= input.lightFactorAndAlphaBlend.b;
#if OBF2_REALISM && OBF2_SM5
	OBF2_CloudShape(color, input.OBF2Ball, input.OBF2ToSun.xy, input.OBF2Cloud.xy, input.OBF2Cloud.z, input.OBF2Cloud.w, input.OBF2WPos.w);
#endif
	color.a *= OBF2_SOFT(input);
#if OBF2_REALISM && OBF2_SM5
	color.rgb = OBF2_LateFogQuick(color.rgb, input.OBF2Fog, input.OBF2Dust);
#endif
			
	return color;	
}

vec4 psParticleHigh(VS_PARTICLE_OUTPUT input) : COLOR { return obf2ParticleHigh(input, (float4x3)0, false, false); }

#if OBF2_TIER >= 2015 && OBF2_SM5
vec4 psParticleHighFewLamps(VS_PARTICLE_OUTPUT input, OBF2_LAMPS_PASSED(in)) : COLOR
{
#if OBF2_REALISM
	return obf2ParticleHigh(input, float4x3(obf2Middle, obf2Right, obf2Up, obf2Rim), true, false);
#else
	return obf2ParticleHigh(input, float4x3(obf2Middle, 0, 0, 0, 0, 0, 0, 0, 0, 0), true, false);
#endif
}
#if OBF2_REALISM
vec4 psParticleHighFast(VS_PARTICLE_OUTPUT input, OBF2_LAMPS_PASSED(in), OBF2_WORLD_PASSED(in)) : COLOR
{
	obf2FastSunX = obf2SunX;
	obf2FastSunY = obf2SunY;
	obf2FastMiddle = obf2RoomMiddle;
	obf2FastRight = obf2RoomRight;
	obf2FastUp = obf2RoomUp;
	obf2FastRim = obf2RoomRim;
	return obf2ParticleHigh(input, float4x3(obf2Middle, obf2Right, obf2Up, obf2Rim), true, true);
}

#if OBF2_TIER >= 2020
// Switch openbf2.gfx.smokeLightMap (OpenBF2_SmokeLightMap.hlsli), first draw: the light of psParticleHighFast, once for each picture of smoke
VS_PARTICLE_OUTPUT vsSmokeLightWrite(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP, uniform TemplateParameters templ[10], OBF2_LAMPS_PASSED(out), OBF2_WORLD_PASSED(out))
{
	VS_PARTICLE_OUTPUT Out = vsParticleFast(input, myWV, myWP, templ, obf2Middle, obf2Right, obf2Up, obf2Rim, obf2SunX, obf2SunY, obf2RoomMiddle, obf2RoomRight, obf2RoomUp, obf2RoomRim);
	Out.HPos = OBF2_SmokeLightPlace(Out.OBF2Ball, Out.texCoords2.z);
	return Out;
}
float4 psSmokeLightWrite(VS_PARTICLE_OUTPUT input, OBF2_LAMPS_PASSED(in), OBF2_WORLD_PASSED(in)) : COLOR
{
	float4 clip = OBF2_SmokeLightEdge(input.OBF2Clip, input.OBF2Ball);
	float2 ball = OBF2_SmokeLightEdge(float4(input.OBF2Ball, 0, 0), input.OBF2Ball).xy;
	input.OBF2Ball = ball;
	float lut = tex2Dlod(lutSampler, float4(input.texCoords2.xy, 0, 0)).a;
	[branch] if (OBF2_SMOKELIGHT_ON)
	{
		OBF2_SmokeBallFast(ball, clip, input.OBF2ToSun.xyz, input.OBF2ToSun.w, obf2SunX, obf2SunY, obf2RoomRim.w);
		obf2SmokeAround = float4(OBF2_SmokeLamps(ball, obf2RoomMiddle.rgb, obf2RoomRight, obf2RoomUp, obf2RoomRim.rgb), obf2RoomMiddle.w);
	}
	float3 light = calcParticleLighting(lut, input.animBFactorAndLMapIntOffset.b, input.lightFactorAndAlphaBlend.a) * OBF2_SUNNY(input, lut);
	light += OBF2_SmokeLamps(ball, obf2Middle, obf2Right, obf2Up, obf2Rim) * input.lightFactorAndAlphaBlend.a;
	return float4(2.0 * input.color.rgb * light, 1.0);
}

// ... second draw
VS_PARTICLE_OUTPUT vsSmokeLightUse(appdata input, uniform mat4x4 myWV, uniform mat4x4 myWP, uniform TemplateParameters templ[10], out float2 obf2LightAt : TEXCOORD11)
{
	VS_PARTICLE_OUTPUT Out = vsParticle(input, myWV, myWP, templ);
	obf2LightAt = OBF2_SmokeLightAt(Out.OBF2Ball, Out.texCoords2.z);
	return Out;
}
float4 psSmokeLightUse(VS_PARTICLE_OUTPUT input, float2 obf2LightAt : TEXCOORD11) : COLOR
{
	float4 color = lerp(tex2D(diffuseSampler, input.texCoords0), tex2D(diffuseSampler2, input.texCoords1), input.animBFactorAndLMapIntOffset.a);
	[branch] if (color.a * input.lightFactorAndAlphaBlend.b <= min(OBF2AirPattern.z, 0.0)) color.rgb = 0;      // the constant as in obf2ParticleHigh: it marks all smoke shaders
	else
	{
		color.rgb *= OBF2_SmokeLightRead(obf2LightAt);
		OBF2_FIRE(input)
	}
	color.a *= input.lightFactorAndAlphaBlend.b;
	OBF2_CloudShape(color, input.OBF2Ball, input.OBF2ToSun.xy, input.OBF2Cloud.xy, input.OBF2Cloud.z, input.OBF2Cloud.w, input.OBF2WPos.w);
	color.a *= OBF2_SOFT(input);
	color.rgb = OBF2_LateFogQuick(color.rgb, input.OBF2Fog, input.OBF2Dust);
	return color;
}
#endif
#endif
#endif

vec4 psParticleShowFill(VS_PARTICLE_OUTPUT input) : COLOR
{
	return effectSunColor.rrrr;
}


float4 psParticleAdditiveLow(VS_PARTICLE_OUTPUT input) : COLOR
{
	vec4 color = tex2D( diffuseSampler, input.texCoords0);    
	color.rgb *= 2*input.color.rgb;
	
	// mask with alpha since were doing an add
	color.rgb *= color.a * input.lightFactorAndAlphaBlend.b * OBF2_SOFT(input);
		
	return color;
}

float4 psParticleAdditiveHigh(VS_PARTICLE_OUTPUT input) : COLOR
{
	vec4 tDiffuse = tex2D( diffuseSampler, input.texCoords0);    
	vec4 tDiffuse2 = tex2D( diffuseSampler2, input.texCoords1);
	
	vec4 color = lerp(tDiffuse, tDiffuse2, input.animBFactorAndLMapIntOffset.a);
	color.rgb *= 2*input.color.rgb;
	
	// mask with alpha since were doing an add
	color.rgb *= color.a * input.lightFactorAndAlphaBlend.b * OBF2_SOFT(input);
		
	return color;
}



//
// Ordinary techniques
//
technique ParticleLow
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
				 
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleLow();		
	}
}

technique ParticleMedium
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
				 
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleMedium();		
	}
}

technique ParticleHigh
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
				 
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleHigh();		
	}
}

#if OBF2_TIER >= 2015 && OBF2_SM5
// Switch smokeLightFast (ParticleRendererGpu.inl chooses it)
technique ParticleHighFewLamps
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
				 
 		VertexShader = compile vs_1_1 vsParticleFewLamps(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleHighFewLamps();		
	}
}
#if OBF2_REALISM
technique ParticleHighFast
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
				 
 		VertexShader = compile vs_1_1 vsParticleFast(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleHighFast();		
	}
}
#endif
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
#if OBF2_REALISM
// Switch openbf2.gfx.smokeLightMap (ParticleRendererFast.inl draws both in place of ParticleHighFast)
technique SmokeLightWrite
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = FALSE;
		FogEnable = FALSE;
		VertexShader = compile vs_1_1 vsSmokeLightWrite(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psSmokeLightWrite();
	}
}
technique SmokeLightUse
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;

		VertexShader = compile vs_1_1 vsSmokeLightUse(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psSmokeLightUse();
	}
}
#endif

// Switch openbf2.gfx.smokeLayers (ParticleRendererFast.inl draws both before ParticleHigh)
technique SmokeLayersMeasure
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;
		FogEnable = FALSE;
		VertexShader = compile vs_1_1 vsSmokeLayers(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psSmokeLayers();
	}
}
technique SmokeLayersFind
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		AlphaTestEnable = FALSE;
		AlphaBlendEnable = FALSE;
		FogEnable = FALSE;
		VertexShader = compile vs_1_1 vsSmokeFind();
		PixelShader = compile LOWPSMODEL psSmokeFind();
	}
}
#endif

technique ParticleShowFill
<
	>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;	
						 
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile LOWPSMODEL psParticleShowFill();		
	}
}


//
// Ordinary technique
//
technique AdditiveLow
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;	
		FogEnable = FALSE;			
				
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile ps_1_3 psParticleAdditiveLow();		
	}
}
technique AdditiveHigh
<
>
{
	pass p0
	{
		CullMode = NONE;
		ZEnable = TRUE;
		ZFunc = LESSEQUAL;
		ZWriteEnable = FALSE;
		StencilEnable = FALSE;
		StencilFunc = ALWAYS;
		StencilPass = ZERO;
		AlphaTestEnable = TRUE;
		AlphaRef = <alphaPixelTestRef>;
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;	
		FogEnable = FALSE;			
				
 		VertexShader = compile vs_1_1 vsParticle(viewMat, projMat, tParameters);
		PixelShader = compile ps_1_3 psParticleAdditiveHigh();		
	}
}





