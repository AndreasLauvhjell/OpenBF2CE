// bf2ce-pimped: depth of field gather pass, PREPARED for the day the DX thread delivers depth as a texture. UNCOMPILED, UNTESTED, NOT HOOKED UP.
// Written from the thin-lens model (circle of confusion from depth) with a golden-angle disc gather; own code.
// Inputs by SEMANTIC: TEXLAYER0 = scene colour, TEXLAYER1 = linear view depth (R32F).
//   DOFPARAMS  x = 1/width, y = 1/height, z = focus distance (m), w = max blur radius (pixels)
//   DOFPARAMS2 x = lens strength (CoC pixels per unit of |1/focus - 1/depth| ... see below), y = near blur on/off (0/1), z = sky depth (no blur beyond), w unused
// CoC (pixels) = strength * (depth - focus) / depth   (thin lens, far side) and strength * (focus - depth) / depth * 0.5 on the near side; clamped to w.
// To stay a gameplay-neutral effect it is for cinematic/scope use only: the gather never samples across a much nearer pixel into a sharp far one (depth test below),
// so no object becomes harder to see: the focus plane is untouched and everything stays visible, only blurred.
#define OBF2_DOF_TAPS 24
float4 DofParams  : DOFPARAMS;
float4 DofParams2 : DOFPARAMS2;
texture SceneTex : TEXLAYER0;
texture DepthTex : TEXLAYER1;
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT dofVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float cocPixels(float depth)
{
	float focus = DofParams.z;
	float far = DofParams2.x * (depth - focus) / max(depth, 0.01);
	float near = DofParams2.x * (focus - depth) / max(depth, 0.01) * 0.5 * DofParams2.y;
	return clamp(max(far, near), 0.0, DofParams.w);
}

float4 dofPS(VS_OUT i) : COLOR
{
	float depth = tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r;
	float4 centre = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float coc = cocPixels(depth);
	if (coc < 0.5 || depth > DofParams2.z) return float4(centre.rgb, 1.0);
	float3 sum = centre.rgb;
	float weight = 1.0;
	for (int k = 0; k < OBF2_DOF_TAPS; ++k)
	{
		float r = sqrt((k + 0.5) / OBF2_DOF_TAPS);
		float a = k * 2.39996323;                                         // golden angle
		float2 off = float2(cos(a), sin(a)) * r * coc * DofParams.xy;
		float2 suv = i.Tex + off;
		float sd = tex2Dlod(DepthSampler, float4(suv, 0, 0)).r;
		float scoc = cocPixels(sd);
		// accept a sample if its own blur reaches this pixel (scoc >= r*coc) or it is not nearer than the centre by more than a small margin
		float reach = saturate(scoc / max(r * coc, 0.5));
		float behind = (sd >= depth - 0.25 * depth * 0.1) ? 1.0 : reach;
		sum += tex2Dlod(SceneSampler, float4(suv, 0, 0)).rgb * behind;
		weight += behind;
	}
	return float4(sum / weight, 1.0);
}

technique OpenBF2Dof
{
	pass P0
	{
		VertexShader = compile vs_2_0 dofVS();
		PixelShader  = compile ps_3_0 dofPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
	}
}
