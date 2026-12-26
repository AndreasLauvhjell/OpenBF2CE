// bf2ce-enhanced: warm haze (openbf2.gfx.enhanced.sunHaze). The fog gets a little warmer towards the sun and a little cooler away from it. Own code.
//
// One draw after the solid world, the sky and the contact shadow, before decals, smoke, water, glass, the first person weapon and the HUD.
// A pixel of the scene is   colour * f + FogColor * (1 - f)   with f = calcFog(view z). This pass adds   tint * (1 - f)   , so the result is exactly the picture that the
// game would draw with FogColor + tint. The amount of fog does not change.
// No visibility advantage:
//   - the tint has no brightness (weighted sum of red, green, blue = 0), so light and dark, which make a distant figure visible, stay as they are;
//   - the sky lies farther away than all ground, so it gets at least the same tint: a thing that is hidden by the fog in front of the sky stays hidden.
// The tint is 0 on average around the horizon and fades out higher in the sky.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0  the scene depth (INTZ, not linear)     TEXLAYER1  scene copy
//   HAZERIGHT, HAZEUP  world axes of the camera times tan(half field of view); w = projection m22 and m32 (view z = m32 / (depth - m22))
//   HAZEFORWARD  world direction of the view          HAZESUN  world direction TO the sun
//   HAZEFOG, HAZEFOGCOLOR  FogRange and FogColor of the engine (calcFog in RaCommon.fx)
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 HazeRight    : HAZERIGHT;
float4 HazeUp       : HAZEUP;
float4 HazeForward  : HAZEFORWARD;
float4 HazeSun      : HAZESUN;
float4 HazeFog      : HAZEFOG;
float4 HazeFogColor : HAZEFOGCOLOR;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT hazeVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 hazePS(VS_OUT i) : COLOR
{
	float4 scene = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float z = HazeUp.w / (tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r - HazeRight.w);
	// The sky dome writes depth too and lies behind the farthest ground (see openbf2_gtao.fx), so it gets at least the tint of that ground.
	float2 screen = float2(i.Tex.x * 2.0 - 1.0, 1.0 - i.Tex.y * 2.0);
	float3 ray = screen.x * HazeRight.xyz + screen.y * HazeUp.xyz + HazeForward.xyz;
	float2 fogVals = (HazeForward.w > 0.5 ? OBF2_RADIAL_WAY(z, z * length(ray), HazeFog, HazeForward.w) : z) * HazeFog.xy + HazeFog.zw;       // switch radialFog: the real distance
	float clear = saturate(max(fogVals.y, HazeFogColor.w) - fogVals.x * fogVals.x * fogVals.x);      // calcFog: 1 = no fog
	ray = normalize(ray);
	// 1 towards the sun, 0 away from it, on the compass only. Third power: average 5/16 round the horizon, which is taken off. A sun high in the sky gives little.
	float2 flat = ray.xz * rsqrt(max(dot(ray.xz, ray.xz), 1e-6));
	float2 sun = HazeSun.xz;
	float sunFlat = length(sun);
	float side = 0.5 + 0.5 * dot(flat, sun / max(sunFlat, 1e-3));
	float amount = (side * side * side - 0.3125) * saturate(sunFlat * 1.5) * (1.0 - smoothstep(0.0, OBF2_HAZE_HEIGHT, ray.y));
	const float3 weight = float3(0.299, 0.587, 0.114);
	float3 tint = float3(0.60, 0.0, -1.60);
	tint.g = -dot(tint, weight) / weight.g;                                                           // no brightness of its own
	// The tinted fog colour must stay within 0..1, else the whole tint gets smaller. That is decided from the FOG colour, the same for all things at one distance: decided
	// from the pixel, a dark figure in bright haze got more tint than the haze around it. A pixel with fog lies between its own colour and the fog, so it stays inside too.
	float3 full = tint * (OBF2_HAZE_TINT * amount * dot(HazeFogColor.rgb, weight));
	// A dark figure in front of the haze must not stand out by colour instead of brightness: the tint may not make the fog more colourful than it was, except up to a
	// tenth of its brightness. So grey fog gets a light tint, and fog that is yellow or blue already only gets one that makes it greyer.
	float light = dot(HazeFogColor.rgb, weight);
	float3 own = HazeFogColor.rgb - light;
	float b = dot(own, full), a = max(dot(full, full), 1e-9), most = max(dot(own, own), 0.01 * light * light);
	full *= saturate((sqrt(b * b + a * (most - dot(own, own))) - b) / a);
	float3 room = full > 0.0 ? 1.0 - HazeFogColor.rgb : HazeFogColor.rgb;
	float3 share = room / max(abs(full), 1e-5);
	return float4(max(scene.rgb + full * (saturate(min(share.r, min(share.g, share.b))) * (1.0 - clear)), 0.0), scene.a);      // light above white stays for the float scene
}

technique OpenBF2SunHaze
{
	pass P0
	{
		VertexShader = compile vs_2_0 hazeVS();
		PixelShader  = compile ps_3_0 hazePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
