// bf2ce-enhanced: contact shadow = small-radius ambient occlusion from the scene depth (openbf2.gfx.enhanced.ssao).
// Method: Jimenez et al., "Practical Real-Time Strategies for Accurate Indirect Occlusion" (2016): horizon search along screen slices with the cosine-weighted
// analytic integral. Written from the published method, no SDK code used. Own constants.
//
// Two draws after the solid world, the sky and the fog pass, and before decals, smoke, water, glass, the first person weapon and the HUD, so those stay untouched:
//   1. OpenBF2GtaoHalf / OpenBF2GtaoFull: visibility + view depth into an A8R8G8B8 target. The name tells the renderer the size of that target:
//      half size; full size in tier 2026 with OBF2_CONTACT_FULL 1 (OpenBF2_Strength.fxh). Lower tiers do not ship this file.
//   2. OpenBF2GtaoApply: filter over the 4x4 pattern that keeps edges (it also scales the half size up), then the scene copy is darkened.
// It darkens ambient light only, as far as that can be seen from the picture: a pixel that is bright and faces the sun keeps most of its light.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0   the scene depth (value in .r, 0..1, not linear), before the grass was drawn (grassShade below 2)      TEXLAYER1  scene copy      TEXLAYER2  target of draw 1
//   TEXLAYER3   the scene depth with the grass
// The grass of the game is made of long strips. To this pass a strip is a wall, so it drew a dark line under each of them. Without the grass the ground has the shade of what stands on it,
// and a blade of grass gets the shade of the surface right behind it. OpenBF2KeepDepth makes that copy of the depth, just before the grass is drawn.
//   GTAOPARAMS  1/width, 1/height, tan(half fov x), tan(half fov y)
//   GTAODEPTH   projection m22, m32 (view z = m32 / (depth - m22)), 1/width and 1/height of the target of draw 1
//   GTAOSUN     direction TO the sun in view space, w = FogColor.w
//   GTAOFOG     FogRange of the engine (calcFog in RaCommon.fx)
//   GTAOUP      the up direction of the world in view space
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER >= 2026
	#if OBF2_CONTACT_FULL
	#define OBF2_GTAO_SCALE 1.0      // full size
	#else
	#define OBF2_GTAO_SCALE 2.0      // half size: the same search on a quarter of the pixels; applyPS brings it to full size along the surfaces, so edges stay sharp
	#endif
	#define OBF2_GTAO_SLICES 3
	#define OBF2_GTAO_STEPS 8        // 3 x 8 x 2 = 48 depth reads
	#define OBF2_GTAO_RADIUS 1.1     // metres: also the shade under eaves, vehicles and at the foot of walls and trees
	#define OBF2_GTAO_FADE_START 35.0
	#define OBF2_GTAO_FADE_END 60.0
#else
	#define OBF2_GTAO_SCALE 2.0      // half size
	#define OBF2_GTAO_SLICES 2
	#define OBF2_GTAO_STEPS 5        // 20 depth reads on a quarter of the pixels
	#define OBF2_GTAO_RADIUS 0.6     // metres: near contact only
	#define OBF2_GTAO_FADE_START 25.0
	#define OBF2_GTAO_FADE_END 40.0
#endif
#define OBF2_GTAO_FALLOFF 0.4        // from this share of the radius a sample counts less and less
#define OBF2_GTAO_STRENGTH 0.8
#define OBF2_GTAO_FLOOR 0.4          // never darker than this share of the light
#define OBF2_GTAO_IGNORE 0.02        // occlusion below this is taken as noise
#define OBF2_GTAO_LIFT 0.05          // a sample must stand this far above the surface (sine of the angle; full effect at twice the value). So open ground stays exactly as it was
#define OBF2_GTAO_THIN 3.0           // things that lie in front of the surface (along the view) count less: grass blades, a soldier in front of a wall
#define OBF2_GTAO_BELOW 0.5          // see gtaoPS: share of the distance that counts for the ground below a wall
#define OBF2_GTAO_SUPPORT (OBF2_GTAO_SCALE > 1.0 ? float2(2.0, 9.0) : float2(4.0, 12.0))   // of the 16 filter samples: fewer on the same surface = grass, leaves, wires = no effect; from the second number on the full effect
#define OBF2_GTAO_SUNKEEP 0.85       // share of the effect that goes away in direct sun: grass, leaves, open ground
#define OBF2_GTAO_SUNKEEP_SOLID 0.30 // the same at the foot of houses and vehicles, on their walls and in their corners (see applyPS)
#define OBF2_GTAO_SOLID float2(11.0, 15.0)   // of the 16 filter samples on one plane: from the first number on a surface counts as solid, from the second fully
#define OBF2_GTAO_DEEP float2(0.08, 0.25)    // occlusion from which an upright solid surface (wall, vehicle side) counts as a corner
#define OBF2_GTAO_DEEP_GROUND float2(0.45, 0.70)   // the same for flat ground: the ground between grass blades reaches 0.4 and must stay bright in the sun
#define OBF2_GTAO_BEHIND float2(0.5, 2.0)    // metres: a blade of grass has all the shade of the surface behind it up to the first distance, and none from the second
#define OBF2_GTAO_DEPTH_RANGE 64.0   // metres in the 16 bit depth of the target; must be above OBF2_GTAO_FADE_END
#define OBF2_PI 3.14159265

float4 GtaoParams : GTAOPARAMS;
float4 GtaoDepth  : GTAODEPTH;
float4 GtaoSun    : GTAOSUN;
float4 GtaoFog    : GTAOFOG;
float4 GtaoUp     : GTAOUP = { 0.0, 1.0, 0.0, 0.0 };
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture OcclusionTex : TEXLAYER2;
texture FrontTex : TEXLAYER3;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler FrontSampler = sampler_state { Texture = (FrontTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler OcclusionSampler = sampler_state { Texture = (OcclusionTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler OpenSampler = sampler_state { Texture = (OcclusionTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT gtaoVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float rawDepth(float2 uv) { return tex2Dlod(DepthSampler, float4(uv, 0, 0)).r; }
// raw 1 (nothing drawn) gives the far plane. The sky dome WRITES depth, with another projection (z - near, far 2500), but it must lie behind the farthest terrain or
// it would cover it: read with this formula it is always hundreds of metres away.
float linearZ(float raw) { return GtaoDepth.y / (raw - GtaoDepth.x); }
float3 viewPos(float2 uv, float z) { return float3(float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0) * GtaoParams.zw * z, z); }

// The plane of the surface at a pixel. The raw depth of a plane is linear on the screen, so its slope per pixel is exact also on ground that is seen at a flat
// angle. On each axis the side with the smaller step is used: the other one may lie across an edge. The normal faces the camera (view space looks along +z).
void surfacePlane(float2 uv, float raw, float3 p, out float2 slope, out float3 normal)
{
	float2 px = GtaoParams.xy;
	float l = raw - rawDepth(uv - float2(px.x, 0)), r = rawDepth(uv + float2(px.x, 0)) - raw;
	float u = raw - rawDepth(uv - float2(0, px.y)), d = rawDepth(uv + float2(0, px.y)) - raw;
	slope = float2(abs(l) < abs(r) ? l : r, abs(u) < abs(d) ? u : d);
	float3 dx = viewPos(uv + float2(px.x, 0), linearZ(min(raw + slope.x, 1.0))) - p;
	float3 dy = viewPos(uv + float2(0, px.y), linearZ(min(raw + slope.y, 1.0))) - p;       // points down on the screen
	normal = normalize(cross(dx, dy));                                                       // (1,0,0) x (0,-1,0) = (0,0,-1)
}

float2 packDepth(float z)
{
	float v = saturate(z / OBF2_GTAO_DEPTH_RANGE) * 255.0;
	return float2(floor(v) / 255.0, frac(v));
}
float unpackDepth(float2 v) { return (v.x + v.y / 255.0) * OBF2_GTAO_DEPTH_RANGE; }

float4 gtaoPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / GtaoDepth.zw);                     // the pixel of this target. Counted in ITS size: i.Tex * full size can lie exactly between two pixels
	float2 pixel = own * OBF2_GTAO_SCALE;                         // full-size pixel (at half size: every second one). applyPS counts in the same way
	float2 uv = (pixel + 0.5) * GtaoParams.xy;
	float raw = rawDepth(uv);
	float z = linearZ(raw);
	if (z >= OBF2_GTAO_FADE_END) return float4(1, 1, 1, 1);        // far away and sky
	float3 p = viewPos(uv, z);
	float2 slope;
	float3 nrm;
	surfacePlane(uv, raw, p, slope, nrm);
	float3 v = normalize(-p);
	// the world radius in uv units; limited, so that near things do not search the whole screen
	float2 radiusUv = min(OBF2_GTAO_RADIUS / z / GtaoParams.zw * 0.5, float2(0.25, 0.25));
	// pattern of 4 x 4 pixels: 16 slice angles and 4 step offsets. The 4 x 4 filter of the second draw sees each of them once.
	float2 cell = fmod(own, 4.0);
	float turn = (fmod(cell.x + cell.y, 4.0) * 4.0 + cell.x + 0.5) / 16.0;
	float shift = (fmod(cell.y - cell.x + 4.0, 4.0) + 0.5) / 4.0;
	float visibility = 0.0;
	float upright = saturate(2.0 - 2.5 * abs(dot(nrm, GtaoUp.xyz)));      // 1 = wall, vehicle side; 0 = ground
	// A soldier must not get darker than before: on something narrower than about two metres with free space on both sides (soldier, pole, trunk), or with free
	// space 0.7 metres higher up (lying soldier), this rule is off.
	if (upright > 0.0)
	{
		float metre = 0.5 / (z * GtaoParams.z);
		float2 one = float2(metre * 0.6, 0.0), two = float2(metre * 1.2, 0.0);
		float free1 = min(linearZ(rawDepth(uv - one)), linearZ(rawDepth(uv + one))), free2 = min(linearZ(rawDepth(uv - two)), linearZ(rawDepth(uv + two)));
		float above = linearZ(rawDepth(uv - float2(0.0, 0.35 / (z * GtaoParams.w))));
		upright *= saturate(1.5 - (max(max(free1, free2), above) - z) * 2.0);
	}
	float open = 0.0;                                              // the same sum with nothing in the way: 1 in the mean, but not exactly 1 at the side of the screen
	for (int s = 0; s < OBF2_GTAO_SLICES; ++s)
	{
		float phi = (float(s) + turn) * (OBF2_PI / OBF2_GTAO_SLICES);
		float2 dir = float2(cos(phi), sin(phi));
		float3 dirV = float3(dir.x, -dir.y, 0.0);                   // the slice direction in view space (uv y points down)
		float3 orthoDir = dirV - v * dot(dirV, v);
		float3 axis = normalize(cross(dirV, v));
		float3 projN = nrm - axis * dot(nrm, axis);
		float projLen = max(length(projN), 1e-4);
		float cosN = clamp(dot(projN, v) / projLen, -1.0, 1.0);
		float n = (dot(orthoDir, projN) < 0.0 ? -1.0 : 1.0) * acos(cosN);
		float2 horizon = float2(-1.0, -1.0);                        // cosine of the horizon angle on each side, -1 = nothing in the way
		for (int k = 0; k < OBF2_GTAO_STEPS; ++k)
		{
			float t = (float(k) + shift) / OBF2_GTAO_STEPS;
			float2 offset = dir * radiusUv * (t * t) / GtaoParams.xy + dir;       // in pixels: dense near the pixel, and never the pixel itself
			offset = floor(offset + 0.5) * GtaoParams.xy;           // whole pixels, so that the depth that is read belongs to the place that is used
			float2 uvA = uv - offset, uvB = uv + offset;
			float3 a = viewPos(uvA, linearZ(rawDepth(uvA))) - p;
			float3 b = viewPos(uvB, linearZ(rawDepth(uvB))) - p;
			float2 dist = max(float2(length(a), length(b)), 1e-4);
			float2 along = float2(dot(a, v), dot(b, v));
			// The ground before a wall lies towards the camera too, but it is no thin thing. Seen at a flat angle one metre of it is only a few pixels, so the search hardly
			// finds it near the wall. For what lies BELOW a point of an upright surface the height above it counts, not the way to it: the foot of a wall gets its shade
			// also from far away. Half of the distance keeps things out that stand more than two metres before the wall.
			float2 height = -float2(dot(a, GtaoUp.xyz), dot(b, GtaoUp.xyz));
			float2 below = saturate(height / dist * 5.0) * upright;
			float2 reach = lerp(sqrt(dist * dist + along * along * OBF2_GTAO_THIN), max(height, dist * OBF2_GTAO_BELOW), below);
			float2 fall = saturate((OBF2_GTAO_RADIUS - reach) / (OBF2_GTAO_RADIUS * (1.0 - OBF2_GTAO_FALLOFF)));
			float2 lift = float2(dot(a, nrm), dot(b, nrm)) / dist;  // 0 on the plane of this pixel
			fall *= saturate((lift - OBF2_GTAO_LIFT) / OBF2_GTAO_LIFT);
			horizon = max(horizon, lerp(float2(-1.0, -1.0), along / dist, fall));
		}
		// horizons to the half sphere round the normal, then the arc on both sides
		float h1 = n + max(-acos(clamp(horizon.x, -1.0, 1.0)) - n, -OBF2_PI * 0.5);
		float h2 = n + min( acos(clamp(horizon.y, -1.0, 1.0)) - n,  OBF2_PI * 0.5);
		float arc1 = 0.25 * (-cos(2.0 * h1 - n) + cosN + 2.0 * h1 * sin(n));
		float arc2 = 0.25 * (-cos(2.0 * h2 - n) + cosN + 2.0 * h2 * sin(n));
		visibility += projLen * (arc1 + arc2);
		open += projLen * (cosN + n * sin(n));
	}
	return float4(saturate(visibility / open), packDepth(z), 1.0);    // open is above 0: cos n + n sin n is 1 or more
}

float4 keepPS(VS_OUT i) : COLOR { return tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r; }

// Is every texel of the 5 x 5 window open, so that the filter would find a value below OBF2_GTAO_IGNORE and leave the picture as it is? Nine reads between the texels see all 25.
// No texel is above 1, so when the mean of four is above 1 - IGNORE / 4, each of them is above 1 - IGNORE.
bool allOpen(float2 centre)
{
	float least = 1.0;
	[unroll] for (int y = 0; y < 3; ++y)
		[unroll] for (int x = 0; x < 3; ++x)
			least = min(least, tex2Dlod(OpenSampler, float4((centre + float2(x == 0 ? -1.0 : (float)x, y == 0 ? -1.0 : (float)y)) * GtaoDepth.zw, 0, 0)).r);
	return least > 1.0 - 0.2 * OBF2_GTAO_IGNORE;
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / GtaoParams.xy);
	float2 uv = (pixel + 0.5) * GtaoParams.xy;
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float raw = rawDepth(uv);
	float z = linearZ(raw);                                         // of the ground, a wall, a trunk ...
	if (z >= OBF2_GTAO_FADE_END) return scene;
	float2 centre = floor(pixel / OBF2_GTAO_SCALE);
	[branch] if (allOpen(centre)) return scene;                     // open ground and most of a wall
	float front = linearZ(tex2Dlod(FrontSampler, float4(uv, 0, 0)).r);      // ... and of the grass before it. The same number where there is none
	float2 slope;
	float3 nrm;
	surfacePlane(uv, raw, viewPos(uv, z), slope, nrm);
	float tolerance = 0.03 + 0.01 * z;                              // metres off the plane of this pixel
	float2 sum = float2(1e-4, 1e-4);                                // no neighbour on the same surface: no darkening
	// Every cell of the 4 x 4 pattern counts once, and the middle of the window is this pixel. At half size a pixel lies either on a pixel of the target (then 5 samples,
	// the outer two count half) or between two (4 samples). With 4 for both the window jumped from pixel to pixel: fine stripes on slopes and grass blades.
	float2 between = OBF2_GTAO_SCALE > 1.0 ? pixel - centre * OBF2_GTAO_SCALE : float2(0.0, 0.0);
	for (int y = -2; y <= 2; ++y)
	{
		for (int x = -2; x <= 2; ++x)
		{
			float2 place = abs(float2(x, y)), low = float2(x, y);
			float2 share = between > 0.5 ? (low > -1.5 ? 1.0 : 0.0) : (place > 1.5 ? 0.5 : 1.0);
			if (share.x * share.y == 0.0) continue;
			float2 at = centre + float2(x, y);
			float3 o = tex2Dlod(OcclusionSampler, float4((at + 0.5) * GtaoDepth.zw, 0, 0)).rgb;
			float expected = linearZ(min(raw + dot(slope, at * OBF2_GTAO_SCALE - pixel), 1.0));
			float weight = saturate(1.0 - abs(unpackDepth(o.gb) - expected) / tolerance) * share.x * share.y;
			sum += float2(o.r, 1.0) * weight;
		}
	}
	float occlusion = saturate((1.0 - sum.x / sum.y - OBF2_GTAO_IGNORE) / (1.0 - OBF2_GTAO_IGNORE));
	float2 support = OBF2_GTAO_SUPPORT;
	occlusion *= saturate((sum.y - support.x) / (support.y - support.x));
	const float2 behind = OBF2_GTAO_BEHIND;
	occlusion *= saturate((behind.y - (z - front)) / (behind.y - behind.x));
	// What is bright in the picture stands in the sun, also when its shape does not face the sun: grass is made of upright cards, it would get dark roots like logs.
	float light = dot(scene.rgb, float3(0.299, 0.587, 0.114));
	float sunlit = smoothstep(0.18, 0.5, light) * max(smoothstep(0.0, 0.3, dot(nrm, GtaoSun.xyz)), smoothstep(0.3, 0.5, light));
	float2 fogVals = (GtaoUp.w > 0.5 ? OBF2_RADIAL_WAY(front, length(viewPos(uv, front)), GtaoFog, GtaoUp.w) : front) * GtaoFog.xy + GtaoFog.zw;       // switch radialFog: the real distance
	float clear = saturate(max(fogVals.y, GtaoSun.w) - fogVals.x * fogVals.x * fogVals.x);      // calcFog: 1 = no fog. The fog itself is not darkened.
	float fade = saturate((OBF2_GTAO_FADE_END - z) / (OBF2_GTAO_FADE_END - OBF2_GTAO_FADE_START));
	// What kind of surface: there is no list of materials here, but the shape tells it. Walls, vehicles and bare ground are planes, so (almost) all filter samples lie on one plane; grass and
	// leaves never do. And only a wall or a vehicle hides a large part of the sky from the ground beside it. Such corners keep most of their shade in the sun, all the rest loses it.
	float2 deep = lerp(OBF2_GTAO_DEEP_GROUND, OBF2_GTAO_DEEP, saturate(2.0 - 2.5 * abs(dot(nrm, GtaoUp.xyz))));
	float solid = smoothstep(OBF2_GTAO_SOLID.x, OBF2_GTAO_SOLID.y, sum.y) * smoothstep(deep.x, deep.y, occlusion);
	float strength = OBF2_GTAO_STRENGTH * (1.0 - lerp(OBF2_GTAO_SUNKEEP, OBF2_GTAO_SUNKEEP_SOLID, solid) * sunlit) * clear * fade;
	return float4(scene.rgb * max(1.0 - occlusion * strength, OBF2_GTAO_FLOOR), scene.a);
}

#if OBF2_TIER >= 2026 && OBF2_CONTACT_FULL
technique OpenBF2GtaoFull
#else
technique OpenBF2GtaoHalf
#endif
{
	pass P0
	{
		VertexShader = compile vs_2_0 gtaoVS();
		PixelShader  = compile ps_3_0 gtaoPS();   // SM5 on DX11/12 (loops, tex2Dlod)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2KeepDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 gtaoVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GtaoApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 gtaoVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
