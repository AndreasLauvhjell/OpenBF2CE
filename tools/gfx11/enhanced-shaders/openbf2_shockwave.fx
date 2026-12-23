// bf2ce-enhanced: explosion shock wave (expanding ring of screen-space refraction). Written from scratch; common technique
// (radial offset of a scene copy inside a moving ring), no code copied. Design: docs/bf2ce/dx12-enhanced.md.
//
// Same pass shape as openbf2_heathaze.fx: one full-screen quad over a COPY of the scene colour. Up to 4 rings. Each ring has a screen centre (uv), a current
// radius (screen heights), a half thickness, and a strength 0..1 that the CPU fades out over the life of the ring. Inside the ring band the scene copy is
// sampled slightly toward or away from the centre (a lens effect); outside the band nothing moves. The offset is capped at 6 pixels, so no area is hidden and
// there is no gameplay visibility change. Constants are found by SEMANTIC, like the heat haze.
#define OBF2_SHOCK_MAX 4
#define OBF2_SHOCK_MAX_PIXELS 6.0

float4 ShockRings[OBF2_SHOCK_MAX] : SHOCKRINGS;   // x, y = screen uv of the centre; z = ring radius (screen heights); w = strength 0..1 (0 = unused)
float4 ShockShape[OBF2_SHOCK_MAX] : SHOCKSHAPE;   // x = half thickness of the band (screen heights); yzw unused
float4 ShockParams : SHOCKPARAMS;                 // x = 1/width, y = 1/height, z = aspect (width/height)
texture SceneCopy : TEXLAYER0;
sampler SceneCopySampler = sampler_state
{
	Texture = (SceneCopy);
	MinFilter = Linear; MagFilter = Linear; MipFilter = None;
	AddressU = Clamp; AddressV = Clamp;
};

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };

VS_OUT shockVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Pos = float4(pos.xy, 0, 1);
	o.Tex = tex;
	return o;
}

float4 shockPS(VS_OUT i) : COLOR
{
	float2 offsetPixels = 0;
	for (int k = 0; k < OBF2_SHOCK_MAX; ++k)
	{
		float2 d = (i.Tex - ShockRings[k].xy) * float2(ShockParams.z, 1.0);   // aspect-correct, screen heights
		float dist = length(d);
		float halfW = max(ShockShape[k].x, 0.002);
		float x = (dist - ShockRings[k].z) / halfW;                           // -1..1 inside the band
		float band = saturate(1.0 - x * x);                                   // smooth bump
		// Lens profile: pulls the picture outward on the leading edge and inward on the trailing edge (antisymmetric in x), so the ring looks like a ripple.
		float profile = -x * band;
		float2 dir = d / max(dist, 1e-4);
		offsetPixels += dir * profile * ShockRings[k].w * OBF2_SHOCK_MAX_PIXELS;
	}
	float2 offset = offsetPixels * ShockParams.xy;   // d is in screen heights, so its direction equals the pixel direction; pixels -> uv
	return float4(tex2D(SceneCopySampler, i.Tex + offset).rgb, 1.0);
}

technique OpenBF2Shockwave
{
	pass P0
	{
		VertexShader = compile vs_2_0 shockVS();
		PixelShader  = compile ps_3_0 shockPS();   // dynamic loop over the rings: ps_3_0 (D3D9) / SM5 (DX11/12)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
