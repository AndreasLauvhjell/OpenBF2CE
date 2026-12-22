// bf2ce-pimped: ground-truth ambient occlusion (GTAO) pass, PREPARED for the day the DX thread delivers depth as a texture. UNCOMPILED, UNTESTED, NOT HOOKED UP.
// Method: Jimenez et al., "Practical Real-Time Strategies for Accurate Indirect Occlusion" (2016), horizon search along screen slices with the cosine-weighted
// analytic integral. Written from the published method, no SDK code used (the FidelityFX licence is unconfirmed). Own constants.
// Inputs (all by SEMANTIC, set by a future d9 post helper):
//   TEXLAYER0 = linear view depth in metres (R32F, point sampled)
//   GTAOPARAMS  x = 1/width, y = 1/height, z = tan(fovY/2)*aspect, w = tan(fovY/2)
//   GTAOPARAMS2 x = radius (m), y = falloff start (0..1 of radius), z = intensity (1 = full), w = frame rotation 0..1 (temporal slice jitter, 0 when no history)
// Output: R = visibility (1 open, 0 occluded). Quality is picked by OBF2_GTAO_SLICES / OBF2_GTAO_STEPS from the tier:
//   2020: 2 slices x 6 steps (sensible preset); 2026: 4 slices x 10 steps. 2015 and below: not used.
// Cost guess (NOT measured): 2020 preset ~0.8 ms at 4K half resolution on a 7900 XTX. Must be measured.
#ifndef OBF2_TIER
#define OBF2_TIER 2020
#endif
#if OBF2_TIER >= 2026
	#define OBF2_GTAO_SLICES 4
	#define OBF2_GTAO_STEPS 10
#else
	#define OBF2_GTAO_SLICES 2
	#define OBF2_GTAO_STEPS 6
#endif
#define OBF2_PI 3.14159265

float4 GtaoParams  : GTAOPARAMS;
float4 GtaoParams2 : GTAOPARAMS2;
texture DepthTex : TEXLAYER0;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT gtaoVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float3 viewPosAt(float2 uv, float depth)
{
	float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
	return float3(ndc * GtaoParams.zw * depth, depth);
}
float3 viewPosAtUv(float2 uv) { return viewPosAt(uv, tex2Dlod(DepthSampler, float4(uv, 0, 0)).r); }

// view-space normal from depth: take the shorter of the two one-sided differences on each axis (no edge stretch)
float3 normalFromDepth(float2 uv, float3 p)
{
	float2 px = GtaoParams.xy;
	float3 l = viewPosAtUv(uv - float2(px.x, 0)), r = viewPosAtUv(uv + float2(px.x, 0));
	float3 u = viewPosAtUv(uv - float2(0, px.y)), d = viewPosAtUv(uv + float2(0, px.y));
	float3 dx = abs(p.z - l.z) < abs(r.z - p.z) ? p - l : r - p;
	float3 dy = abs(p.z - u.z) < abs(d.z - p.z) ? p - u : d - p;
	return normalize(cross(dy, dx));   // faces the camera (view space looks down +z, so -z is towards the camera; cross order chosen for that, check on build day)
}

float gtaoPS(VS_OUT i) : COLOR
{
	float depth = tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r;
	if (depth <= 0.0 || depth > 2000.0) return 1.0;   // sky / invalid
	float3 p = viewPosAt(i.Tex, depth);
	float3 v = normalize(-p);
	float3 nrm = normalFromDepth(i.Tex, p);
	float radius = GtaoParams2.x;
	// screen radius of the world radius, in uv units; capped so near geometry does not search the whole screen
	float2 radiusUv = min(radius / depth / GtaoParams.zw * float2(0.5, 0.5), float2(0.25, 0.25));
	// per-pixel rotation (interleaved gradient noise) + temporal rotation
	float noise = frac(52.9829189 * frac(dot(i.Tex / GtaoParams.xy, float2(0.06711056, 0.00583715))));
	float visibility = 0.0;
	for (int s = 0; s < OBF2_GTAO_SLICES; ++s)
	{
		float phi = (float(s) + noise + GtaoParams2.w) * (OBF2_PI / OBF2_GTAO_SLICES);
		float2 dir = float2(cos(phi), sin(phi));
		float3 dirV = float3(dir.x, -dir.y, 0.0);                       // slice direction in view space (uv y points down)
		float3 axis = normalize(cross(dirV, v));
		float3 projN = nrm - axis * dot(nrm, axis);
		float projLen = length(projN);
		float3 orthoDir = dirV - v * dot(dirV, v);
		float signN = sign(dot(orthoDir, projN));
		float cosN = saturate(dot(projN, v) / max(projLen, 1e-4));
		float n = signN * acos(cosN);
		float h[2];
		[unroll] for (int side = 0; side < 2; ++side)
		{
			float lowest = -1.0;                                          // cos of the horizon angle (starts at the tangent plane's far side)
			float sgn = side == 0 ? -1.0 : 1.0;
			for (int st = 1; st <= OBF2_GTAO_STEPS; ++st)
			{
				float t = (float(st) - 0.5 + noise * 0.5) / OBF2_GTAO_STEPS;
				float2 suv = i.Tex + sgn * dir * radiusUv * (t * t);     // quadratic: dense near the pixel
				float3 sp = viewPosAtUv(suv);
				float3 dlt = sp - p;
				float dist = length(dlt);
				float fall = saturate((radius - dist) / max(radius * (1.0 - GtaoParams2.y), 1e-4));   // fade out samples near the radius edge
				float c = dot(dlt / max(dist, 1e-4), v);
				lowest = max(lowest, lerp(-1.0, c, fall));
			}
			h[side] = acos(lowest) * sgn;                                // signed horizon angle
		}
		// clamp the horizons to the hemisphere around the normal, then the analytic cosine-weighted arc
		float h1 = n + max(h[0] - n, -OBF2_PI * 0.5);
		float h2 = n + min(h[1] - n,  OBF2_PI * 0.5);
		float arc1 = 0.25 * (-cos(2.0 * h1 - n) + cos(n) + 2.0 * h1 * sin(n));
		float arc2 = 0.25 * (-cos(2.0 * h2 - n) + cos(n) + 2.0 * h2 * sin(n));
		visibility += projLen * (arc1 + arc2);
	}
	visibility /= OBF2_GTAO_SLICES;
	return lerp(1.0, saturate(visibility), GtaoParams2.z);
}

technique OpenBF2Gtao
{
	pass P0
	{
		VertexShader = compile vs_2_0 gtaoVS();
		PixelShader  = compile ps_3_0 gtaoPS();   // SM5 on DX11/12 (loops, tex2Dlod)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
	}
}
