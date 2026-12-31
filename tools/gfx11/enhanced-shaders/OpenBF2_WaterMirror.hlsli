// OpenBF2: calm water mirrors what stands on its banks (openbf2.gfx.enhanced.waterMirror, off by default). Own code from the usual "screen space reflection" method.
// Include after OpenBF2_WaterLook.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The mirrored ray of a water pixel is followed through the picture that openbf2_watersource.fx made just before the water. Where it meets something, the water shows that
// colour; everywhere else it shows the sky map of the original game, in "2026 realistic" the sky of the picture where the ray leaves for a place in it. So the water can only mirror what is in the picture already: nobody sees round a corner with it.
// Only the mirrored COLOUR changes. How much the water mirrors (openbf2.gfx.enhanced.waterFresnel) stays.
//
//   OBF2WaterSource      texture: rgb = the scene without water, a = distance along the view in metres
//   OBF2WaterMirror[4]   0..2: rows x, y, w of the view-projection, dot(row, float4(world, 1));  3: x = strength (0 = off), y, z = size of the texture, w = 1: colour by depth (OpenBF2_WaterDepth.hlsli)
#ifndef OBF2_WATERMIRROR_HLSLI
#define OBF2_WATERMIRROR_HLSLI

texture OBF2WaterSource;
sampler OBF2WaterSourceSampler = sampler_state { Texture = (OBF2WaterSource); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2WaterMirror[4];
static float4 OBF2WaterFogAway = float4(0, 0, 0, 1);     // "2026 realistic": colour and clear part (1 = no fog) of the fog that the water gets after this. 1 = the picture is used as it is

// Place in the texture (xy) and distance along the view (z) of a point on the ray.
float3 obf2MirrorAt(float3 start, float3 along, float metres)
{
	float3 c = start + along * metres;
	float w = max(c.z, 0.05);
	return float3(c.x / w * 0.5 + 0.5, 0.5 - c.y / w * 0.5, c.z);
}

#if OBF2_REALISM
// Can something stand at this place, metres away from the water on the mirrored ray? 0 = no: the camera looks through the place and sees something far behind it, so there is only air. 1 = yes, or the place
// is hidden or outside of the picture. For OBF2_LocalMirror: its pictures drew the posts of a boathouse as long streaks into the river, also where the camera sees that nothing stands (Songhua Stalemate).
#define OBF2_LOCAL_THERE(world, metres, apart) (obf2MirrorThere(world, metres) * obf2MirrorSharp(metres, apart))
// One texel of such a picture is 2 degrees wide, and it was made at another place. From far away the thin trunks and the crowns of the palms on the other bank became dark blots and wedges in the lagoon of Wake
// Island, above all while the camera looked down and the picture on the screen had no sky for the place. apart = from the middle of the picture to the water. Walls and bridges close to the water keep their mirror.
float obf2MirrorSharp(float metres, float apart) { return 1.0 - smoothstep(40.0, 100.0, metres) * smoothstep(15.0, 40.0, apart); }
float obf2MirrorThere(float3 world, float metres)
{
	if (OBF2WaterMirror[3].x <= 0.0) return 1.0;
	float3 at = obf2MirrorAt(float3(dot(OBF2WaterMirror[0], float4(world, 1)), dot(OBF2WaterMirror[1], float4(world, 1)), dot(OBF2WaterMirror[2], float4(world, 1))), float3(0.0, 0.0, 0.0), 0.0);
	if (at.z < 0.1 || any(abs(at.xy - 0.5) > 0.5)) return 1.0;
	float air = tex2Dlod(OBF2WaterSourceSampler, float4(at.xy, 0, 0)).a - at.z;
	return 1.0 - smoothstep(0.5, 1.0, air / (0.5 + 0.05 * metres));          // the pictures know the distance of a thing only roughly, more so far away
}

// The sky and all that is far away, for a ray that meets nothing: the colour of the picture where the ray leaves for. Without it a dark area with a hard edge lay on the river of Songhua: up to the edge the
// ray met the bank and got its light fog, and beside it the ray went over the bank and got the sky without any fog. dir = the mirrored direction, length 1. Call it before all that puts near things into envcol.
static float obf2FarKnown = 0.0;           // after OBF2_WaterFarColour: 1 = the picture shows a hill or a house there, not the sky. It is sharper than the pictures of the level
static float obf2FarSky = 0.0;             // ... 1 = the picture shows the sky there
float3 OBF2_WaterFarColour(float3 envcol, float3 dir)
{
	float3 along = float3(dot(OBF2WaterMirror[0].xyz, dir), dot(OBF2WaterMirror[1].xyz, dir), dot(OBF2WaterMirror[2].xyz, dir));
	float2 away = float2(along.x, -along.y) / max(along.z, 0.02) * 0.5 + 0.5;
	float4 far = tex2Dlod(OBF2WaterSourceSampler, float4(saturate(away), 0, 0));
	float2 inside = saturate((0.5 - abs(away - 0.5)) * float2(10.0, 8.0));
	// Only what is so far away that the camera and the water see it in the same direction.
	float sure = inside.x * inside.y * saturate(along.z * 4.0) * saturate(far.a / 150.0 - 1.0) * saturate(OBF2WaterMirror[3].x);
	obf2FarKnown = sure * saturate(4.0 - far.a / 1000.0);
	obf2FarSky = sure - obf2FarKnown;
	float left = max(OBF2WaterFogAway.w, 0.25);                             // the water adds its fog after this
	return lerp(envcol, max((far.rgb - OBF2WaterFogAway.rgb * (1.0 - left)) / left, 0.0), sure);
}
#endif

static float obf2MirrorOpen = 0.0;          // after OBF2_WaterMirrorFind: 1 = the ray went its whole way in the picture and nothing stood before it

// What the picture shows for the mirrored ray: rgb = its colour, a = how much of it counts (0 = nothing found). world = position of the water, view = from the camera to it, normal = with ripples,
// slope = slope of the sea waves (0 = calm).
float4 OBF2_WaterMirrorFind(float3 world, float3 view, float3 normal, float2 slope)
{
	const float4 nothing = float4(0.0, 0.0, 0.0, 0.0);
	float strength = OBF2WaterMirror[3].x * saturate(1.0 - 4.0 * length(slope));
	if (strength <= 0.0) return nothing;
	// The ripples of the original normal map are high and would break the picture into dots. A part of them is enough to let it move.
	float3 n = normalize(obf2Calmer(normal, OBF2_MIRROR_RIPPLE));
	float3 dir = reflect(normalize(view), n);
	dir.y = max(dir.y, 0.02);                                               // never into the water
	dir = normalize(dir);
	float3 start = float3(dot(OBF2WaterMirror[0], float4(world, 1)), dot(OBF2WaterMirror[1], float4(world, 1)), dot(OBF2WaterMirror[2], float4(world, 1)));
	float3 along = float3(dot(OBF2WaterMirror[0].xyz, dir), dot(OBF2WaterMirror[1].xyz, dir), dot(OBF2WaterMirror[2].xyz, dir));

	// Steps that grow: near the bank a post is thin, far away a tree is large.
	float before = 0.0, metres = 0.4, hit = 0.0, passed = 0.0;
	float3 at = float3(0, 0, 0);
	[loop] for (int i = 0; i < OBF2_MIRROR_STEPS; ++i)
	{
		at = obf2MirrorAt(start, along, metres);
		if (at.z < 0.1 || any(abs(at.xy - 0.5) > 0.5)) break;                 // left the picture
		float scene = tex2Dlod(OBF2WaterSourceSampler, float4(at.xy, 0, 0)).a;
		if (at.z > scene)
		{
			// Behind something. A real hit only when the ray was before it one step ago: things have no known thickness, so allow the way of one step and half a metre.
			// Behind something at the very first step: the bank begins right there, so more counts as a hit (a rail close to the camera is still too far before it). Else the ray went on behind the bank, and the sky lay as white teeth along the edge of the water.
			hit = at.z - scene < (metres - before) * max(abs(along.z), 0.25) + 0.5 + (before <= 0.0 ? 0.25 * scene : 0.0) ? 1.0 : 0.0;
			if (hit > 0.0) break;
			passed += 1.0;
		}
		before = metres;
		metres *= OBF2_MIRROR_GROW;
	}
	// Once behind something is allowed: a cable before the sky drew a dashed line across the water. A bridge is thick enough for two steps or for a hit.
	if (hit < 0.5) { obf2MirrorOpen = passed < 1.5 ? saturate(strength) : 0.0; return nothing; }
	float low = before, high = metres;
	[loop] for (int k = 0; k < 5; ++k)                                       // halve the last step until the edge is sharp
	{
		float middle = 0.5 * (low + high);
		at = obf2MirrorAt(start, along, middle);
		if (at.z > tex2Dlod(OBF2WaterSourceSampler, float4(at.xy, 0, 0)).a) high = middle; else low = middle;
	}
	at = obf2MirrorAt(start, along, high);
	float4 found = tex2Dlod(OBF2WaterSourceSampler, float4(at.xy, 0, 0));
	// The picture holds the fog up to the thing on the bank, and the water adds the fog up to the water. That part is taken out here, or it would count twice.
	float clear = max(OBF2WaterFogAway.w, 0.25);
	found.rgb = max((found.rgb - OBF2WaterFogAway.rgb * (1.0 - clear)) / clear, 0.0);
	// Soft end at the sides of the picture, and for what is seen from behind (the mirrored ray comes back to the camera).
	float2 side = saturate((0.5 - abs(at.xy - 0.5)) * float2(10.0, 8.0));
	float sure = side.x * side.y * saturate(along.z * 4.0 + 1.0) * saturate(1.5 - abs(at.z - found.a) / (0.5 + 0.02 * found.a));
	// Soft end of the way that the steps can reach. Without it a straight line lay across the water: the bank in front of it, only the waves behind it.
	const float reach = 0.4 * pow(OBF2_MIRROR_GROW, OBF2_MIRROR_STEPS - 1);
	sure *= 1.0 - smoothstep(0.30 * reach, 0.95 * reach, high);
	// Far water has more ripples in one pixel than the normal map shows. Most of them face the sky above a low bank, so the bank becomes weak there (the same slopes as OBF2_WATER_SLOPE_*).
	sure *= lerp(1.0, OBF2_MIRROR_FAR, saturate(length(view) / 150.0));
	return float4(found.rgb, sure * strength);
}
#endif
