// bf2ce-enhanced: light that bounces, shade in corners and short shadows of the sun, all from the finished picture and its depth (openbf2.gfx.enhanced.bounceLight), for "2026 realistic".
// It takes the place of openbf2_gtao.fx there: never draw both. No draw of the world more than before, so the processor has no extra work.
//
//   * a sunny road throws light with its colour on the shaded wall beside it and up under a roof
//   * corners, eaves and the ground under a vehicle get shade, but only the light of the sky is taken away there, never the sun
//   * grass, bushes, trunks, stones and everything else in the picture throw a short shadow of the sun (up to OBF2_BOUNCE_SUN metres). The shadow map of the game has soldiers and vehicles only
//
// Method: visibility bitmask, Therrien, Levesque and Gilet 2023 ("Screen Space Indirect Lighting with Visibility Bitmask"), written from the paper, no code copied. The half circle over a point is
// cut in 32 parts; each thing that is found covers the parts between its front and its back (OBF2_BOUNCE_THICK behind it) and throws its light only through parts that were still free.
//
// Five draws after the solid world and the sky, and BEFORE the volumetric fog, smoke, water, glass, the first person weapon and the HUD:
//   1. OpenBF2BouncePrepare  half size, A8R8G8B8: direction of every surface
//   2. OpenBF2BounceLight    half size, A16B16G16R16F: rgb = light that arrives from things near by, a = free part of the sky
//   3. OpenBF2BounceSmooth   half size, A16B16G16R16F: draw 2 through a filter of 4 x 4 along the surface. At half size this costs a quarter of what it costs in the last draw
//   4. OpenBF2BounceSun      full size, A8R8G8B8: r = sun that is not stopped by something close by, gba = distance. Full size, because the shadow of a blade of grass is thinner than two pixels
//                            Left out when it can find nothing: BOUNCETIME w = 1 and no grass in this frame. OpenBF2BounceApplyOpen is draw 5 then
//   5. OpenBF2BounceApply    full size: the light of the 2 x 2 places next to the pixel, the sun through a filter of 4 x 4, then the light of the pixel is changed
// The game keeps no list of materials, so the light of a pixel is estimated from its brightness (OBF2_BOUNCE_TEXTURE). An error there makes the effect weaker or stronger, it does not make light
// where there is none.
// Inputs by SEMANTIC:
//   TEXLAYER0 scene depth. Draws 1, 2, 3 and 5: before the grass was drawn (grassShade below 2). Draw 4: the depth in which the sun looks for shadows, with the grass or without it
//   TEXLAYER5 scene depth with the grass   TEXLAYER6 the depth that draw 4 had; in draw 4 itself the depth before the grass was drawn
//   The grass of the game is made of long strips. For draw 2 a strip is a wall, so there was a dark line under each of them. Without the grass the ground has the shade of what stands on it,
//   and a blade of grass gets shade and light of the surface right behind it. OpenBF2KeepDepth makes that copy of the depth, just before the grass is drawn.
//   TEXLAYER1 scene copy   TEXLAYER2 target of draw 1   TEXLAYER3 target of draw 2, for the last draw that of draw 3   TEXLAYER4 target of draw 4
//   HAZERIGHT, HAZEUP, HAZEFORWARD, HAZESUN, HAZEFOG, HAZEFOGCOLOR as in openbf2_fogvolume.fx       FOGVSIZE 1/width, 1/height of the scene, 1/width, 1/height of the half-size targets
//   BOUNCEKNOWN x = 1: the level has bounce light worked out beforehand (OpenBF2_BounceMap.hlsli). It holds everything that comes from farther away than two metres, and most of what is near, so this pass adds a fifth of the near light (OBF2_BOUNCE_KNOWN).  y = contrast / 2.2 (realLightContrast)
//               z = 1: the walls have new light maps (objectLight), which hold the near light and the corners too. So upright surfaces get little of both here
//               w = 1: TEXLAYER6 in draw 4 is that depth (an older program does not set it)
//   BOUNCETIME xy = where this frame reads between the places of the pattern (0..1), z = 1: temporal anti-aliasing puts several frames together, so draw 2 needs half the work per frame
//               w = 1: the pictures of the sun (sunMap, thingShadows) have the shadow of every solid thing, so draw 4 looks for grass only
//   VEHICLESHADE, VEHICLECOUNT  the vehicles and soldiers near the camera (vehicleShade): ground, floors and walls beside them see less sky. The light maps know that for houses, but not for things that move
//   SMOKEBALLS, SMOKETHICK, SMOKECOUNT  smoke and dust as soft clouds (smokeShade): they take sun from the last draw, at any distance
//   BOUNCEDETAIL  x = places to each side in draw 2, y = 1: two directions at once also with temporal anti-aliasing (switch bounceDetail)
//   TEXLAYER7, BOUNCETILES  which vehicles and clouds count in each square of 16 x 16 pixels, and where the shade of grass can fall (openbf2_tiles.hlsl, openbf2_tiles_grass.hlsl, switch compute). Only for speed
//   BOUNCESKY  rgb = light of the sky on open ground (OBF2RealLight[1]), w = strength 0..1 (0 = no change)
//   BOUNCESUN  rgb = light of the sun on a surface that looks at it (OBF2RealLight[0]), w = 1: it is known. For the shadow of smoke
//   OBF2SunMap, OBF2HillShade, OBF2FarShade, OBF2ClipToWorld  where the sun reaches a surface, as in the shaders of the world. Only the shadow of smoke asks
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_BOUNCE_SLICES (BounceTime.z > 0.5 && BounceDetail.y < 0.5 ? 1 : 2)
#define OBF2_BOUNCE_STEPS BounceDetail.x // 8 to each side: 2 x 2 x 8 = 32 places
#define OBF2_BOUNCE_SUNSTEPS 20          // not fewer with several frames: a ray then misses blades of grass, and the mean of such rays is too bright
#define OBF2_BOUNCE_LIFT 0.04            // a thing must stand this far above the surface (sine of the angle), so that flat ground gets no shade from itself
#define OBF2_BOUNCE_FADE float2(55.0, 85.0)     // metres
#define OBF2_BOUNCE_BEHIND float2(0.5, 2.0)      // metres: a blade of grass has all the shade of the surface behind it up to the first distance, and none from the second
#define OBF2_BOUNCE_RANGE 128.0          // metres in the distance that draw 4 keeps; must be above OBF2_BOUNCE_FADE
#define OBF2_PI 3.14159265

float4 HazeRight    : HAZERIGHT;
float4 HazeUp       : HAZEUP;
float4 HazeForward  : HAZEFORWARD;
float4 HazeSun      : HAZESUN;
float4 HazeFog      : HAZEFOG;
float4 HazeFogColor : HAZEFOGCOLOR;
float4 FogvSize     : FOGVSIZE;
float4 BounceSky    : BOUNCESKY = { 0.2, 0.22, 0.28, 0.0 };
float4 BounceSun    : BOUNCESUN = { 0.0, 0.0, 0.0, 0.0 };
float4 BounceKnown  : BOUNCEKNOWN;
float4 BounceTime   : BOUNCETIME = { 0.5, 0.5, 0.0, 0.0 };
float4 BounceDetail : BOUNCEDETAIL = { 8.0, 0.0, 0.0, 0.0 };
float4 VehicleShade[96] : VEHICLESHADE;                       // Geom/EnhancedVehicleShade.h, three for each vehicle and soldier
float4 VehicleParts[72] : VEHICLEPARTS;                       // ... six for each vehicle: left, right, bottom, top of four slabs / the cuts between them, under a roof / the filled share of each
float4 VehicleCount : VEHICLECOUNT = { 0.0, 0.0, 0.0, 0.0 };  // x = how many, y = strength (vehicleShade), z = how clear the sky is (0 = clouds, 1 = clear), w = 1: z is known
float4 BounceTiles : BOUNCETILES = { 0.0, 0.0, 0.0, 0.0 };    // 1 / width, 1 / height of TEXLAYER7, 0 = it is not there
#include "shaders/OpenBF2_SmokeShade.hlsli"
#include "shaders/OpenBF2_SunMap.hlsli"
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture NormalTex : TEXLAYER2;
texture LightTex : TEXLAYER3;
texture SunTex : TEXLAYER4;
texture FrontTex : TEXLAYER5;
texture SunDepthTex : TEXLAYER6;
texture TilesTex : TEXLAYER7;
sampler DepthSampler  = sampler_state { Texture = (DepthTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler FrontSampler  = sampler_state { Texture = (FrontTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SunDepthSampler = sampler_state { Texture = (SunDepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler  = sampler_state { Texture = (SceneTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SoftSampler   = sampler_state { Texture = (SceneTex);  MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler TilesSampler  = sampler_state { Texture = (TilesTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler NormalSampler = sampler_state { Texture = (NormalTex); MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler LightSampler  = sampler_state { Texture = (LightTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SunSampler    = sampler_state { Texture = (SunTex);    MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT bounceVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float distanceIn(sampler2D depth, float2 uv) { return HazeUp.w / (tex2Dlod(depth, float4(uv, 0, 0)).r - HazeRight.w); }
float viewZ(float2 uv) { return distanceIn(DepthSampler, uv); }
float3 viewRay(float2 uv) { return (uv.x * 2.0 - 1.0) * HazeRight.xyz + (1.0 - uv.y * 2.0) * HazeUp.xyz + HazeForward.xyz; }      // times z = place relative to the camera
float clearAt(float z, float2 uv)      // calcFog: 1 = no fog
{
	if (HazeForward.w > 0.5) z = OBF2_RADIAL_WAY(z, z * length(viewRay(uv)), HazeFog, HazeForward.w);      // switch radialFog
	float2 v = z * HazeFog.xy + HazeFog.zw;
	return saturate(max(v.y, HazeFogColor.w) - v.x * v.x * v.x);
}
// The picture without the fog of the map before it.
float3 withoutFog(float3 colour, float clear) { return max(colour - HazeFogColor.rgb * (1.0 - clear), 0.0) / max(clear, 0.05); }

// Direction of the surface at a pixel, towards the camera. On each axis the side with the smaller step in depth counts: the other one may lie across an edge.
float3 normalIn(sampler2D depth, float2 uv, float3 p, float z)
{
	float2 px = FogvSize.xy;
	float l = distanceIn(depth, uv - float2(px.x, 0)), r = distanceIn(depth, uv + float2(px.x, 0)), u = distanceIn(depth, uv - float2(0, px.y)), d = distanceIn(depth, uv + float2(0, px.y));
	float3 dx = abs(l - z) < abs(r - z) ? p - viewRay(uv - float2(px.x, 0)) * l : viewRay(uv + float2(px.x, 0)) * r - p;
	float3 dy = abs(u - z) < abs(d - z) ? p - viewRay(uv - float2(0, px.y)) * u : viewRay(uv + float2(0, px.y)) * d - p;      // points down on the screen
	float3 n = cross(dx, dy);
	n *= rsqrt(max(dot(n, n), 1e-30));
	return dot(n, p) > 0.0 ? -n : n;
}
float3 surfaceNormal(float2 uv, float3 p, float z) { return normalIn(DepthSampler, uv, p, z); }

float4 keepPS(VS_OUT i) : COLOR { return tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r; }

float4 preparePS(VS_OUT i) : COLOR
{
	float2 uv = (floor(i.Tex / FogvSize.zw) * 2.0 + 0.5) * FogvSize.xy;                   // the full-size pixel that belongs to this one (the other draws count in the same way)
	float z = viewZ(uv);
	return float4(surfaceNormal(uv, viewRay(uv) * z, z) * 0.5 + 0.5, 1.0);
}

// 0..1 in three parts of 8 bits: a distance up to OBF2_BOUNCE_RANGE is then right to a hundredth of a millimetre.
float3 pack24(float v)
{
	v = saturate(v) * 255.0;
	float rest = frac(v) * 255.0;
	return float3(floor(v) / 255.0, floor(rest) / 255.0, frac(rest));
}
float unpack24(float3 v) { return v.x + (v.y + v.z / 255.0) / 255.0; }

float3 normalAt(float2 uv) { return normalize(tex2Dlod(NormalSampler, float4((floor(uv / FogvSize.xy * 0.5) + 0.5) * FogvSize.zw, 0, 0)).xyz * 2.0 - 1.0 + 1e-5); }

float4 tilesAt(float2 pixel) { return tex2Dlod(TilesSampler, float4((floor(pixel / 16.0) + 0.5) * BounceTiles.xy, 0, 0)); }

// 1 = the sun arrives, 0 = something in the picture close by stands before it.
float sunNear(float3 p, float3 n, float z, float jitter)
{
	float facing = dot(n, HazeSun.xyz);
	if (facing <= 0.03) return 1.0;                                                        // looks away from the sun: it has no sun to lose
	float2 tan2 = float2(dot(HazeRight.xyz, HazeRight.xyz), dot(HazeUp.xyz, HazeUp.xyz));
	float bias = 0.008 + 0.0012 * z;
	float3 from = p + n * bias * 2.0;
	float open = 1.0;
	const int steps = OBF2_BOUNCE_SUNSTEPS;
	for (int k = 0; k < steps; ++k)
	{
		float t = (float(k) + jitter) / float(steps);
		t = t * (0.25 + 0.75 * t);                                                         // short steps at the foot, where grass and stones touch the ground
		float3 q = from + HazeSun.xyz * (OBF2_BOUNCE_SUN * t);
		float qz = dot(q, HazeForward.xyz);
		if (qz < 0.1) break;
		float2 ndc = float2(dot(q, HazeRight.xyz), dot(q, HazeUp.xyz)) / (tan2 * qz);
		if (max(abs(ndc.x), abs(ndc.y)) > 1.0) break;
		float2 there = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
		float front = viewZ(there), behind = qz - front;
		if (behind > bias && behind < OBF2_BOUNCE_SUN_THICK + 0.01 * z)
		{
			bool grass = BounceKnown.w > 0.5 && distanceIn(SunDepthSampler, there) > front * 1.0005 + 0.002;
			// How thick a thing is cannot be seen here. A thin rail counted as a decimetre, and a low sun drew a grey band with a straight edge above its real shadow (Gulf of Oman, the locomotive).
			if (BounceKnown.w > 0.5 && BounceTime.w > 0.5 && !grass) continue;
			open = t * t;                                                                  // the end of the shadow is soft. The first thing on the way counts: the later ones give more light
			// Grass is made of long strips that are solid at the foot, so each strip had a black band on the ground before it. Real grass stands in tufts, and light goes between and through the blades.
			if (grass) open = lerp(1.0, open, OBF2_BOUNCE_GRASS);
			break;
		}
	}
	return open;
}

float4 lightPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float2 uv = (own * 2.0 + 0.5) * FogvSize.xy;
	float z = viewZ(uv);
	const float2 fade = OBF2_BOUNCE_FADE;
	if (z >= fade.y) return float4(0.0, 0.0, 0.0, 1.0);                                    // far away and sky: nothing changes
	float3 p = viewRay(uv) * z, v = normalize(-p);
	float reach = min(OBF2_BOUNCE_REACH, 2.0);                                                 // light from farther away is in the .bounce file of the level, or in the table of the map (OBF2_RealWall, OBF2_GroundBounce)
	float3 n = normalize(tex2Dlod(NormalSampler, float4((own + 0.5) * FogvSize.zw, 0, 0)).xyz * 2.0 - 1.0);
	float wide = sqrt(dot(HazeRight.xyz, HazeRight.xyz)), tall = sqrt(dot(HazeUp.xyz, HazeUp.xyz));
	float3 right = HazeRight.xyz / wide, up = HazeUp.xyz / tall;
	float2 radius = min(reach * 0.5 / (z * float2(wide, tall)), float2(0.35, 0.35)) / FogvSize.xy;      // in pixels; limited, so that near things do not search the whole picture
	// pattern of 4 x 4 pixels, as in openbf2_gtao.fx: the filter of the last draw sees each of the 16 angles once
	float2 cell = fmod(own, 4.0);
	float turn = (fmod(cell.x + cell.y, 4.0) * 4.0 + cell.x + BounceTime.x) / 16.0;
	float shift = (fmod(cell.y - cell.x + 4.0, 4.0) + BounceTime.y) / 4.0;
	const int slices = OBF2_BOUNCE_SLICES;
	float3 light = float3(0.0, 0.0, 0.0);
	float shade = 0.0, open = 0.0;
	for (int s = 0; s < slices; ++s)
	{
		float phi = (float(s) + turn) * (OBF2_PI / float(slices));
		float2 dir = float2(cos(phi), sin(phi));                                           // on the screen, y points down
		float3 dirW = right * dir.x - up * dir.y;
		float3 ortho = dirW - v * dot(dirW, v);
		float3 axis = normalize(cross(dirW, v));
		float3 flat = n - axis * dot(n, axis);                                             // the normal in the plane of this slice
		float len = max(length(flat), 1e-4);
		float cosN = clamp(dot(flat, v) / len, -1.0, 1.0);
		float angleN = (dot(ortho, flat) < 0.0 ? -1.0 : 1.0) * acos(cosN);
		open += len * (cosN + angleN * sin(angleN));                                       // what an empty half circle gives
		uint covered = 0u;
		const int places = int(OBF2_BOUNCE_STEPS * 2.0 + 0.5);
		[loop] for (int k = 0; k < places; ++k)
		{
			float side = (k & 1) ? 1.0 : -1.0;
			float t = (float(k / 2) + shift) / OBF2_BOUNCE_STEPS;
			float2 at = uv + side * floor(dir * radius * (t * t) + dir + 0.5) * FogvSize.xy;
			if (at.x < 0.0 || at.y < 0.0 || at.x > 1.0 || at.y > 1.0) continue;
			float3 d = viewRay(at) * viewZ(at) - p;
			float far = length(d);
			if (far > reach || far < 1e-4) continue;
			float3 l = d / far;
			float lift = dot(n, l);
			float along = dot(l, v);
			// the angles of front and back from the view direction, then as a part (0..1) of the half circle round the normal
			float2 angle = float2(acos(clamp(along, -1.0, 1.0)), acos(clamp(dot(normalize(d - v * OBF2_BOUNCE_THICK), v), -1.0, 1.0)));
			float2 part = saturate((side * angle - angleN) / OBF2_PI + 0.5);
			int first = int(min(part.x, part.y) * 32.0 + 0.5), last = int(max(part.x, part.y) * 32.0 + 0.5);
			int count = last - first;
			if (count <= 0) continue;
			uint bits = (count >= 32 ? 0xffffffffu : ((1u << uint(count)) - 1u)) << uint(first);
			float share = float(countbits(bits & ~covered)) * (OBF2_PI / 32.0);
			covered |= bits;
			share *= saturate(lift) * sqrt(saturate(1.0 - along * along));                 // the usual weight for light on a surface, and the wedge shape of a slice
			if (share <= 0.0) continue;
			shade += share * saturate((lift - OBF2_BOUNCE_LIFT) / OBF2_BOUNCE_LIFT) * saturate((OBF2_BOUNCE_SHADE - far) / (0.6 * OBF2_BOUNCE_SHADE));
			float front = saturate(dot(normalAt(at), -l) * 6.0) * saturate((reach - far) / (0.4 * reach));      // a thing that shows its back throws nothing here
			if (front <= 0.0) continue;
			float3 colour = withoutFog(min(tex2Dlod(SoftSampler, float4(at + 0.5 * FogvSize.xy, 0, 0)).rgb, 2.0), clearAt(z, at));      // between four pixels: their mean. At most 2: the edge of a wall in front of the sun must not shine like the sun
			light += pow(colour, 2.2) * (share * front);
		}
	}
	light /= open;
	float free = 1.0 - saturate(shade / open);
	return float4(min(light, 4.0), free);
}

// The 4 x 4 places of the pattern, put together along the surface: every one of the 16 angles counts once. The window goes from two places to the left of this one to one to the right of it, so its
// middle lies half a place to the left. The last draw takes the mean of two such windows where that is needed.
float4 smoothPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float2 uv = (own * 2.0 + 0.5) * FogvSize.xy;
	float z = viewZ(uv);
	const float2 fade = OBF2_BOUNCE_FADE;
	if (z >= fade.y) return float4(0.0, 0.0, 0.0, 1.0);
	float3 p = viewRay(uv) * z;
	float3 n = normalize(tex2Dlod(NormalSampler, float4((own + 0.5) * FogvSize.zw, 0, 0)).xyz * 2.0 - 1.0);
	float3 light = float3(0.0, 0.0, 0.0);
	float2 sum = float2(0.0, 1e-4);                                                        // free sky, weight
	for (int y = -2; y <= 1; ++y)
	{
		for (int x = -2; x <= 1; ++x)
		{
			float2 at = own + float2(x, y), there = (at * 2.0 + 0.5) * FogvSize.xy;
			float3 q = viewRay(there) * viewZ(there) - p;
			float weight = saturate(1.0 - abs(dot(q, n)) / (0.02 + 0.006 * z));             // on the plane of this place
			float4 o = tex2Dlod(LightSampler, float4((at + 0.5) * FogvSize.zw, 0, 0));
			light += o.rgb * weight;
			sum += float2(o.a, 1.0) * weight;
		}
	}
	float trust = saturate((sum.y - 1.0) / 3.0);                                           // a leaf or a wire with no neighbour on its plane stays as it is
	return float4(light / sum.y * trust, lerp(1.0, sum.x / sum.y, trust));
}

float obf2Bright(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

// Light of a pixel, from its brightness: colour = texture * light ^ power (OpenBF2_RealLight.hlsli). The texture is not known, so one of middle brightness is taken.
float lightOf(float3 surface) { return clamp(pow(max(obf2Bright(surface), 1e-3) / OBF2_BOUNCE_TEXTURE, 1.0 / max(BounceKnown.y, 0.4)), 0.02, 1.6); }
float lightOfSky() { return 1.2 * obf2Bright(BounceSky.rgb); }                            // what lies above it comes from the sun

// 1 = leaves, wires: things narrower than a pixel or two, where the direction of the surface says nothing. A flat side has the same step in 1 / distance on both sides of the pixel, whatever its direction,
// and the edge of a house breaks that on one axis only. z = distance ahead. In metres that the pixel stands out from the line between its neighbours.
float roughAt(float2 uv, float z)
{
	float2 px = FogvSize.xy;
	float2 out2 = float2(1.0 / distanceIn(DepthSampler, uv - float2(px.x, 0)) + 1.0 / distanceIn(DepthSampler, uv + float2(px.x, 0)), 1.0 / distanceIn(DepthSampler, uv - float2(0, px.y)) + 1.0 / distanceIn(DepthSampler, uv + float2(0, px.y)));
	out2 = abs(out2 - 2.0 / z) * z * z;
	return saturate(min(out2.x, out2.y) / (0.1 + 0.003 * z) - 1.0);
}

// Share of the direct sun that houses, trees, hills, soldiers and vehicles leave to a surface (x), and how far this is known (y). Four reads for each picture: the soft edge of the real shadow is not needed, since
// smoke only makes the light of the sun weaker that is there. lift = metres between a thing and its own finest mesh in the pictures.
float2 sunOn(float3 place, float3 n, float eye, float rough)
{
	const float2 fade = OBF2_FARSHADE_FADE;
	float sharp = obf2SunMapKnown(place, 0), wide = obf2SunMapKnown(place, OBF2_SUNMAP_WIDE), sun = 1.0;
	float beyond = OBF2FarShade[1].w > 0.0 ? smoothstep(fade.x, fade.y, eye) : 0.0;
	float lift = 0.05 + OBF2_SUNMAP_SIMPLER * smoothstep(12.0, 45.0, eye);
	const int m = sharp > 0.5 ? 0 : OBF2_SUNMAP_WIDE;
	const float known = sharp > 0.5 ? 1.0 : wide;
	// In a crown the leaves lie over each other: what stands less than three metres before a leaf is the tree itself, and all its leaves get the same answer.
	[branch] if (known > 0.0) sun = lerp(1.0, obf2SunMapFourQuick(obf2SunMapPlace(place + n * (lift + (m > 0 ? 0.1 : 0.0)), m), float2(0.0, 0.0), 0.03 + 3.0 * rough, m), known);
	[branch] if (sun > 0.0) sun = min(sun, min(OBF2_HillSun(place), OBF2_FarSun(place, 1.0 + 5.0 * rough)));
	[branch] if (sun > 0.0) sun = min(sun, OBF2_ThingPlant(1.0, place + n * lift));
	return float2(sun, max(known, beyond));
}

// x = share of the sun in the light of a place, y = how far the pictures of the sun know that place. p = place relative to the camera, n = its direction, z = distance ahead.
// The light of the level, the direction of the surface and the pictures of the sun give it. Only when BounceSun.w = 1.
float2 shareOfSun(float3 p, float3 n, float z, float2 uv)
{
	float rough = roughAt(uv, z);
	float facing = lerp(saturate(dot(n, HazeSun.xyz)), saturate(HazeSun.y), smoothstep(250.0, 500.0, z));      // far away the depth is too coarse for a direction
	float2 there = sunOn(p + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), n, length(p), rough);
	float sun = obf2Bright(BounceSun.rgb) * lerp(facing, 0.5, rough) * there.x;
	return float2(sun / (sun + lightOfSky()), there.y);
}
// The old guess of that share, from the brightness of the pixel alone: right on ground of middle brightness, nothing on asphalt in the sun, too much on pale sand in the shade.
float guessOfSun(float now) { return (now - min(now, lightOfSky())) / now; }
// True when the pictures of the sun hold every solid thing, the moving ones too. Else a place under a vehicle would count as sunny.
bool sunIsKnown() { return BounceSun.w > 0.5 && BounceTime.w > 0.5; }

float4 sunPS(VS_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / FogvSize.xy), uv = (pixel + 0.5) * FogvSize.xy;
	float z = viewZ(uv);
	const float2 fade = OBF2_BOUNCE_FADE;
	const float3 away = pack24(z / OBF2_BOUNCE_RANGE);
	if (z >= fade.y) return float4(1.0, away);
	[branch] if (BounceTiles.x > 0.0) if (tilesAt(pixel).x < 0.0) return float4(1.0, away);      // no grass near enough towards the sun: openbf2_tiles_grass.hlsl
	// A pixel with no light above that of the sky has no sun to lose: no search. The largest distance tells the filter of the last draw to leave it out. Well below the limit only, so that a dark spot
	// in a sunny ground texture still helps its neighbours. Asphalt and other dark ground looks like that in the full sun too, so there the pictures of the sun are asked first.
	float3 p = viewRay(uv) * z, n = surfaceNormal(uv, p, z);
	[branch] if (lightOf(withoutFog(tex2Dlod(SceneSampler, float4(uv, 0, 0)).rgb, clearAt(z, uv))) < 0.8 * lightOfSky())
	{
		float2 share = float2(0.0, 0.0);
		[branch] if (sunIsKnown()) share = shareOfSun(p, n, z, uv);
		if (share.x * share.y < 0.02) return float4(1.0, 1.0, 1.0, 1.0);
	}
	// each pixel of a 4 x 4 square starts at another place, neighbours far apart; the filter of the last draw puts the 16 together
	float2 a = fmod(pixel, 2.0), b = floor(fmod(pixel, 4.0) * 0.5);
	float jitter = (4.0 * fmod(2.0 * a.x + 3.0 * a.y, 4.0) + fmod(2.0 * b.x + 3.0 * b.y, 4.0) + BounceTime.x) / 16.0;
	float sun = sunNear(p, n, z, jitter);
	return float4(sun, away);
}

// 1 = what was worked out for the surface behind the grass counts for the grass too, 0 = it is too far behind. 1 where there is no grass.
float sharedWith(float ground, float front)
{
	const float2 behind = OBF2_BOUNCE_BEHIND;
	return saturate((behind.y - (ground - front)) / (behind.y - behind.x));
}

// Light of an even sky that something flat with straight edges hides from a surface that looks to n: Lambert's sum over its edges, times 2 pi. This is the share of one edge.
float hiddenByEdge(float3 a, float3 b, float3 n)
{
	float3 c = cross(a, b);
	float wide = length(c);
	return wide < 1e-7 ? 0.0 : atan2(wide, dot(a, b)) * dot(c, n) / wide;
}
// Four corners as seen from the surface, in a circle. Only the part before the surface counts: the edges are cut there, and one more edge closes the cut.
float hiddenByFace(float3 v0, float3 v1, float3 v2, float3 v3, float3 n)
{
	float3 v[4] = { v0, v1, v2, v3 };
	float4 up = float4(dot(v0, n), dot(v1, n), dot(v2, n), dot(v3, n));
	if (all(up <= 0.0)) return 0.0;
	float sum = 0.0;
	float3 leaves = float3(0.0, 0.0, 0.0), enters = float3(0.0, 0.0, 0.0);
	[unroll] for (int i = 0; i < 4; ++i)
	{
		int next = (i + 1) & 3;
		float3 a = v[i], b = v[next];
		float da = up[i], db = up[next];
		if (da <= 0.0 && db <= 0.0) continue;
		if (da <= 0.0 || db <= 0.0)
		{
			float3 cut = a + (b - a) * (da / (da - db));
			if (da > 0.0) { leaves = cut; b = cut; }
			else { enters = cut; a = cut; }
		}
		sum += hiddenByEdge(a, b, n);
	}
	if (any(up <= 0.0)) sum += hiddenByEdge(leaves, enters, n);
	return abs(sum);
}
// The same for all sides of a box that the surface sees. at = the surface, x, z = left and right, back and front, low, top = height over the surface, look = its normal, hasBack, hasFront = whether these two sides are there.
// The sides touch each other in the sky, so the sum is right. Only what is higher than the surface counts: the sky is up there.
float hiddenByBox(float2 x, float2 z, float low, float top, float3 look, bool hasBack, bool hasFront)
{
	bool outX = x.x > 0.0 || x.y < 0.0, outZ = (z.x > 0.0 && hasBack) || (z.y < 0.0 && hasFront), under = x.x <= 0.0 && x.y >= 0.0 && z.x <= 0.0 && z.y >= 0.0;
	float part = 0.0;
	low = max(low, 0.0);
	[branch] if (low > 0.02 || under)                                                          // its bottom
	{
		float h = max(low, 0.02);
		part = hiddenByFace(float3(x.x, h, z.x), float3(x.y, h, z.x), float3(x.y, h, z.y), float3(x.x, h, z.y), look);
	}
	[branch] if (outX)
	{
		float d = x.x > 0.0 ? max(x.x, 0.01) : min(x.y, -0.01);
		part += hiddenByFace(float3(d, low, z.x), float3(d, low, z.y), float3(d, top, z.y), float3(d, top, z.x), look);
	}
	[branch] if (outZ)
	{
		float d = z.x > 0.0 ? max(z.x, 0.01) : min(z.y, -0.01);
		part += hiddenByFace(float3(x.x, low, d), float3(x.y, low, d), float3(x.y, top, d), float3(x.x, top, d), look);
	}
	return part / (2.0 * OBF2_PI);
}

// Metres. The lowest slab of a low car lies a hand over the ground, and a flat lid that close throws a shade with a hard straight edge. A real car stands on four wheels with air between them, so the floor counts as
// this high at least, but not more than half as high as the top of the slab.
#define VEHICLE_FLOOR 0.3

// Which of them can matter at this pixel: a bit for each, x = vehicles and soldiers, yz = clouds of smoke 0 to 31 and 32 to 63. openbf2_tiles.hlsl has asked them for each square of 16 x 16 pixels.
// Without its answer all of them. open = no grass shades this pixel or one round it.
uint3 thingsAt(float2 pixel, out bool open)
{
	open = false;
	const uint vehicles = min(uint(VehicleCount.x + 0.5), 32u), clouds = min(uint(SmokeCount.x + 0.5), 64u);
	uint3 all_ = uint3(vehicles > 31u ? 0xffffffffu : (1u << vehicles) - 1u, clouds > 31u ? 0xffffffffu : (1u << clouds) - 1u, clouds > 63u ? 0xffffffffu : clouds > 32u ? (1u << (clouds - 32u)) - 1u : 0u);
	[branch] if (BounceTiles.x > 0.0)
	{
		const float4 stored = tilesAt(pixel);
		const uint4 found = uint4(stored < 0.0 ? -stored - 1.0 : stored);                  // whole numbers, exact
		open = stored.y < 0.0;
		all_ &= uint3(found.x | (found.y << 24), ((found.y >> 8) & 0xffffu) | (found.z << 16), ((found.z >> 16) & 0xffu) | (found.w << 8));
	}
	return all_;
}

float vehicleHides(float3 p, float3 n, uint things)
{
	float hidden = 0.0;
	[loop] while (things != 0u)
	{
		const int k = firstbitlow(things);
		things &= things - 1u;
		float4 a = VehicleShade[k * 3], b = VehicleShade[k * 3 + 1], c = VehicleShade[k * 3 + 2];
		bool soldier = c.w < 0.0;
		float3 q = p - a.xyz, up = cross(c.xyz, b.xyz), at = float3(dot(q, b.xyz), dot(q, up), dot(q, c.xyz)), size = float3(a.w, b.w, abs(c.w));
		float top = size.y - at.y, low = -size.y - at.y;                                   // metres from this place up to the top and to the bottom of the box
		float away = length(max(abs(at.xz) - size.xz, 0.0)), reach = 4.0 * top;
		float itself = 1.0;
		[branch] if (soldier)
		{
			// Nobody hides better than before: a soldier gets nothing from this, not from another one and not from a vehicle either.
			if (all(abs(at) <= size + 0.18)) itself = saturate(1.0 + low / min(0.2, 0.5 * size.y));
			if (itself <= 0.0) return 0.0;
		}
		[branch] if (top <= 0.05 || away >= reach) continue;
		float3 look = float3(dot(n, b.xyz), dot(n, up), dot(n, c.xyz));
		float part = 0.0;
		[branch] if (soldier) part = saturate(hiddenByBox(float2(-size.x, size.x) - at.x, float2(-size.z, size.z) - at.z, low, top, look, true, true));
		else
		{
			// The vehicle itself, or its floor. Ground lies below the bottom of the box, or a little above it where the tracks sank in. The shade ends softly: with a hard end there was a line across
			// the wheels. A wall or a road beside the box is not the vehicle, and neither is flat ground low down in it, beside the body: a wreck often stands half in the ground.
			float other = max(saturate(away * 4.0), saturate(10.0 * look.y - 8.0) * saturate(-4.0 * at.y / size.y - 1.0));
			itself = saturate(1.0 + (low + 0.25 * OBF2_VEHICLE_INSIDE) / (0.75 * OBF2_VEHICLE_INSIDE));
			if (max(itself, other) <= 0.0) continue;
			// The four slabs of the body, from its back to its front (Geom/EnhancedVehicleShade.cpp). Only the first one has a back and only the last one a front: the others touch.
			float4 cuts = VehicleParts[k * 6 + 4], filled = VehicleParts[k * 6 + 5];
			float back = -size.z;
			[loop] for (int s = 0; s < 4; ++s)
			{
				float4 slab = VehicleParts[k * 6 + s];
				float front = s == 3 ? size.z : cuts[s];
				bool over = at.x > slab.x && at.x < slab.y && at.z > back && at.z < front;       // under the body or in it
				[branch] if (slab.w - at.y > 0.05 && slab.y - slab.x > 0.1)
					part += filled[s] * (over ? itself : max(itself, other)) * hiddenByBox(slab.xy - at.x, float2(back, front) - at.z, max(slab.z - at.y, min(VEHICLE_FLOOR, 0.5 * (slab.w - at.y))), slab.w - at.y, look, s == 0, s == 3);
				back = front;
			}
			part = saturate(part);
			part *= lerp(1.0, part, cuts.w);                                                // under a roof the light comes from the side: what the vehicle hides from above was dark before
			itself = 1.0;                                                                   // counted above
		}
		part *= itself * saturate(3.0 - 3.0 * away / reach);
		hidden = 1.0 - (1.0 - hidden) * (1.0 - part);
	}
	return hidden * OBF2_VEHICLE_SHADE;
}

// Part of the sun that comes through smoke and dust. A place inside a cloud, or on the far side of it, has only a part of the cloud before it, or none.
float throughSmoke(float3 p, uint2 clouds)
{
	float thick = 0.0;
	[loop] while ((clouds.x | clouds.y) != 0u)
	{
		const int k = clouds.x != 0u ? firstbitlow(clouds.x) : 32 + firstbitlow(clouds.y);
		if (clouds.x != 0u) clouds.x &= clouds.x - 1u; else clouds.y &= clouds.y - 1u;
		float4 ball = SmokeBalls[k];
		float3 to = ball.xyz - p;
		float along = dot(to, HazeSun.xyz), power = (dot(to, to) - along * along) * ball.w;
		[branch] if (power > OBF2_SMOKE_REACH) continue;
		float size = sqrt(ball.w);
		thick += obf2SmokeCover((HazeSun.xyz * along - to) * size, power) * smoothstep(-1.6, 1.6, along * size) * SmokeThick[k >> 2][k & 3];
	}
	// smokeShade 2: what reaches the ground through a round cloud of grey smoke, followed light by light (test-smoke-light.py): 0.60 for a thickness of 1.5, 0.38 for 3, 0.24 for 5. Thin smoke throws most
	// of the light on to the ground, thick smoke stops nearly all. With 0.6 thin smoke is right, and thick smoke leaves half of the sun.
	return SmokeCount.z > 0.5 ? 1.0 / (1.0 + OBF2_SMOKE_THROUGH * thick) : lerp(1.0, exp(-thick), OBF2_SMOKE_SHADE * SmokeCount.y);
}

// Brightness that is left in the picture when only `smoke` of the sun comes through. now = light as told from the brightness of the pixel, share = shareOfSun of this place, free = share of the sun that
// short shadows leave.
// Before 26 December 2026 the share was told from the brightness of the pixel. On asphalt and other dark ground there was no sun left to take then, and the shadow of smoke was not to be seen. A place in
// the shade has no sun to lose and stays as it is. Where no picture of the sun knows the place, the old guess counts.
float throughSmokeLit(float smoke, float now, float2 share, float free)
{
	return pow(1.0 - lerp(guessOfSun(now), share.x, share.y) * free * (1.0 - smoke), max(BounceKnown.y, 0.4));
}

float4 applyWith(VS_OUT i, const bool sunDrawn)      // false: draw 4 was left out, the sun is free everywhere
{
	float2 pixel = floor(i.Tex / FogvSize.xy);
	float2 uv = (pixel + 0.5) * FogvSize.xy;
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float z = viewZ(uv), front = distanceIn(FrontSampler, uv), sunZ = distanceIn(SunDepthSampler, uv);      // the ground, the grass before it, and the one that draw 4 used
	const float2 fade = OBF2_BOUNCE_FADE;
	if (BounceSky.w <= 0.0) return scene;
	const float power = max(BounceKnown.y, 0.4);
	float clear = clearAt(front, uv), smoke = 1.0;
	bool open;
	const uint3 things = thingsAt(pixel, open);
	[branch] if ((things.y | things.z) != 0u)
	{
		// The sky lies behind the fog of the map: it gets nothing. Under clouds there is no sun to stop.
		float part = saturate((clear - HazeFogColor.w) * 8.0) * (VehicleCount.w > 0.5 ? VehicleCount.z : 1.0);
		[branch] if (part > 0.0) smoke = lerp(1.0, throughSmoke(viewRay(uv) * front, things.yz), part);
	}
	[branch] if (min(z, sunZ) >= fade.y)                                                   // far away: only the shadow of smoke
	{
		if (smoke > 0.998) return scene;
		float3 far = withoutFog(scene.rgb, clear), at = viewRay(uv) * front;
		float2 there = float2(0.0, 0.0);
		[branch] if (BounceSun.w > 0.5) there = shareOfSun(at, normalIn(FrontSampler, uv, at, front), front, uv);
		far *= throughSmokeLit(smoke, lightOf(far), there, 1.0);
		return float4(far * clear + HazeFogColor.rgb * (1.0 - clear), scene.a);
	}
	float3 p = viewRay(uv) * z;
	float3 n = surfaceNormal(uv, p, z);
	float3 sunP = viewRay(uv) * sunZ, sunN = n;
	[branch] if (sunZ != z) sunN = normalIn(SunDepthSampler, uv, sunP, sunZ);              // a blade of grass: another surface
	float2 centre = floor(pixel * 0.5), between = pixel - centre * 2.0;
	float3 light = float3(0.0, 0.0, 0.0);
	float2 sum = float2(1e-6, 1e-6), sunSum = float2(0.0, 1e-4);                           // free sky, weight; sun, weight
	// The windows of draw 3 at this place and at the next one. Together their middle is this pixel: at an even pixel the mean of both, at an odd one the next one alone. The other one counts a little,
	// so that a pixel at the edge of a wall has a value when the next place lies on something else.
	for (int y = 0; y <= 1; ++y)
	{
		for (int x = 0; x <= 1; ++x)
		{
			float2 low = float2(x, y);
			float2 share = lerp(float2(0.5, 0.5), 0.06 + 0.88 * low, between);
			float2 at = centre + low, there = (at * 2.0 + 0.5) * FogvSize.xy;
			float3 q = viewRay(there) * viewZ(there) - p;
			float weight = saturate(1.0 - abs(dot(q, n)) / (0.02 + 0.006 * z)) * share.x * share.y;      // on the plane of this pixel
			float4 o = tex2Dlod(LightSampler, float4((at + 0.5) * FogvSize.zw, 0, 0));
			light += o.rgb * weight;
			sum += float2(o.a, 1.0) * weight;
		}
	}
	light /= sum.y;
	[branch] if (open) sunSum = float2(1.0, 1.0);
	else if (sunDrawn) for (int v = -1; v <= 2; ++v)                                       // 4 x 4 pixels: each start of the ray counts once
	{
		for (int u = -1; u <= 2; ++u)
		{
			float2 there = uv + float2(u, v) * FogvSize.xy;
			float4 o = tex2Dlod(SunSampler, float4(there, 0, 0));
			float3 q = viewRay(there) * (unpack24(o.gba) * OBF2_BOUNCE_RANGE) - sunP;
			float weight = saturate(1.0 - abs(dot(q, sunN)) / (0.01 + 0.004 * sunZ)) + 1e-3;
			sunSum += float2(o.r, 1.0) * weight;
		}
	}
	float trust = saturate(sum.y * 200.0) * saturate((fade.y - z) / (fade.y - fade.x)) * sharedWith(z, front) * BounceSky.w;      // 0: none of the four places lies on this surface
	// Under clouds all the light comes from the sky, and the light maps are too coarse for the shade right in a corner: more of it then.
	float free = lerp(1.0, sum.x / sum.y, trust * (VehicleCount.w > 0.5 ? lerp(OBF2_BOUNCE_AO_GREY, OBF2_BOUNCE_AO, VehicleCount.z) : OBF2_BOUNCE_AO)), sun = sunDrawn ? lerp(1.0, sunSum.x / sunSum.y, saturate((fade.y - sunZ) / (fade.y - fade.x)) * sharedWith(sunZ, front) * BounceSky.w) : 1.0;
	light *= trust * OBF2_BOUNCE_STRENGTH;
	// Walls whose light maps know their corners already. A little stays, for vehicles and soldiers near them. Ground and flat roofs keep all of that shade: their light is worked out for points two metres apart.
	float keep = 1.0 - BounceKnown.z * OBF2_BOUNCE_KNOWN * saturate(1.6 - 2.0 * abs(n.y));
	// The file of the level holds the light of the sunny ground for everything, also for vehicles, soldiers and the ground itself: with all of it here too it counted twice, and the lower side of a
	// tyre over a sunny street shone (Mashtuur City, 2026-12-25). What is left is for things that move, which the file does not know.
	light *= 1.0 - BounceKnown.x * OBF2_BOUNCE_KNOWN;
	free = lerp(1.0, free, keep);
	[branch] if (things.x != 0u)                                                           // the darker one of both: near its tracks they have found the same vehicle
	{
		float hides = vehicleHides(p, n, things.x) * VehicleCount.y * saturate((fade.y - z) / (fade.y - fade.x)) * sharedWith(z, front) * BounceSky.w;
		free = min(free, 1.0 - hides);
		// The light of a pixel is an estimate, so on pale sand a part of the sky's light counts as sun. Right under a vehicle there is no sun: that part goes too.
		sun *= 1.0 - OBF2_VEHICLE_UNDER * saturate((hides - 0.7) * 5.0);
	}

	// Something narrower than two metres with free space on both sides (soldier, pole): it never gets darker than it was, so nobody hides better than before. Light may fall on it.
	[branch] if (min(free, sun) < 0.998)
	{
		float metre = 0.5 / (z * sqrt(dot(HazeRight.xyz, HazeRight.xyz)));
		float2 one = float2(metre * 0.6, 0.0), two = float2(metre * 1.2, 0.0);
		float narrow = saturate((max(min(viewZ(uv - one), viewZ(uv + one)), min(viewZ(uv - two), viewZ(uv + two))) - z) * 2.0 - 1.0) * saturate(2.0 - 2.5 * abs(n.y));
		free = lerp(free, 1.0, narrow);
		sun = lerp(sun, 1.0, narrow);
	}
	float3 surface = withoutFog(scene.rgb, clear);
	float now = lightOf(surface);
	// How much of the light is sun: that part gets the short shadows, the rest gets the shade of the corners. On dark ground in the sun the guess finds too little sun, or none, so corners were too dark
	// there and short shadows too weak. The known share counts where it is the larger one. In the shade it is nothing, and a place there keeps the guess. No search where the answer changes nothing.
	float guess = guessOfSun(now), direct = obf2Bright(BounceSun.rgb) * saturate(dot(n, HazeSun.xyz));
	float2 known = float2(0.0, 0.0);
	[branch] if (BounceSun.w > 0.5 && (smoke < 0.998 || (sunIsKnown() && abs(free - sun) > 0.008 && direct > guess * (direct + lightOfSky())))) known = shareOfSun(viewRay(uv) * front, n, z, uv);
	float dim = smoke < 0.998 ? throughSmokeLit(smoke, now, known, sun) : 1.0;             // a soldier too: the ground round it gets darker as well
	float share = sunIsKnown() ? lerp(guess, max(guess, known.x), known.y) : guess;
	float3 after = max(now * lerp(free, sun, share), 0.004) + light;
	after /= now;
	float brighter = max(obf2Bright(after), 1e-4);
	surface *= min(pow(brighter, power) * pow(after / brighter, 1.0 / 2.2), 3.0) * dim;           // contrast for the brightness only, as obf2Film (OpenBF2_RealLight.hlsli)
	return float4(max(surface * clear + HazeFogColor.rgb * (1.0 - clear), 0.0), scene.a);        // light above white stays for the float scene; an 8-bit target cuts it itself
}

float4 applyPS(VS_OUT i) : COLOR { return applyWith(i, true); }
float4 applyOpenPS(VS_OUT i) : COLOR { return applyWith(i, false); }

technique OpenBF2KeepDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BouncePrepare
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 preparePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BounceLight
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 lightPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BounceSmooth
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 smoothPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BounceSun
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 sunPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BounceApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

// Without draw 4, see its line at the top
technique OpenBF2BounceApplyOpen
{
	pass P0
	{
		VertexShader = compile vs_2_0 bounceVS();
		PixelShader  = compile ps_3_0 applyOpenPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
