// OpenBF2: one shader for day and night (openbf2.gfx.enhanced.nightShaders, both zips of 2026). Own code. Include only inside `#if OBF2_SM5`.
//
// The three night levels of the expansion (Devils Perch, Leviathan, Night Flight) have shaders of their own in the original game. Their light differs from that of a day in four things only, and they stand here:
//   1. Lamps: red of the light map times SinglePointColor. On walls twice as strong as by day. The ground of a day never reads red (it marks the water there); at night it is the lamps of the ground too.
//   2. Green of the light map is no sun. It says where the shadow of the moon counts: 0 = open ground, about 0.5 = no shadow, 1 = counts too (abs(2 g - 1)). It takes light from the sky, blue.
//   3. What is not lit by a lamp gets darker with the distance, down to OBF2Night[0].z ("ambient illumination"; night vision changes the numbers while you play).
//   4. The sun of the level is black. What is left of the moon is a small glint.
//
//   OBF2Night (Geom/EnhancedNight.cpp, set per view). All zero = day: every function gives what the shader had without it.
//     [0]  x = 1 at night, y = strength of the lamps on walls (2), z = least part of the light far away, w = part of the light that is left in the shadow of the moon
//     [1]  AmbientIlluminationRange
//     [2]  rgb = SinglePointColor, w = most that light thrown back by ground and walls may add, as part of the light that is there already (OBF2_NightBounce, 0 = off)
//     [3]  rgb = light of the moon on a surface that looks at it, on the same scale as the rest (switch moonLight), w = 1 when there is any (OpenBF2_MoonLight.hlsli)
//     [4]  x = how far lamps are seen, in parts of the distance of the fog (switch lampSeen, OpenBF2_LampAir.hlsli), 0 = off; y = 1: what stands before a lamp in the fog is a dark shape (switch lampSilhouettes, openbf2_fogvolume.fx); z = part of the light of the sky that is left (switch nightSky), for what is drawn with the colour of the sky itself: water
//          w = 1: the picture goes through the night vision tube (switch nightVision), so lamps are written far above white (OBF2_LampAirOnScreen)
//     [5]  x = 1 - backgroundLight: how much of the even light that comes from nowhere is gone (OBF2_NightSkyWall and the others in OpenBF2_BounceMap.hlsli), 0 when the level has no file of its light. By day too, for the water (OBF2_WaterRoof)
//          y = 1: the red of new light maps was traced with the housings of the lamps (switch tracedLamps)
#ifndef OBF2_NIGHT_HLSLI
#define OBF2_NIGHT_HLSLI

float4 OBF2Night[6];

// 1 at night. The game defines OBF2_DAY_LEVEL for a level of the day (Geom/EnhancedWaterDefines.cpp): the number is 0 there in any case, and as a constant it takes the whole code of the night out of the
// compiled shader. Ask only this name or OBF2_IsNight(), never the number itself, and OBF2_NIGHT_NUMBER(2 to 4) where a switch of the night is asked without them. [5].x is there by day too.
#if OBF2_DAY_LEVEL
#define OBF2_NIGHT_ON 0.0
#define OBF2_NIGHT_NUMBER(i) float4(0.0, 0.0, 0.0, 0.0)
#else
#define OBF2_NIGHT_ON OBF2Night[0].x
#define OBF2_NIGHT_NUMBER(i) OBF2Night[i]
#endif

bool OBF2_IsNight() { return OBF2_NIGHT_ON > 0.5; }

// Part of sky, moon and glint that is left at this distance. w = that of the clip position. calcAmbientIllumination of the original.
float OBF2_NightAmbient(float w)
{
	if (OBF2_NIGHT_ON < 0.5) return 1.0;
	float2 f = w * OBF2Night[1].xy + OBF2Night[1].zw;
	return saturate(max(f.y, OBF2Night[0].z) - f.x * f.x * f.x);
}

// Part of the sky light that the shadow of the moon leaves on a vehicle. shadow = 0 in the shadow.
float OBF2_NightMoon(float shadow) { return OBF2_NIGHT_ON < 0.5 ? 1.0 : saturate(shadow + OBF2Night[0].w); }

// Light maps. Before the shadows: gives back how much the moon counts here, and sets green to 1 ("in the light"), so that all shadows work on it as by day.
float OBF2_NightBefore(inout float3 lightmap)
{
	if (OBF2_NIGHT_ON < 0.5) return 0.0;
	float counts = abs(2.0 * lightmap.g - 1.0);
	lightmap.g = 1.0;
	return counts;
}
// After the shadows: the sky loses what the moon does not reach, and gets darker with the distance. Green stays as the part of the glint.
void OBF2_NightAfterFar(inout float3 lightmap, float counts, float left)
{
	if (OBF2_NIGHT_ON < 0.5) return;
	lightmap.b *= lerp(1.0, saturate(lightmap.g + OBF2Night[0].w), counts) * left;
	lightmap.g *= left;
}
void OBF2_NightAfter(inout float3 lightmap, float counts, float w) { OBF2_NightAfterFar(lightmap, counts, OBF2_NightAmbient(w)); }

// Lamps on walls
float OBF2_NightLamps() { return OBF2_NIGHT_ON < 0.5 ? 1.0 : OBF2Night[0].y; }

// Part of the red of the light map that soldiers and vehicles take away (OpenBF2_ManyLightsTex.hlsli adds it up). lamp = what the picture gets for red 1.
static float obf2NightLost = 0.0;
// OBF2Night[0].x on a surface with a light map or on the ground: the red has the lamps already. A name of its own, so that ground and roads do not get the code that walls have for the lamps of a day.
static float obf2NightRed = 0.0;
#if OBF2_REALISM
// Switch bumpLight on walls at night (OBF2_NightWallBumps). The original game shows the ribs of corrugated iron in its even light of the sky only: the light of the lamps in the light maps is flat. In a hall without that
// even light (switch backgroundLight 0) the walls had no ribs. obf2NightBumps = normal with the bumps, in the world, 0 = none. Three times ten bits: it has to wait in the loop of the lamps,
// and what waits there takes room for other pixels away, by day too. obf2NightBumped = obf2NightCone on that normal.
static uint obf2NightBumps = 0u;
static float obf2NightBumped = 0.0;
void obf2NightBumpsAre(float3 n) { uint3 v = uint3(saturate(n * 0.5 + 0.5) * 1022.0 + 1.5); obf2NightBumps = v.x | (v.y << 10) | (v.z << 20); }
float3 obf2NightBump() { return float3(float(obf2NightBumps & 1023u), float((obf2NightBumps >> 10) & 1023u), float(obf2NightBumps >> 20)) * (2.0 / 1022.0) - (1024.0 / 1022.0); }
#endif
// The lamps of the light maps shine all round. Their housings do not let them (OBF2_NightCone in OpenBF2_ManyLightsTex.hlsli), so the wall over a street lamp loses its red: obf2NightAll = what the lamps
// here would give all round, obf2NightCone = what they give. The same share of the red stays, so its strength and its shadows are those of the light map. Where the sum knows no lamp, the red stays.
static float obf2NightAll = 0.0;
static float obf2NightCone = 0.0;
static bool obf2NightConed = false;          // the red comes from a new light map whose lamps were traced with their housings (OBF2_ObjectLight): all of it stays
float3 OBF2_NightMoving(float3 light, float red, float3 lamp)
{
	if (OBF2_NIGHT_ON < 0.5) return light;
	float left = red * lerp(1.0, saturate(obf2NightCone / max(obf2NightAll, 1e-5)), obf2NightConed ? 0.0 : saturate(obf2NightAll * 50.0));
#if OBF2_REALISM
	if (obf2NightBumps != 0u) left *= lerp(1.0, clamp(obf2NightBumped / max(obf2NightCone, 1e-5), 0.1, 2.0), saturate(obf2NightCone * 50.0));
#endif
	return max(light - (red - left + min(obf2NightLost, left)) * lamp, 0.0);
}

// Grass, stones and rubbish read the light map themselves. The original (Undergrowth.fx of the night) gives them 3 * red * SinglePointColor and 1.5 * blue * GIColor in the picture, the shader of the day
// 4 * green * sun and 2 * blue * GIColor. So at night the sun is the lamps, 0.75 times as strong. sun = vSunColor.
void OBF2_NightGrass(inout float3 lightmap, inout float4 sun, float w)
{
	if (OBF2_NIGHT_ON < 0.5) return;
	lightmap = float3(0.0, lightmap.x, 0.75 * lightmap.z * OBF2_NightAmbient(w));
	sun.rgb = 0.75 * OBF2Night[2].rgb;
}

// The way of the light for small shapes in the ground. At night the lamps give it, from many sides, so it comes from above.
float3 OBF2_NightWay(float3 sun) { return OBF2_NIGHT_ON < 0.5 ? sun : float3(0.0, -1.0, 0.0); }
#endif
