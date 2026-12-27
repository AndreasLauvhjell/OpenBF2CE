#line 2 "Decals.fx"

// bf2ce-enhanced override of retail 1.50 (bf2) Decals.fx: decals get the many dynamic lights (2015+, SM5).
// Retail decals are lit by sun and ambient only (no point lights), so nothing is counted twice. Switch off = retail.
#include "shaders/RaCommon.fx"
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if OBF2_TIER > 2005
int OBF2_Active_bf2_Decals = OBF2_TIER;   // proof marker, read by the renderer (add-active-markers.py)
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
#define OBF2_LAMPCONTACT 1      // solid surfaces: short shadows of lamps (OpenBF2_LampContact.hlsli)
#include "shaders/OpenBF2_ManyLightsApply.hlsli"
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_CloudShade.hlsli"
#include "shaders/OpenBF2_DepthLift.hlsli"   // switch depthLift
#endif
#if OBF2_REALISM && OBF2_SM5
#define OBF2_REALLIGHT_WALL 1
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#include "shaders/OpenBF2_GroundShadow.hlsli"
#include "shaders/OpenBF2_LateFog.hlsli"
#endif
//#include "shaders/datatypes.fx"

// UNIFORM INPUTS
mat4x4 worldViewProjection : WorldViewProjection;
mat4x3 instanceTransformations[10]: InstanceTransformations;
mat4x4 shadowTransformations[10] : ShadowTransformations;
vec4 shadowViewPortMaps[10] : ShadowViewPortMaps;

// offset x/y heightmapsize z / hemilerpbias w
//vec4 hemiMapInfo : HemiMapInfo;
//vec4 skyColor : SkyColor;

vec4 ambientColor : AmbientColor;
vec4 sunColor : SunColor;
vec4 sunDirection : SunDirection;


vec2 decalFadeDistanceAndInterval : DecalFadeDistanceAndInterval = vec2(100.f, 30.f);

texture texture0: TEXLAYER0;
texture texture1: HemiMapTexture;
texture shadowMapTex: ShadowMapTex;
//texture shadowMapOccluderTex: ShadowMapOccluderTex;

sampler sampler0 = sampler_state { Texture = (texture0); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; };
sampler sampler1 = sampler_state { Texture = (texture1); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; };
//sampler ShadowMapSampler = sampler_state { Texture = (shadowMapTex); AddressU = CLAMP; AddressV = CLAMP; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; };
//sampler sampler3 = sampler_state { Texture = (shadowMapOccluderTex); AddressU = CLAMP; AddressV = CLAMP; MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; };

struct appdata {
   	vec4	Pos				: POSITION;    
   	vec4	Normal				: NORMAL;       	
   	vec4	Color				: COLOR;
   	vec4	TexCoordsInstanceIndexAndAlpha	: TEXCOORD0;
};


struct OUT_vsDecal {
	vec4 HPos		: POSITION;
	vec2 Texture0		: TEXCOORD0;	
	vec3 Color 		: TEXCOORD1;
	vec3 Diffuse		: TEXCOORD2;
#if OBF2_TIER >= 2015 && OBF2_SM5
	vec4 OBF2Clip		: TEXCOORD3;
#endif
#if OBF2_REALISM && OBF2_SM5
	float4 OBF2Place	: TEXCOORD4;	// place in the world, w = shadow of the clouds
	float4 OBF2Side		: TEXCOORD5;	// the direction that the mark looks to, w = sky and sun that reach it (Geom/EnhancedDecalLight.h), + 256 when it lies on the ground
	float4 OBF2Fog		: TEXCOORD6;	// OBF2_LateFogAt
	float OBF2Dust		: TEXCOORD7;
#endif
	vec4 Alpha		: COLOR0;
	
	scalar Fog		: FOG;
};

OUT_vsDecal vsDecal(appdata input)
{
	OUT_vsDecal Out;
	   	   	
   	int index = input.TexCoordsInstanceIndexAndAlpha.z;
   	
  	vec3 Pos = mul(input.Pos, instanceTransformations[index]);
 	Out.HPos = mul(vec4(Pos.xyz, 1.0f), worldViewProjection);
#if OBF2_TIER >= 2015 && OBF2_SM5
	Out.OBF2Clip = Out.HPos;
#endif
 	
 	vec3 worldNorm = mul(input.Normal.xyz, (mat3x3)instanceTransformations[index]);
 	Out.Diffuse = saturate(dot(worldNorm, -sunDirection)) * sunColor;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Diffuse *= OBF2_CloudShade(Pos);   // cloud shadows
#endif
 	
 	scalar alpha = 1.0f - saturate((Out.HPos.w - decalFadeDistanceAndInterval.x)/decalFadeDistanceAndInterval.y);
	alpha *= input.TexCoordsInstanceIndexAndAlpha.w;
	Out.Alpha = alpha;
	Out.Color = input.Color;
	
	Out.Texture0 = input.TexCoordsInstanceIndexAndAlpha.xy;
	
	Out.Fog = calcFog(OBF2_FogWay(Out.HPos)); 	 
#if OBF2_REALISM && OBF2_SM5
	Out.HPos.z = OBF2_FlatLift(Out.HPos, 0.0001, Pos - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), worldNorm, float2(0.015, 0.0025));
	// A mark on the ground has no object, so its matrix changes nothing.
	mat4x3 obf2Owner = instanceTransformations[index];
	bool obf2Ground = obf2Owner[0].x > 0.9999 && obf2Owner[1].y > 0.9999 && dot(abs(obf2Owner[3]), 1.0) < 0.001;
	Out.OBF2Place = float4(Pos, OBF2_CloudShade(Pos));
	Out.OBF2Side = float4(worldNorm, floor(input.Color.a * 255.0 + 0.5) + (obf2Ground ? 256.0 : 0.0));
	Out.OBF2Fog = OBF2_LateFogAt(Pos - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), -sunDirection.xyz, Out.Fog, Out.HPos, Out.OBF2Dust);
	Out.Fog = OBF2_LateFogFixed(Out.Fog);
#endif

	return Out;
}

#if OBF2_REALISM && OBF2_SM5
// Switches realLight and parallax: a bullet hole has depth. Its picture is dark where it is deep, so the slope of the brightness turns the direction of the surface, and the light falls into the
// hole from the right side. The light on the wall round it does not change. Only small marks: scorch and blood lie flat.
float4 OBF2ParallaxParams;               // x = strength of the switch parallax, see OpenBF2_Parallax.hlsli
float obf2MarkHeight(float2 uv, float2 dx, float2 dy)
{
	float4 c = tex2Dgrad(sampler0, uv, dx, dy);
	return lerp(1.0, saturate(dot(c.rgb, float3(0.45, 0.9, 0.15))), c.a);
}
float3 obf2MarkNormal(float3 place, float3 n, float2 uv)
{
	float3 px = ddx(place), py = ddy(place);
	float2 dx = ddx(uv), dy = ddy(uv);
	float size = sqrt(dot(px, px) + dot(py, py)) / max(sqrt(dot(dx, dx) + dot(dy, dy)), 1e-6);                  // metres on a side
	float deep = OBF2_MARK_DEPTH * saturate(OBF2ParallaxParams.x) * size * saturate(3.5 - 10.0 * size);         // whole up to 25 cm, none from 35 cm
	[branch] if (deep <= 0.0) return n;
	float apart = max(1.0 / 64.0, max(length(dx), length(dy)));
	float2 slope = float2(obf2MarkHeight(uv + float2(apart, 0), dx, dy) - obf2MarkHeight(uv - float2(apart, 0), dx, dy),
	                      obf2MarkHeight(uv + float2(0, apart), dx, dy) - obf2MarkHeight(uv - float2(0, apart), dx, dy)) * (0.5 * deep / apart);
	// From the picture into the world (Mikkelsen, "Bump mapping unparametrized surfaces on the GPU")
	float3 a = cross(py, n), b = cross(n, px);
	float area = dot(px, a);
	float3 turn = (a * dot(slope, dx) + b * dot(slope, dy)) * (area < 0.0 ? -1.0 : 1.0);
	float3 tilted = abs(area) * n - turn;
	return tilted * rsqrt(max(dot(tilted, tilted), 1e-20));
}

// Switch realLight: the light of the wall or the ground under the mark. The original game gives every mark the light of an open place, so a bullet hole shines in a dark room and in the shade of a house.
float3 obf2DecalLight(OUT_vsDecal i, float3 stock)
{
	float3 place = i.OBF2Place.xyz, n = i.OBF2Side.xyz * rsqrt(max(dot(i.OBF2Side.xyz, i.OBF2Side.xyz), 1e-6));
	float3 span = OBF2_SunMapSpan(place), relief = obf2MarkNormal(place, n, i.Texture0);
	float there;
	float onGround = OBF2_GroundShadowAt(place.xz, there);
	if (OBF2RealLight[0].w <= 0.0) return stock;

	float code = floor(i.OBF2Side.w + 0.5);
	bool ground = code > 255.5;
	if (ground) code -= 256.0;
	float open = 1.0, houses = 1.0, hills = 1.0;
	if (code < 254.5)              // 255 = not known
	{
		float rays = floor(code / 16.0);
		open = (code - 16.0 * rays) / 15.0;
		hills = rays > 4.5 ? 1.0 : 0.0;
		houses = saturate((rays - 5.0 * hills) / 4.0);
	}
	if (ground && there > 0.0) houses = onGround;                      // switch groundShadows
	else houses = lerp(houses, 1.0, max(obf2SunMapKnown(place, 0), obf2SunMapKnown(place, OBF2_SUNMAP_WIDE)));      // switch sunMap: the picture knows the edge of the shadow
	float share = OBF2_SunMapOver(hills * houses, place, n, span);     // switch sunMap
	[branch] if (share > 0.002) share *= OBF2_ThingPictures(1.0, place, n, span);      // switch thingShadows

	n = relief;
	obf2Around = OBF2_BounceMap(place, n);
	float face = saturate(dot(n, -sunDirection.xyz));
	return OBF2_RealWall(stock, face * share * i.OBF2Place.w, open, n, ambientColor.rgb + sunColor.rgb * OBF2RealLight[1].w, face);
}
#endif

vec4 psDecal(	OUT_vsDecal indata) : COLOR
{
	//return 1;
#if OBF2_TIER >= 2015 && OBF2_SM5
	vec4 outColor = tex2D(sampler0, indata.Texture0);
	clip(outColor.a * indata.Alpha.a > 0.0 ? 1.0 : -1.0);      // the alpha test of the pass drops these pixels anyway, but only after all the light was worked out for them
#endif
	vec3 lighting =  ambientColor + indata.Diffuse;
#if OBF2_REALISM && OBF2_SM5
	lighting = obf2DecalLight(indata, lighting);
#endif
#if OBF2_TIER >= 2015 && OBF2_SM5
	lighting += OBF2_ManyLights(indata.OBF2Clip);
#endif
#if !(OBF2_TIER >= 2015 && OBF2_SM5)
	vec4 outColor = tex2D(sampler0, indata.Texture0);// * indata.Color;
#endif
	
	outColor.rgb *= indata.Color * lighting;
	outColor.a *= indata.Alpha;
#if OBF2_REALISM && OBF2_SM5
	outColor.rgb = OBF2_LateFog(outColor.rgb, indata.OBF2Fog, indata.OBF2Dust);      // switch volumetricFog
#endif
	
	
	return outColor;
}



struct OUT_vsDecalShadowed {
	vec4 HPos		: POSITION;
	vec2 Texture0		: TEXCOORD0;	
	vec4 TexShadow		: TEXCOORD1;
	vec4 ViewPortMap 	: TEXCOORD2;
	vec3 Color 		: TEXCOORD3;
	vec3 Diffuse		: TEXCOORD4;
	vec4 Alpha		: COLOR0;	
	scalar Fog		: FOG;
	
};

OUT_vsDecalShadowed vsDecalShadowed(appdata input)
{
	OUT_vsDecalShadowed Out;
	   	   	
   	int index = input.TexCoordsInstanceIndexAndAlpha.z;
   	
  	vec3 Pos = mul(input.Pos, instanceTransformations[index]);
 	Out.HPos = mul(vec4(Pos.xyz, 1.0f), worldViewProjection);
 	
 	vec3 worldNorm = mul(input.Normal.xyz, (mat3x3)instanceTransformations[index]);
 	Out.Diffuse = saturate(dot(worldNorm, -sunDirection)) * sunColor;
#if OBF2_TIER >= 2020 && OBF2_SM5
	Out.Diffuse *= OBF2_CloudShade(Pos);   // cloud shadows
#endif

 	vec3 color = input.Color;
 	scalar alpha = 1.0f - saturate((Out.HPos.w - decalFadeDistanceAndInterval.x)/decalFadeDistanceAndInterval.y);
	alpha *= input.TexCoordsInstanceIndexAndAlpha.w;
	Out.Alpha = alpha;


	Out.Color = color;
 	
 	Out.ViewPortMap = shadowViewPortMaps[index];
 	Out.TexShadow =  mul(vec4(Pos, 1), shadowTransformations[index]);
	Out.TexShadow.z -= 0.007;
	
	Out.Texture0 = input.TexCoordsInstanceIndexAndAlpha.xy;
	Out.Fog = calcFog(OBF2_FogWay(Out.HPos)); 	 
	
	return Out;
}

vec4 psDecalShadowed(	OUT_vsDecalShadowed indata) : COLOR
{
	//return 1;
	vec2 texel = vec2(1.0 / 1024.0, 1.0 / 1024.0);
	vec4 samples;

/*	indata.TexShadow.xy = clamp(indata.TexShadow.xy,  indata.ViewPortMap.xy, indata.ViewPortMap.zw);
	samples.x = tex2D(ShadowMapSampler, indata.TexShadow);
	samples.y = tex2D(ShadowMapSampler, indata.TexShadow + vec2(texel.x, 0));
	samples.z = tex2D(ShadowMapSampler, indata.TexShadow + vec2(0, texel.y));
	samples.w = tex2D(ShadowMapSampler, indata.TexShadow + texel);
	
	vec4 cmpbits = samples >= saturate(indata.TexShadow.z);
	scalar dirShadow = dot(cmpbits, vec4(0.25, 0.25, 0.25, 0.25));
	*/
	scalar dirShadow = 1;
		
	vec4 outColor = tex2D(sampler0, indata.Texture0);
	outColor.rgb *=  indata.Color;
	outColor.a *= indata.Alpha;
	
	vec3 lighting =  ambientColor.rgb + indata.Diffuse*dirShadow;
	
	outColor.rgb *= lighting;
	
	return outColor;
}


technique Decal
<
	int Declaration[] = 
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0 },
		{ 0, D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0 },
		{ 0, D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_TEXCOORD, 0 },		
		DECLARATION_END	// End macro
	};
>
{
	pass p0 
	{	
		//FillMode = WireFrame;
		AlphaTestEnable = TRUE;
		ZEnable = TRUE;	
		ZWriteEnable = FALSE;		
		AlphaRef = 0;
		AlphaFunc = GREATER;
		CullMode = CW;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;				
		FogEnable = TRUE;
		
 		VertexShader = compile vs_1_1 vsDecal();
		PixelShader = compile LOWPSMODEL psDecal();
	}

#if !_FORCE_1_3_SHADERS_
	pass p1
	{
		//FillMode = WireFrame;
		AlphaTestEnable = TRUE;
		ZEnable = TRUE;	
		ZWriteEnable = FALSE;		
		AlphaRef = 0;
		AlphaFunc = GREATER;
		CullMode = CW;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;				
		FogEnable = TRUE;
		
 		VertexShader = compile vs_1_1 vsDecal();
		PixelShader = compile ps_1_3 psDecal();
	}
#else
	pass p1
	{
		//FillMode = WireFrame;
		AlphaTestEnable = TRUE;
		ZEnable = TRUE;	
		ZWriteEnable = FALSE;		
		AlphaRef = 0;
		AlphaFunc = GREATER;
		CullMode = CW;
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;				
		FogEnable = TRUE;
		
 		VertexShader = compile vs_1_1 vsDecalShadowed();
		PixelShader = compile ps_1_4 psDecalShadowed();
	}
#endif
}

