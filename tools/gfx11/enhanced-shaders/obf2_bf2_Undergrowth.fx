// bf2ce-enhanced override of retail 1.50 (bf2) Undergrowth.fx (first made by gen-undergrowth.py, edited by hand since: do not run it again): effect flash lights on grass and wind, tier 2015+; darker roots and sun through the blades, 2020+; a foot in the colour of the ground, 2020+ (switch grassBlend).
float4x4	worldViewProj					: WorldViewProjection;
float4x4	worldView						: WorldView;
float4		posOffsetAndScale				: PosOffsetAndScale;
float2		sinCos							: SinCos;
float4		terrainTexCoordScaleAndOffset	: TerrainTexCoordScaleAndOffset;
float3		cameraPos						: CameraPos;
float4		fadeAndHeightScaleOffset		: FadeAndHeightScaleOffset;
float4		swayOffsets[16]					: SwayOffset;
float4		vShadowTexCoordScaleAndOffset	: ShadowTexCoordScaleAndOffset;
float4		vSunColor						: SunColor;
float4		vGIColor						: GIColor;
float4      pointLightPosAtten[4]           : PointLightPosAtten;
float4      pointLightColor[4]              : PointLightColor;
int         alphaRefValue                   : AlphaRef;
float1		lightingScale					: LightingScale;

float4		Transparency_x8	: TRANSPARENCY_X8;

#if NVIDIA
#define _CUSTOMSHADOWSAMPLER_ s3
#define _CUSTOMSHADOWSAMPLERINDEX_ 3
#define SHADOWPSMODEL ps_1_3
#define SHADOWVERSION 13
#else
#define SHADOWPSMODEL PS2_EXT
#define SHADOWVERSION 20
#endif

string Category = "Effects\\Lighting";
#include "shaders\racommon.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_Undergrowth = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#if OBF2_REALISM
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#endif
#if OBF2_SHARP_SUN
#include "shaders/OpenBF2_GroundShadow.hlsli"
#endif
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
float4 OBF2SunDirection;       // from the sun to the scene, world space (Geom/EnhancedTextures.cpp)
// Dark at the root, light at the tip. The dark part is a curve: half of it is gone at three tenths of the height, so low grass does not get darker than the ground round it.
float obf2GrassShade(float height)
{
	float tip = saturate(height / OBF2_GRASS_HEIGHT), deep = 1.0 - tip;
	return 1.0 - OBF2_GRASS_ROOT * deep * deep + 0.35 * OBF2_GRASS_ROOT * tip;
}
// x = all light: the roots stand in the shade of the plants around them, the tips are free. Height above the ground in metres, so high bushes keep the stock light above 1.5 m.
// y = sun light: seen towards the sun the blades let light through. The alpha is not touched: nobody is easier or harder to see through grass.
float2 obf2GrassLight(float height, float3 fromCamera)
{
	float tip = saturate(height / OBF2_GRASS_HEIGHT);
	float shade = obf2GrassShade(height);
	shade = lerp(shade, 1.0, saturate(height - 0.5));
	float toSun = saturate(dot(normalize(fromCamera), -normalize(OBF2SunDirection.xyz)));
	toSun *= toSun;
	float through = OBF2_GRASS_SUN;
#if OBF2_REALISM
	if (OBF2RealLight[0].w > 0.0) through = 0.10;       // of a traced meadow: a blade lets light through, but towards the sun one sees its shaded side
#endif
	return float2(shade, 1.0 + through * toSun * toSun * tip);
}

// Switch grassTufts. The byte with the row of the wind table (COLOR.b) also says in its upper four bits which side of the tuft a vertex is on: 1..15 = steps of 24 degrees from +x to +z, 0 = no tuft.
// x = factor on the sun light: the side towards the sun is lighter, the other one darker, 1 in the mean. y = tone of this tuft, 1 in the mean of the sixteen rows.
#define OBF2_TUFT_SIDE   0.35
#define OBF2_TUFT_TONE   0.16
float2 obf2GrassTuft(float packedRow)
{
	float value = floor(packedRow * 255.0 + 0.5);
	float side = floor(value / 16.0);
	if (side < 0.5) return float2(1.0, 1.0);
	float turn = (side - 1.0) * (6.2831853 / 15.0);
	float2 face = float2(cos(turn), sin(turn));
	float row = value - side * 16.0;
	return float2(1.0 - OBF2_TUFT_SIDE * dot(face, normalize(OBF2SunDirection.xyz).xz), 1.0 + OBF2_TUFT_TONE * (frac(row * 0.4375 + 0.03125) - 0.5));
}

// Switch grassBlend. Where a card of grass meets the ground there was a hard dark line, and the eye put the lines together to triangles and stars. The foot now goes over into the ground: the
// colour that was drawn at that very place just before the grass, with its light and its shade (the program draws the ground with its colours first when the switch is on). That is also what happens in nature: a traced meadow gives the foot of the grass 0.57 of the light
// of open ground, and the soil beside it 0.50. The shade follows the height above the foot, the same for all cards of a tuft: the place inside the tuft makes no difference in the trace.
// The alpha is not touched. Stones, rubbish and ferns stay as they are.
float4 OBF2GrassParams;        // x = strength 0..1 (0 = off), y, z = size of the picture
texture OBF2GrassGround;       // rgb = the world without the grass, a = distance along the view in metres
sampler OBF2GrassGroundSampler = sampler_state { Texture = (OBF2GrassGround); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
#define OBF2_GRASS_FOOT   0.16      // metres over which the foot goes over into the blades
#define OBF2_GRASS_SOIL   0.85      // part of the ground at the very bottom
// The foot under a vertex on the screen: x, y, w of its place, and in z how far the vertex is above it in metres (3 = no grass). high = COLOR.r of the vertex (Geom/EnhancedGrass.h).
float4 obf2GrassFoot(float4 world, float high, float4x4 toScreen)
{
	float above = high * 3.0;
	float4 place = mul(float4(world.x, world.y - (above < 2.995 ? above : 0.0), world.z, 1.0), toScreen);
	return float4(place.xy, above, place.w);
}
// rgb = colour of the ground, a = its part in this pixel. shade = brightness of the blades, in: with a value for each vertex.
float4 obf2GrassSoil(float4 foot, inout float shade)
{
	float4 soil = float4(0.0, 0.0, 0.0, 0.0);
#ifndef OBF2_GREY
	[branch] if (OBF2GrassParams.x > 0.0 && foot.z < 2.99)
	{
		shade = lerp(shade, obf2GrassShade(foot.z), OBF2GrassParams.x);
		float low = saturate(1.0 - foot.z / OBF2_GRASS_FOOT);
		float part = OBF2GrassParams.x * OBF2_GRASS_SOIL * low * low * saturate((45.0 - foot.w) / 25.0);                     // farther away one does not see the foot
		float2 at = foot.xy / max(foot.w, 0.01) * float2(0.5, -0.5) + 0.5;
		float2 side = saturate((0.5 - abs(at - 0.5)) * 40.0);
		part *= side.x * side.y;
		[branch] if (part > 0.002)
		{
			soil = tex2Dlod(OBF2GrassGroundSampler, float4(at, 0.0, 0.0));
			part *= saturate(2.0 - abs(soil.a - foot.w) / (0.15 + 0.03 * foot.w));                                              // a thing stands before the foot: its colour is not the one of the ground
			soil.a = part;
		}
	}
#endif
	return soil;
}
#endif

texture texture0 : TEXLAYER0;
texture texture1 : TEXLAYER1;
texture texture2 : TEXLAYER2;

sampler2D sampler0 = sampler_state
{
	Texture = <texture0>;
	MipFilter = LINEAR;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

sampler2D sampler1 = sampler_state
{
	Texture = <texture1>;
	MipFilter = LINEAR;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	AddressU = CLAMP;
	AddressV = CLAMP;
};
sampler2D sampler2 = sampler_state
{
	Texture = <texture2>;
	MipFilter = LINEAR;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	AddressU = CLAMP;
	AddressV = CLAMP;
};

struct APP2VS
{
	float4 Pos : POSITION;
	float2 TexCoord : TEXCOORD0;
    float4 Packed : COLOR;
};

struct APP2VS_Simple
{
	float4 Pos : POSITION;
	float2 TexCoord : TEXCOORD0;
    float4 Packed : COLOR;    
    float4 TerrainColormap : COLOR1;
    float4 TerrainLightmap : COLOR2;
};

// Row of the wind table. The upper four bits belong to the tufts (switch grassTufts); without them the row is read as in the original game.
#if OBF2_TIER >= 2020 && OBF2_SM5
	float obf2GrassRow(float packedRow) { float value = packedRow * 255; return value > 15.5 ? fmod(floor(value + 0.5), 16.0) + 0.01 : value; }
	#define OBF2_GRASS_ROW(v) obf2GrassRow(v.Packed.z)
#else
	#define OBF2_GRASS_ROW(v) v.Packed.z*255
#endif

// Movement of a grass vertex. The gust is read at the foot of the plant (Pos.w holds only its height, so the place is the vertex itself: a plant is under 1 m wide, a gust 11 m or more).
#if OBF2_TIER >= 2015 && OBF2_SM5
	#include "shaders/OpenBF2_Wind.hlsli"
#if OBF2_TIER >= 2020
	#include "shaders/OpenBF2_AirFlow.hlsli"
	// Switch grassTufts: still air, with a weak movement that comes from the original one. The air of rotors, jets and explosions bends the blades: the foot stands, a tip leans up to 40 degrees, and it trembles.
	// The blades keep their height, so a helicopter over the grass uncovers nobody.
	#define OBF2_TUFT_CALM   0.30       // part of the movement of the original game
	#define OBF2_TUFT_LEAN   0.85       // sideways in parts of the height, in very strong air
	#define OBF2_TUFT_HALF   11.0       // m/s that give half of it
	float2 obf2GrassSway(float2 old, float4 packedPos, float packedRow)
	{
		float3 local = packedPos.xyz / 32767 * posOffsetAndScale.w;
		if (packedRow * 255 < 15.5) return OBF2_WindGrass(old, local + posOffsetAndScale.xyz);
		float3 p = local + posOffsetAndScale.xyz + float3(0.0, packedPos.w / 32767 * posOffsetAndScale.w, 0.0);
		float2 air = OBF2_AirFlow(p).xz;
		float speed2 = dot(air, air), high = max(local.y, 0.0);
		float lean = OBF2_TUFT_LEAN * speed2 / (speed2 + OBF2_TUFT_HALF * OBF2_TUFT_HALF) * high * high / (high + 0.15);
		// 13 and 21 radians each second: whole numbers of turns in the 512 s of the shared time
		float t = OBF2WindParams.y * OBF2_WIND_TURN, own = dot(p.xz, float2(2.3, 1.7));
		float tremble = 0.12 * sin(t * 1060.0 + own) + 0.08 * sin(t * 1711.0 + own * 1.7);
		float2 way = air / max(sqrt(speed2), 0.01);
		return old * OBF2_TUFT_CALM + (way + float2(-way.y, way.x) * tremble) * (lean * (1.0 + tremble));
	}
	#define OBF2_GRASS_SWAY(old, v) obf2GrassSway(old, v.Pos, v.Packed.z)
#else
	#define OBF2_GRASS_SWAY(old, v) OBF2_WindGrass(old, v.Pos.xyz / 32767 * posOffsetAndScale.w + posOffsetAndScale.xyz)
#endif
#else
	#define OBF2_GRASS_SWAY(old, v) old
#endif

struct VS2PS
{
    float4 Pos : POSITION;
    float2 Tex0 : TEXCOORD0;
    float2 Tex1 : TEXCOORD1;
    float2 Tex2 : TEXCOORD2;
    float4 TexShadow : TEXCOORD3; 
    float  Fog	: FOG;
    float4 LightAndScale : COLOR0;    
#if OBF2_TIER >= 2015 && OBF2_SM5
    float3 OBF2WPos : TEXCOORD4;
    float4 OBF2Clip : TEXCOORD5;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
    float3 OBF2Grass : TEXCOORD6;       // shade, sun, tone of the tuft
    float4 OBF2Foot : TEXCOORD7;
#endif
};

struct VS2PS_Simple
{
    float4 Pos : POSITION;
    float2 Tex0 : TEXCOORD0;
    float4 TexShadow : TEXCOORD3; 
    float  Fog	: FOG;
    float4 LightAndScale : COLOR1;
    float3 SunLight : TEXCOORD1;
    float3 TerrainColor : COLOR0;
#if OBF2_TIER >= 2015 && OBF2_SM5
    float3 OBF2WPos : TEXCOORD4;
    float4 OBF2Clip : TEXCOORD5;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
    float3 OBF2Grass : TEXCOORD6;       // shade, sun, tone of the tuft
    float4 OBF2Foot : TEXCOORD7;
#endif
};

struct VS2PS_ZOnly
{
    float4 Pos : POSITION;
    float2 Tex0 : TEXCOORD0;
};

VS2PS_ZOnly VShader_ZOnly(APP2VS indata)
{	
	VS2PS_ZOnly outdata = (VS2PS_ZOnly)0;
	
	float4 pos = float4((indata.Pos.xyz / 32767 * posOffsetAndScale.w), 1.0);
	pos.xz += OBF2_GRASS_SWAY(swayOffsets[OBF2_GRASS_ROW(indata)].xy * indata.Packed.y * 3.0f, indata);
	pos.xyz += posOffsetAndScale.xyz;

 	float3 vec = pos - cameraPos;
 	float dist = sqrt(dot(vec, vec));

 	float viewDistance = fadeAndHeightScaleOffset.x;
	float fadeFactor = fadeAndHeightScaleOffset.y;

	float heightScale =  clamp((viewDistance-dist)*fadeFactor, 0, 1);
	pos.y = (indata.Pos.y / 32767 * posOffsetAndScale.w)*heightScale + posOffsetAndScale.y + (indata.Pos.w / 32767 * posOffsetAndScale.w);
	
	outdata.Pos = mul(pos, worldViewProj);
 	outdata.Tex0 = indata.TexCoord / 32767.0;
 	 	 	
	return outdata;
}


VS2PS VShader(
	APP2VS indata, 
	uniform int lightCount,
	uniform bool shadowmapEnable)
{
	VS2PS outdata = (VS2PS)0;
	
	float4 pos = float4((indata.Pos.xyz / 32767 * posOffsetAndScale.w), 1.0);
	pos.xz += OBF2_GRASS_SWAY(swayOffsets[OBF2_GRASS_ROW(indata)].xy * indata.Packed.y * 3.0f, indata);
	pos.xyz += posOffsetAndScale.xyz;

 	float3 vec = pos - cameraPos;
 	float dist = sqrt(dot(vec, vec));

 	float viewDistance = fadeAndHeightScaleOffset.x;
	float fadeFactor = fadeAndHeightScaleOffset.y;

	float heightScale =  clamp((viewDistance-dist)*fadeFactor, 0, 1);
	pos.y = (indata.Pos.y / 32767 * posOffsetAndScale.w)*heightScale + posOffsetAndScale.y + (indata.Pos.w / 32767 * posOffsetAndScale.w);

 	outdata.LightAndScale.w = indata.Packed.w * 0.5;
 	
	outdata.Pos = mul(pos, worldViewProj);
#if OBF2_TIER >= 2015 && OBF2_SM5
	outdata.OBF2WPos = pos.xyz;
	outdata.OBF2Clip = outdata.Pos;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	outdata.OBF2Grass.xy = obf2GrassLight(indata.Pos.y / 32767 * posOffsetAndScale.w, pos.xyz - cameraPos);
	float2 obf2Tuft = obf2GrassTuft(indata.Packed.z);
	outdata.OBF2Grass.y *= obf2Tuft.x;
	outdata.OBF2Grass.z = obf2Tuft.y;
	outdata.OBF2Foot = obf2GrassFoot(pos, indata.Packed.x, worldViewProj);
#endif
 	outdata.Tex0 = indata.TexCoord / 32767.0;
 	outdata.Tex1.xy = pos.xz*terrainTexCoordScaleAndOffset.xy + terrainTexCoordScaleAndOffset.zw;
 	outdata.Tex2 = outdata.Tex1;
 	
 	if (shadowmapEnable)
 	{
 		outdata.TexShadow = calcShadowProjection(pos);
 	}
 		
 	outdata.Fog = calcFog(OBF2_FogWay(outdata.Pos));
 	
 	outdata.LightAndScale.rgb = 0;
 	for (int i=0; i<lightCount; i++)
 	{
 		float3 lightVec = pos - pointLightPosAtten[i].xyz;
		outdata.LightAndScale.rgb  += saturate(1.0 - length(lightVec)*length(lightVec)*pointLightPosAtten[i].w) * pointLightColor[i];
	}
 	 	 	
	return outdata;
}

#if OBF2_TIER >= 2015 && OBF2_SM5
// The alpha test comes after the shader. Most of a card of grass is empty, so that part ends here, before the reads for light and shadow. The same formula as at the end of the shaders.
#define OBF2_GRASS_EMPTY(alpha) clip((alpha) * Transparency_x8.a * 8.0 - 0.5 / 255.0);
#else
#define OBF2_GRASS_EMPTY(alpha)
#endif

float4 PShader(
	VS2PS indata,
	uniform bool pointLightEnable,
	uniform bool shadowmapEnable,
	uniform sampler2D colormap,
	uniform sampler2D terrainColormap,
	uniform sampler2D terrainLightmap ) : COLOR
{
	float4 base = tex2D(colormap, indata.Tex0);
	OBF2_GRASS_EMPTY(base.a)
	float4 terrainColor;
	terrainColor.rgb = tex2D(terrainColormap, indata.Tex1);
	terrainColor.rgb = lerp(terrainColor.rgb, 1, indata.LightAndScale.w);
	float3 terrainLightMap = tex2D(terrainLightmap, indata.Tex2);
#if OBF2_TIER >= 2026 && OBF2_SM5
	#if OBF2_REALISM
	terrainLightMap.z = OBF2_NightSkyGround(indata.OBF2Clip, terrainLightMap.z);      // switch backgroundLight
	#endif
	OBF2_NightGrass(terrainLightMap, vSunColor, indata.OBF2Clip.w);
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#if OBF2_SHARP_SUN
	terrainLightMap.y = OBF2_GrassSun(indata.OBF2WPos, -OBF2SunDirection.xyz, terrainLightMap.y, 1.0);      // switches groundShadows, sunMap
#endif
	terrainLightMap.y *= OBF2_CloudShade(indata.OBF2WPos);
#endif
	float4 terrainShadow;
	if (shadowmapEnable)
	{
		terrainShadow = getShadowFactor(ShadowMapSampler, indata.TexShadow, 1);
	}
	else
		terrainShadow = 1;
#if OBF2_SHARP_SUN
	terrainShadow = OBF2_ThingPlantIn(terrainLightMap.y, terrainShadow.x, indata.OBF2WPos);      // switch thingShadows: soldiers and vehicles
	if (OBF2_IsNight()) terrainShadow = 1.0;             // lamps: the shadow of the moon does not count
#endif

	vec3 pointColor;
	if (pointLightEnable)
		pointColor = indata.LightAndScale.rgb;
	else
		pointColor = 0;
		
#if OBF2_TIER >= 2015 && OBF2_SM5
	// Effect flash lights only (zero while the switch is off); scatter term (no normal). Their sum is in units of the picture, as the ground takes it. pointColor is multiplied with 4 below: without the 0.25 a
	// fire was four times as strong on the grass as on the ground, and the grass round it was yellow.
	obf2ScatterField = 1.0;
	pointColor += 0.25 * OBF2_FlashLightsAtWorld(indata.OBF2WPos, float3(0, 0, 0), indata.OBF2Clip);
#endif
	float3 terrainLight = (terrainLightMap.y * vSunColor * terrainShadow + pointColor) * 2 + (terrainLightMap.z * vGIColor);

#if OBF2_TIER >= 2020 && OBF2_SM5
	terrainLight += terrainLightMap.y * vSunColor * terrainShadow * 2 * (indata.OBF2Grass.y - 1.0);
	#if OBF2_REALISM
	OBF2_UseGroundLight(indata.OBF2Clip, float3(0.0, 1.0, 0.0));                                // as the ground under it
	obf2SunWarm = 0.0;                                        // painted for the light of the ground
	terrainLight = OBF2_RealLight(terrainLight - pointColor * 2, terrainLightMap.y * terrainShadow.x * indata.OBF2Grass.y, terrainLightMap.z, 2 * vSunColor.rgb * OBF2RealLight[1].w + vGIColor.rgb) * OBF2_RealPaint(vSunColor.rgb, vGIColor.rgb) + pointColor * 2;      // switch realLight, as the ground
	terrainLight += OBF2_NightGroundBounce(indata.OBF2Clip, float3(0.0, 1.0, 0.0), terrainLight, 0.75);      // night: light of the lamps from the ground under it
	#endif
	float obf2Shade = indata.OBF2Grass.x;
	float4 obf2Soil = obf2GrassSoil(indata.OBF2Foot, obf2Shade);
	terrainLight *= obf2Shade * indata.OBF2Grass.z;
#endif
	terrainColor.rgb = base.rgb * terrainColor.rgb * terrainLight.rgb * 2;
#if OBF2_TIER >= 2020 && OBF2_SM5
	terrainColor.rgb = lerp(terrainColor.rgb, obf2Soil.rgb, obf2Soil.a);
#endif
	terrainColor.a = base.a * Transparency_x8.a * 4;
	terrainColor.a = terrainColor.a + terrainColor.a;
	
	return terrainColor;
}


VS2PS_Simple VShader_Simple(
	APP2VS_Simple indata, 
	uniform int lightCount,
	uniform bool shadowmapEnable)
{
	VS2PS_Simple outdata = (VS2PS_Simple)0;
	
	float4 pos = float4((indata.Pos.xyz / 32767 * posOffsetAndScale.w) + posOffsetAndScale.xyz, 1.0);
	pos.xz += OBF2_GRASS_SWAY(swayOffsets[OBF2_GRASS_ROW(indata)].xy * indata.Packed.y * 3.0f, indata);

 	float3 vec = pos - cameraPos;
 	float dist = sqrt(dot(vec, vec));
 	
 	float viewDistance = fadeAndHeightScaleOffset.x;
	float fadeFactor = fadeAndHeightScaleOffset.y;

	float heightScale =  clamp((viewDistance-dist)*fadeFactor, 0, 1);
	pos.y = (indata.Pos.y / 32767 * posOffsetAndScale.w)*heightScale + posOffsetAndScale.y + (indata.Pos.w / 32767 * posOffsetAndScale.w);
  	
	outdata.Pos = mul(pos, worldViewProj);
#if OBF2_TIER >= 2015 && OBF2_SM5
	outdata.OBF2WPos = pos.xyz;
	outdata.OBF2Clip = outdata.Pos;
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	outdata.OBF2Grass.xy = obf2GrassLight(indata.Pos.y / 32767 * posOffsetAndScale.w, pos.xyz - cameraPos);
	float2 obf2Tuft = obf2GrassTuft(indata.Packed.z);
	outdata.OBF2Grass.y *= obf2Tuft.x;
	outdata.OBF2Grass.z = obf2Tuft.y;
	outdata.OBF2Foot = obf2GrassFoot(pos, indata.Packed.x, worldViewProj);
#endif
 	outdata.Tex0 = indata.TexCoord / 32767.0;
 	
 	if (shadowmapEnable)
 	{
 		outdata.TexShadow = calcShadowProjection(pos);
 	}
 		
 	outdata.Fog = calcFog(OBF2_FogWay(outdata.Pos));

#if OBF2_TIER >= 2020 && OBF2_SM5
	indata.TerrainLightmap.y *= OBF2_CloudShade(pos.xyz);
#endif
#if OBF2_TIER >= 2026 && OBF2_SM5
	float3 obf2Map = indata.TerrainLightmap.xyz;
	OBF2_NightGrass(obf2Map, vSunColor, outdata.Pos.w);
	indata.TerrainLightmap.xyz = obf2Map;
#endif
	float3 light = 0;

	light += indata.TerrainLightmap.z * vGIColor;

 	for (int i=0; i<lightCount; i++)
 	{
 		float3 lightVec = pos - pointLightPosAtten[i].xyz;
		light += saturate(1.0 - length(lightVec)*length(lightVec)*pointLightPosAtten[i].w) * pointLightColor[i];
	}
	
	if (shadowmapEnable)
	{
		outdata.LightAndScale.rgb = light;
 		outdata.LightAndScale.w = indata.Packed.w;
		outdata.SunLight = indata.TerrainLightmap.y * vSunColor * 2;
		outdata.TerrainColor = lerp(indata.TerrainColormap, float4(1,1,1,1), indata.Packed.w);
 	}
 	else
 	{
#if OBF2_REALISM && OBF2_SM5
		float3 obf2Lamps = light - indata.TerrainLightmap.z * vGIColor.rgb;
#endif
		light += indata.TerrainLightmap.y * vSunColor * 2;
#if OBF2_REALISM && OBF2_SM5
		obf2SunWarm = 0.0;                                        // painted for the light of the ground
		light = OBF2_RealLight(light - obf2Lamps, indata.TerrainLightmap.y, indata.TerrainLightmap.z, 2 * vSunColor.rgb * OBF2RealLight[1].w + vGIColor.rgb) * OBF2_RealPaint(vSunColor.rgb, vGIColor.rgb) + obf2Lamps;      // switch realLight
#endif

		outdata.TerrainColor = lerp(indata.TerrainColormap, float4(1,1,1,1), indata.Packed.w);
		outdata.TerrainColor *= light; 	
 	}	
	
	return outdata;
}

VS2PS_ZOnly VShader_ZOnly_Simple(APP2VS_Simple indata)
{	
	VS2PS_ZOnly outdata = (VS2PS_ZOnly)0;
	
	float4 pos = float4((indata.Pos.xyz / 32767 * posOffsetAndScale.w) + posOffsetAndScale.xyz, 1.0);
	pos.xz += OBF2_GRASS_SWAY(swayOffsets[OBF2_GRASS_ROW(indata)].xy * indata.Packed.y * 3.0f, indata);

 	float3 vec = pos - cameraPos;
 	float dist = sqrt(dot(vec, vec));
 	
 	float viewDistance = fadeAndHeightScaleOffset.x;
	float fadeFactor = fadeAndHeightScaleOffset.y;

	float heightScale =  clamp((viewDistance-dist)*fadeFactor, 0, 1);
	pos.y = (indata.Pos.y / 32767 * posOffsetAndScale.w)*heightScale + posOffsetAndScale.y + (indata.Pos.w / 32767 * posOffsetAndScale.w);
  	
	outdata.Pos = mul(pos, worldViewProj);
 	outdata.Tex0 = indata.TexCoord / 32767.0;
 	 	 	
	return outdata;
}


float4 PShader_Simple(
	VS2PS_Simple indata,
	uniform bool pointLightEnable,
	uniform bool shadowmapEnable,
	uniform sampler2D colormap ) : COLOR
{
	float4 base = tex2D(colormap, indata.Tex0);
	OBF2_GRASS_EMPTY(base.a)
	float3 color;
#if OBF2_TIER >= 2020 && OBF2_SM5
	float obf2Shade = indata.OBF2Grass.x;
	float4 obf2Soil = obf2GrassSoil(indata.OBF2Foot, obf2Shade);
#endif

	if (shadowmapEnable)
	{
		float4 terrainShadow = getShadowFactor(ShadowMapSampler, indata.TexShadow, 1);
#if OBF2_SHARP_SUN
		terrainShadow = OBF2_ThingPlant(terrainShadow.x, indata.OBF2WPos);      // switch thingShadows
		terrainShadow = OBF2_GrassSun(indata.OBF2WPos, -OBF2SunDirection.xyz, terrainShadow.x, 0.0);      // switches groundShadows, sunMap
		if (OBF2_IsNight()) terrainShadow = 1.0;             // lamps: the shadow of the moon does not count
#endif

		float3 light = indata.SunLight * terrainShadow;
		light += indata.LightAndScale.rgb;

#if OBF2_TIER >= 2020 && OBF2_SM5
		light += indata.SunLight * terrainShadow * (indata.OBF2Grass.y - 1.0);
	#if OBF2_REALISM
		OBF2_UseGroundLight(indata.OBF2Clip, float3(0.0, 1.0, 0.0));
		light = OBF2_RealGround(light, terrainShadow.x * indata.OBF2Grass.y * obf2Lum(indata.SunLight.rgb) / max(2 * obf2Lum(vSunColor.rgb), 0.004), indata.LightAndScale.rgb, vSunColor.rgb, vGIColor.rgb);      // switch realLight
	#endif
		light *= obf2Shade * indata.OBF2Grass.z;
#endif
		color = base * indata.TerrainColor * light * 2;
	}
	else
	{
		color = base * indata.TerrainColor * 2;
#if OBF2_TIER >= 2020 && OBF2_SM5
		color *= obf2Shade * indata.OBF2Grass.y * indata.OBF2Grass.z;
#endif
	}

#if OBF2_TIER >= 2015 && OBF2_SM5
	obf2ScatterField = 1.0;
	color += base.rgb * OBF2_FlashLightsAtWorld(indata.OBF2WPos, float3(0, 0, 0), indata.OBF2Clip);
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	color = lerp(color, obf2Soil.rgb, obf2Soil.a);
#endif
	vec4 outcol;
	outcol.rgb = color;
	outcol.a = base.a * Transparency_x8.a * 4;
	outcol.a = outcol.a + outcol.a;
	return outcol;
}

float4 PShader_ZOnly(
	VS2PS indata,
	uniform sampler2D colormap) : COLOR
{
	float4 base = tex2D(colormap, indata.Tex0);
	base.a *= Transparency_x8.a * 4;
	base.a += base.a;
	return base;
}


technique t0_l0
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;	
		ZFunc				= Less;
		
		VertexShader		= compile vs_1_1 VShader(0, false);
		PixelShader			= compile ps_1_3 PShader(false, false, sampler0, sampler1, sampler2);
	}
}

technique t0_l1
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(1, false);
		PixelShader			= compile ps_1_3 PShader(true, false, sampler0, sampler1, sampler2);
	}
}

technique t0_l2
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(2, false);
		PixelShader			= compile ps_1_3 PShader(true, false, sampler0, sampler1, sampler2);
	}
}

technique t0_l3
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;		
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(3, false);
		PixelShader			= compile ps_1_3 PShader(true, false, sampler0, sampler1, sampler2);
	}
}

technique t0_l4
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;		
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(4, false);
		PixelShader			= compile ps_1_3 PShader(true, false, sampler0, sampler1, sampler2);
	}
}

technique t0_l0_ds
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;
		
		VertexShader		= compile vs_1_1 VShader(0, true);
		PixelShader			= compile SHADOWPSMODEL PShader(false, true, sampler0, sampler1, sampler2);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l1_ds
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(1, true);
		PixelShader			= compile SHADOWPSMODEL PShader(false, true, sampler0, sampler1, sampler2);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l2_ds
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(2, true);
		PixelShader			= compile SHADOWPSMODEL PShader(false, true, sampler0, sampler1, sampler2);

		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l3_ds
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(3, true);
		PixelShader			= compile SHADOWPSMODEL PShader(false, true, sampler0, sampler1, sampler2);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l4_ds
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader(4, true);
		PixelShader			= compile SHADOWPSMODEL PShader(false, true, sampler0, sampler1, sampler2);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

////////////////////////

technique t0_l0_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;	
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(0, false);
		PixelShader			= compile ps_1_3 PShader_Simple(false, false, sampler0);
	}
}

technique t0_l1_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;		
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(1, false);
		PixelShader			= compile ps_1_3 PShader_Simple(true, false, sampler0);
	}
}

technique t0_l2_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(2, false);
		PixelShader			= compile ps_1_3 PShader_Simple(true, false, sampler0);
	}
}

technique t0_l3_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;				
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(3, false);
		PixelShader			= compile ps_1_3 PShader_Simple(true, false, sampler0);
	}
}

technique t0_l4_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(4, false);
		PixelShader			= compile ps_1_3 PShader_Simple(true, false, sampler0);
	}
}

technique t0_l0_ds_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(0, true);
		PixelShader			= compile SHADOWPSMODEL PShader_Simple(false, true, sampler0);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l1_ds_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;		
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(1, true);
		PixelShader			= compile SHADOWPSMODEL PShader_Simple(true, true, sampler0);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l2_ds_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;		
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(2, true);
		PixelShader			= compile SHADOWPSMODEL PShader_Simple(true, true, sampler0);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l3_ds_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(3, true);
		PixelShader			= compile SHADOWPSMODEL PShader_Simple(true, true, sampler0);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique t0_l4_ds_simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 2 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= true;
		ZFunc				= Less;

		VertexShader		= compile vs_1_1 VShader_Simple(4, true);
		PixelShader			= compile SHADOWPSMODEL PShader_Simple(true, true, sampler0);
		#if SHADOWVERSION == 13
			TextureTransformFlags[_CUSTOMSHADOWSAMPLERINDEX_] = PROJECTED;
		#endif
	}
}

technique ZOnly
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= false;
		ColorWriteEnable	= 0;
		ZFunc				= Less;
		
		VertexShader		= compile vs_1_1 VShader_ZOnly();
		PixelShader			= compile ps_1_3 PShader_ZOnly(sampler0);
	}
}

technique ZOnly_Simple
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_SHORT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		DECLARATION_END	// End macro		
	};
>
{
	pass Normal
	{
		CullMode			= CW;
		AlphaTestEnable		= true;
		AlphaRef			= <alphaRefValue>;
		AlphaFunc			= GREATER;		
		FogEnable			= false;
		ColorWriteEnable	= 0;
		ZFunc				= Less;
		
		VertexShader		= compile vs_1_1 VShader_ZOnly_Simple();
		PixelShader			= compile ps_1_3 PShader_ZOnly(sampler0);
	}
}