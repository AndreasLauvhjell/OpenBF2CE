// OpenBF2: the sky of the level with its clouds as one flat picture, for all things that mirror it (switch openbf2.gfx.enhanced.skyMirror, "2026 realistic", off by default). Own code.
//
// The original game mirrors a small picture that was taken once per level (Envmaps/EnvMap*.dds, Water/envmap.dds). Here the dome that stands in the sky now is drawn into a picture, a few times each
// second: Dome lays the upper half of the world flat (stereographic: circles stay circles, no edges), Lobes turns it into light and puts blurred versions beside it, one for each roughness.
// Drawn by Geom/EnhancedSkyPicture.cpp and SkyDome::enhancedDrawPicture, read by OpenBF2_SkyMirror.hlsli.
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_SKYMIRROR_LAYOUT_ONLY 1
#include "shaders/OpenBF2_SkyMirror.hlsli"
#include "shaders/OpenBF2_FogLight.hlsli"

float4 SkyTurn[3] : SKYTURN;            // rows: dot(row.xyz, position of the dome) + row.w = direction in the world
float4 SkyClouds : SKYCLOUDS;           // offset of the first and the second layer
float4 SkyFade : SKYFADE;               // x, y = where the clouds fade out (distance, width), z, w = strength of the two layers. z below 0 = no clouds, w below 0 = one layer
float4 SkyLit : SKYLIT;                 // rgb = colour that the level adds where the alpha of the sky says so (already times lightingBlend)
float4 SkyFog : SKYFOG;                 // fog colour of the map
float4 OBF2FogLight[4];                 // see OpenBF2_FogLight.hlsli
float4 OBF2SunDirection;                // from the sun to the scene
texture SkyTex0 : TEXLAYER0;
texture SkyTex1 : TEXLAYER1;
texture SkyTex2 : TEXLAYER2;
sampler SkySampler0 = sampler_state { Texture = (SkyTex0); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Clamp; AddressV = Clamp; };
sampler SkySampler1 = sampler_state { Texture = (SkyTex1); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };
sampler SkySampler2 = sampler_state { Texture = (SkyTex2); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };

struct DomeIn { float4 Pos : POSITION; float2 Tex : TEXCOORD0; float2 Tex1 : TEXCOORD1; };
struct DomeOut { float4 Pos : POSITION; float2 Tex0 : TEXCOORD0; float2 Tex1 : TEXCOORD1; float2 Tex2 : TEXCOORD2; float2 Fade : TEXCOORD3; };      // Fade: x = strength of the clouds, y = height of the direction

DomeOut domeVS(DomeIn i)
{
	DomeOut o;
	float3 dir = normalize(float3(dot(SkyTurn[0].xyz, i.Pos.xyz) + SkyTurn[0].w, dot(SkyTurn[1].xyz, i.Pos.xyz) + SkyTurn[1].w, dot(SkyTurn[2].xyz, i.Pos.xyz) + SkyTurn[2].w));
	float2 flat = dir.xz / (1.0 + max(dir.y, -0.35));
	if (dir.y < -0.35) flat = 1.44 * dir.xz / max(length(dir.xz), 0.001);      // the bottom would fold back over the sky: keep it outside, the pixel shader drops it
	flat /= OBF2_SKYPICTURE_EDGE;
	o.Pos = float4(flat + float2(-1.0, 1.0) / OBF2_SKYPICTURE_SIZE, 0.5, 1.0);      // half a texel: the rule of D3D9 for pixels
	o.Tex0 = i.Tex;
	o.Tex1 = i.Tex1 + SkyClouds.xy;
	o.Tex2 = i.Tex1 + SkyClouds.zw;
	o.Fade = float2((1.0 - saturate((length(i.Pos.xyz) - SkyFade.x) / max(SkyFade.y, 0.001))) * (i.Pos.y > 0.0 ? 1.0 : 0.0), dir.y);      // as the sky of the game
	return o;
}

float4 domePS(DomeOut i) : COLOR
{
	clip(i.Fade.y + 0.3);
	float4 sky = tex2D(SkySampler0, i.Tex0);
	float4 first = tex2D(SkySampler1, i.Tex1), second = tex2D(SkySampler2, i.Tex2);
	sky.rgb += SkyLit.rgb * sky.a;
	if (SkyFade.z >= 0.0)
	{
		float4 cloud = (first * SkyFade.z + (SkyFade.w >= 0.0 ? second * SkyFade.w : float4(0, 0, 0, 0))) * i.Fade.x;
		sky.rgb = lerp(sky.rgb, cloud.rgb, saturate(cloud.a));
	}
	return float4(sky.rgb, 1.0);
}

struct QuadOut { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
QuadOut lobesVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { QuadOut o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float3 domeLight(float3 dir)
{
	float3 seen = tex2Dlod(SkySampler0, float4(obf2SkyFlat(dir), 0, 0)).rgb;
	// Low down the sky on the screen has the light of the fog (applyPS in openbf2_fogvolume.fx). The same change here, or the water would end at the horizon with a line.
	if (OBF2FogLight[2].w > 0.5)
	{
		float3 fog = OBF2_FogGlow(OBF2FogLight, OBF2_FogOnScreen(OBF2FogLight, dot(dir, -OBF2SunDirection.xyz), max(dir.y, 0.0), 1.0), SkyFog.rgb, dir.y);
		seen += (fog - SkyFog.rgb) * OBF2_FogLow(dir.y);
	}
	return pow(max(seen, 0.0), 2.2);
}

float4 lobesPS(QuadOut i) : COLOR
{
	float2 texel = i.Tex * float2(OBF2_SKYPICTURE_WIDE, OBF2_SKYPICTURE_SIZE);
	float level = 0.0;
	if (texel.x > OBF2_SKYPICTURE_SIZE) level = texel.y < 256.0 ? 1.0 : texel.x < 640.0 ? 2.0 : texel.x < 704.0 ? 3.0 : 4.0;
	float3 block = obf2SkyBlock(level);                                    // xy = corner, z = size
	float2 flat = ((texel - block.xy) / block.z * 2.0 - 1.0) * float2(OBF2_SKYPICTURE_EDGE, -OBF2_SKYPICTURE_EDGE);
	float far2 = dot(flat, flat);
	float3 dir = float3(2.0 * flat.x, 1.0 - far2, 2.0 * flat.y) / (1.0 + far2);
	if (level < 0.5) return float4(domeLight(dir), 1.0);

	// The GGX lobe round the mirrored direction, seen from the front. What lies below the horizon does not count: the ground is not in this picture.
	dir.y = max(dir.y, 0.0);
	dir = normalize(dir);
	float rough = 0.1 + 0.225 * level, a2 = rough * rough * rough * rough;
	float3 side = normalize(cross(dir, abs(dir.y) > 0.9 ? float3(1, 0, 0) : float3(0, 1, 0))), other = cross(dir, side);
	float3 sum = float3(0, 0, 0);
	float weight = 0.0;
	[loop] for (int k = 0; k < 96; ++k)
	{
		float share = (k + 0.5) / 96.0, turn = 2.39996323 * k;
		float up = sqrt((1.0 - share) / (1.0 + (a2 - 1.0) * share)), out1 = sqrt(max(1.0 - up * up, 0.0));
		float3 halfway1 = dir * up + (side * cos(turn) + other * sin(turn)) * out1;
		float3 to = 2.0 * up * halfway1 - dir;
		float much = max(dot(to, dir), 0.0) * smoothstep(-0.02, 0.05, to.y);
		sum += domeLight(to) * much;
		weight += much;
	}
	return float4(sum / max(weight, 1e-4), 1.0);
}

technique OpenBF2SkyDome
{
	pass P0
	{
		VertexShader = compile vs_2_0 domeVS();
		PixelShader  = compile ps_2_0 domePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2SkyLobes
{
	pass P0
	{
		VertexShader = compile vs_2_0 lobesVS();
		PixelShader  = compile ps_3_0 lobesPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
