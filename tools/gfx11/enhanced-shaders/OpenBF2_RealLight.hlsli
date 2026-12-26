// OpenBF2: real light of sun and sky for "2026 realistic" (OBF2_REALISM 1, switch openbf2.gfx.enhanced.realLight). Own code. Note: 22-realistic-2026.md.
// Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM && OBF2_SM5`. For OBF2_RealWall and OBF2_FlatNormal define OBF2_REALLIGHT_WALL and include OpenBF2_ManyLightsApply.hlsli before.
//
// The sun and the sky of every map come from a study (realistic-maps.csv). They are linear light: together they give 1 on open flat ground in the sun. BF2 multiplies its textures as they are, in gamma
// space, so the light goes through a film curve first and then on the texture.
// `open` = the light that THIS shader gives in the original game on open flat ground in the sun. Its brightness stays, so every kind of thing keeps its level in full sun; only the relation of
// sun and sky and their colours get real.
//
// OBF2RealLight (Geom/EnhancedTextures.cpp, once per view):
//   [0] rgb = sun, on a surface that looks at it      w = share of this light, 0 = the light of the original game
//   [1] rgb = sky, on open flat ground                w = height of the sun (sine)
//   [2] x   = what the baked light maps of this level hold in blue where no sky is seen (objects), see [5]
//       y   = contrast / 2.2 (realLightContrast)      z = part of the sunlight that the ground throws back
//       w   = green in the light of the original game, for the ground only, see OBF2_RealGround
//   [3] rgb = sky for a face that looks to the side   w = 1 when skyDirection is on
//   [4] x   = how much the eye gets used to the dark (exposure, 0 = off)      y, z see OpenBF2_Crown.hlsli      w = strength of skyShine
//   [5] x   = blue of the light maps on an open roof      y, z = blue on the ground where no sky is seen, and in the open      w = violet in the paint of the ground, see OBF2_RealGround
//   [6] xyz = direction to the sun                     w = how clear the sky is (skyDirection, 0 = off or clouds), see obf2SkyThere
#ifndef OBF2_REALLIGHT_HLSLI
#define OBF2_REALLIGHT_HLSLI

float4 OBF2RealLight[7];
static float4 obf2Around = float4(0.0, 0.0, 0.0, 0.0);      // light without the direct sun from the file of the level (OpenBF2_BounceMap.hlsli), w = its share. 0 = the light of the sky as below

static float obf2AroundFine = 0.0;                          // 1 and more = obf2Around comes from the fine points of the level (switch bounceFine): no leaks, so OBF2_RealWall takes it as it is
static float obf2BakedWall = 0.0;                           // 1 = `seen` of OBF2_RealWall comes from a light map: then it holds the light of the file of the level in its place
static float obf2SkyKnown = -1.0;                           // light of the sky on this wall, 1 = open level ground, from a new light map (OpenBF2_ObjectLight.hlsli). Below 0 = not known
static float obf2BackKnown = -1.0;                          // ... and brightness of the light that comes back from ground and walls
static float obf2SkyWay = 1.0;                              // brightness of the part of the sky that is seen here (obf2SkyThere)
static float obf2Relief = 1.0;                              // light without the direct sun on this side of a bump, 1 = as on the flat wall
static float3 obf2Fine = float3(1.0, 1.0, 1.0);             // the same with colour, from where the light really comes (switch bumpLight, OpenBF2_BounceMap.hlsli)
static float obf2FineShare = 0.0;                           // ... 1 = this is known here
static float3 obf2GroundLight = float3(0.0, 0.0, 0.0);      // light of the sun that comes back from the ground
static float3 obf2Shine = float3(0.0, 0.0, 0.0);            // sky that shows in the surface at a flat angle (OpenBF2_SkyShine.hlsli) ...
static float3 obf2ShineOn = float3(1.0, 1.0, 1.0);          // ... and the colour that this light will be multiplied with
static float obf2GlossOn = 0.0;                             // vehicles and weapons, switch realGloss (OpenBF2_RealGloss.hlsli): share of its one mirror, 0 = the older reflections. The rest counts only above 0:
static float3 obf2GlossColour = float3(1.0, 1.0, 1.0);      // colour of the surface, as light
static float3 obf2GlossPaint = float3(0.0, 0.0, 0.0);       // the part of this colour that is mirrored light, painted into the texture
static float3 obf2GlossLeft = float3(1.0, 1.0, 1.0);        // light that is left for the colour at this angle
static float3 obf2GlossSky = float3(0.0, 0.0, 0.0);         // mirrored light of sky and ground in an open place ...
static float obf2GlossPart = 0.0;                           // part of the light that is mirrored here, as brightness
static float obf2GlossMost = 1e6;                           // houses: brightest mirrored light, for a light of 1 at this place (OBF2_WallMirrors)
static float obf2GlossOpen = 1.0;                           // ... and the brightness of the light from all sides there
static float3 obf2GlossStreet = float3(0.0, 0.0, 0.0);      // mirrored light of the things of the street

#ifdef OBF2_GREY
// Measuring view (pack-enhanced-shaders.ps1 -Grey): walls, ground, roads, soldiers and vehicles show their light and nothing else: no texture, highlight, lamp or fog. The picture is
// 0.5 * light ^ (1 / 2.2), so light = (2 * value / 255) ^ 2.2. 1 = open flat ground in the sun. Plants keep their look, their light comes from the vertices.
static float3 obf2LightHere = float3(-1.0, -1.0, -1.0);
float3 OBF2_LightOnly(float3 colour) { return obf2LightHere.g < 0.0 ? colour : 0.5 * pow(max(obf2LightHere, 1e-6), 1.0 / 2.2); }
#endif

// The bumps of a wall (normal map). sun and stock light as they would be here on the flat wall; a sun below 0 = no bumps. See obf2BumpGain.
static float obf2FlatSun = -1.0;
static float obf2FlatStock = 1.0;

float obf2Lum(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }

// The white balance (whiteBalance in EnhancedRealLight.cpp) makes open level ground white. In the evening a wall gets far more sun than the ground, and that sun is yellow: with the full gain sunny walls
// were grey beside yellow ground (Sharqi Peninsula, 2026-12-24). So with a low sun the sunlight takes part of the hue that the light of the original game has there. Only yellow light: a blue morning is not touched.
// The ground, the roads and the grass were right and do not get it. 1 = on.
static float obf2SunWarm = 1.0;
float3 obf2EveningSun(float3 open)
{
	float3 hue = max(open, 0.01) / max(obf2Lum(open), 0.01);
	float warm = clamp(hue.r / hue.b, 1.0, 1.5), low = 1.0 - smoothstep(0.40, 0.65, OBF2RealLight[1].w);
	float3 tint = pow(float3(warm, sqrt(warm), 1.0), OBF2_REAL_EVENING * low * smoothstep(1.05, 1.20, warm) * obf2SunWarm);
	float3 sun = OBF2RealLight[0].rgb * tint;
	return sun * (obf2Lum(OBF2RealLight[0].rgb) / max(obf2Lum(sun), 1e-4));
}

static float obf2Upright = 0.0;                             // 0 = looks up, 1 = looks to the side or down: which part of the sky it sees (skyDirection)

#ifdef OBF2_GREY
float obf2Inside() { return OBF2_REAL_INSIDE_EYE; }      // the light of the played version, which has `exposure` on, also when the measuring view has it off
#else
float obf2Inside() { return lerp(OBF2_REAL_INSIDE, OBF2_REAL_INSIDE_EYE, OBF2RealLight[4].x); }     // smallest part of the sky light in a house
#endif

// Blue of a light map to a number from 0 (the map saw no sky here) to 1 (open). The compressed picture has steps of 0.03 in blue. So about one step at each end counts as the end: else dark floors
// and open ground get blotches.
float obf2BakedOpen(float blue, float lift, float top) { return saturate((blue - lift - 0.02) / max(top - lift - 0.055, 0.05)); }
float obf2BakedOpenWall(float blue) { return obf2BakedOpen(blue, OBF2RealLight[2].x, OBF2RealLight[5].x); }

// How bright a clear sky is where this surface sees it, 1 = the light on open level ground. A clear sky is bright low down and round the sun, and dark high up on the other side (CIE standard sky 12 and
// 13, ISO 15469). So a wall under arches, that sees only the low sky, gets more light than its share of the sky says, and a wall that looks away from the sun a little less. way = mean direction of the sky
// that is seen here (the file of the level), n = normal. The numbers are a fit to 9000 traced places in Mashtuur City with 8 suns. With it, shaded walls there are 0.03 stops off the traced light
// in place of 0.11, and have its colour: without it they had too little blue light of the sky and were brown (2026-12-23).
float obf2SkyThere(float3 way, float3 n)
{
	float3 to = way + 0.35 * n;
	to *= rsqrt(max(dot(to, to), 1e-6));
	float low = 1.0 - saturate(to.y);
	float2 bright = 20.0 * exp(1.7 * (float2(dot(to, OBF2RealLight[6].xyz), OBF2RealLight[6].y) - 1.0)) + 1.0;       // here, and over open level ground
	return lerp(1.0, (bright.x + 12.5 * pow(max(low, 1e-4), 1.64)) / bright.y, OBF2RealLight[6].w);
}

// Light to picture: contrast of film, with a soft toe below 0.1 (there the power would run into black). For brightness only.
float3 obf2FilmTone(float3 light)
{
	const float power = OBF2RealLight[2].y;
	light = max(light, 0.0);
	return light > 0.1 ? pow(max(light, 1e-4), power) : pow(0.1, power) * sqrt(light * 10.0);
}
// The contrast counts for the brightness. The colour goes into the picture as it is in the light (1/2.2, as a screen shows it). With the contrast on each colour by itself, light that comes back from
// sunny sand had 1.5 times its colour, and shaded walls were brown (Mashtuur City, 2026-12-23).
float3 obf2Film(float3 light)
{
	light = max(light, 0.0);
	float bright = max(obf2Lum(light), 1e-4);
	return obf2FilmTone(bright.xxx).x * pow(light / bright, 1.0 / 2.2);
}

// Ribs and joints. In the original game most of what shows a rib is the light of the sky, which comes from one side there and is about as strong as the sun. The real sky is weak beside the sun, and the
// curve of film softens the rest, so corrugated iron in the sun had half the relief and looked flat. The normal maps were painted for the relief of the original game: where ours is weaker, take most of theirs.
// turned = 1: the light really comes from another side than in the original game (switch bumpLight). Then only the strength is taken from there, and the side stays.
float obf2BumpGain(float stock, float light, float flatLight, float turned)
{
	float3 shown = obf2FilmTone(float3(light, flatLight, 1.0));
	float ours = log(max(shown.x, 1e-3) / max(shown.y, 1e-3));
	float theirs = clamp(log(max(stock, 1e-3) / max(obf2FlatStock, 1e-3)), -1.2, 0.8);
	theirs = lerp(theirs, abs(theirs) * ours / (abs(ours) + 0.01), 0.9 * turned);      // 0.01: with 0.03 sandbags, shutters and bricks in shade had 55 to 80 % of the relief of the original game (measured in ten pictures)
	float weaker = saturate(2.0 * (abs(theirs) - abs(ours)) / max(abs(theirs), 1e-3));
	return exp(OBF2_REAL_BUMPS * weaker * (theirs - ours));
}

// stock = the light of the original game here. sun = N.L times all shadows. sky = how much of the sky is seen, 1 = open ground. Lamps are added after this.
float3 OBF2_RealLight(float3 stock, float sun, float sky, float3 open)
{
	float3 skyLight = lerp(OBF2RealLight[1].rgb, OBF2RealLight[3].rgb, obf2Upright * OBF2RealLight[3].w) * (max(sky, 0.0) * obf2SkyWay);
	float3 around = lerp(skyLight, obf2Around.rgb, obf2Around.w) + obf2GroundLight;
	float3 light = obf2EveningSun(open) * max(sun, 0.0) + around * obf2Fine * obf2Relief;
#ifdef OBF2_GREY
	obf2LightHere = light;
#endif
	float3 shown = obf2Lum(open) * obf2Film(light);
	if (obf2FlatSun >= 0.0)
	{
		float flatLight = obf2Lum(OBF2RealLight[0].rgb) * obf2FlatSun + obf2Lum(around);
		shown *= obf2BumpGain(obf2Lum(stock), obf2Lum(light), flatLight, obf2FineShare * obf2Lum(around) / max(flatLight, 1e-4));
	}
#ifdef OBF2_SKYSHINE
	#ifdef OBF2_REALGLOSS
	[branch] if (obf2GlossOn > 0.0)
	{
		// One mirror (OpenBF2_RealGloss.hlsli). It has the level of the light that reaches this place, so what is mirrored and what is taken out of the colour are the same over all directions. 1.5: beside a
		// sunny wall there is more light than in an open place, but a point of the file of the level that lies in a lamp or a wall must not make a mirror of it.
		float3 here = around * obf2Relief;
		float3 mirrored = obf2GlossSky * min(obf2Lum(here) / obf2GlossOpen, 1.5) + obf2GlossStreet;
		mirrored *= min(obf2GlossMost * obf2Lum(light) / max(obf2Lum(mirrored), 1e-5), 1.0);
		float3 lost = obf2GlossColour * light * (1.0 - obf2GlossLeft) + obf2GlossPaint * here * obf2Fine * obf2GlossLeft;
		shown *= pow(max(1.0 + (obf2Shine + obf2GlossOn * (mirrored - lost)) / (obf2GlossColour * max(light, 0.05)), 0.0), OBF2RealLight[2].y);
	}
	else
	#endif
	// The shine does not take the colour of the texture, so it counts more on a dark one. A texture in the picture is the power 1/2.2 of the real colour.
	shown *= pow(1.0 + obf2Shine / (pow(clamp(obf2ShineOn * obf2Lum(open), 0.25, 1.0), 2.2) * max(light, 0.05)), OBF2RealLight[2].y);
#endif
	return lerp(stock, shown, OBF2RealLight[0].w);
}

// On levels with yellow light (Karkand) the ground is painted more violet than it is meant to look. In white light gravel and asphalt were violet. This takes a part of that out, by the light of the level.
// On levels with green light (Fushe Pass) it is painted redder: there the light on the ground gets that green back (OBF2RealLight[2].w). The grass is painted for the same light, so it gets the same.
// On a level with blue light by day (Dragon Valley: a third more blue than red on open ground) it is painted more yellow. In white light meadow and grass were orange, beside walls and vehicles that were right. Six
// tenths of that light come back, in the picture: less red, more blue. A blue morning with a low sun has its colour in the light itself (duskOfLevel in EnhancedRealLight.cpp), so not there.
// sunColour, skyColour = vSunColor and vGIColor of the terrain.
float3 OBF2_RealPaint(float3 sunColour, float3 skyColour)
{
	float less = OBF2RealLight[5].w * OBF2RealLight[0].w, green = OBF2RealLight[2].w * OBF2RealLight[0].w;
	float3 paint = float3(1.0, 1.0 + green, 1.0 - less) / (1.0 + 0.587 * green - 0.114 * less);
	float3 open = max(1.5 * sunColour * OBF2RealLight[1].w + skyColour, 0.01);                  // the light maps hold about three quarters of the sun on open ground
	float blue = smoothstep(1.15, 1.30, open.b / open.r) * smoothstep(0.4, 0.6, OBF2RealLight[1].w) * OBF2RealLight[0].w;
	float3 back = pow(open / obf2Lum(open), 0.6 * blue);
	return paint * back / obf2Lum(back);
}

// Level ground stays white, but a hill that looks at a low sun gets two to four times the sun of level ground, and there the light is yellow. With the light of level ground such hills were pale and greenish
// beside walls and vehicles (Kubra Dam, 2026-12-24). They take most of the hue of the original game, as walls do (obf2EveningSun). stock, shown = light in the picture, sun = as in OBF2_RealLight.
// Only towards yellow, and only on levels whose open ground is not blue: a blue morning stays as it is. The brightness stays.
float3 obf2EveningSlope(float3 stock, float3 shown, float sun, float3 open)
{
	float steep = smoothstep(1.2, 2.4, sun / max(OBF2RealLight[1].w, 0.05)) * (1.0 - smoothstep(0.40, 0.65, OBF2RealLight[1].w)) * smoothstep(0.95, 1.08, open.r / max(open.b, 0.01));
	float3 theirs = max(stock, 0.01), ours = max(shown, 0.01);
	float3 turn = clamp(theirs * obf2Lum(ours) / (ours * obf2Lum(theirs)), 0.84, 1.16);      // the limit is for very yellow levels (Highway Tampa)
	float3 back = pow(turn, OBF2_REAL_EVENING_SLOPE * steep * OBF2RealLight[0].w * step(turn.b, turn.r));
	return back * (obf2Lum(ours) / obf2Lum(ours * back));
}

// The ground: `accum` holds the light of the sky and, added to it, old point lights. What is left when the sky is taken out is lamps.
float3 OBF2_RealGround(float3 stock, float sun, float3 accum, float3 sunColour, float3 skyColour)
{
	float3 part = skyColour > 0.04 ? accum / max(skyColour, 0.04) : float3(1.0, 1.0, 1.0);         // a colour that the sky hardly has says nothing
	float sky = min(obf2Lum(accum) / max(obf2Lum(skyColour), 0.004), min(part.r, min(part.g, part.b)) + 0.03);        // 0.03: the target has 8 bits
	float3 lamps = max(accum - sky * skyColour, 0.0);
	// The light maps lift the ground too: a floor of soil in a shed had half of the light of the sky. Traced under and around 13 buildings (study of light in buildings); on open ground it stays 1.
	float x = obf2BakedOpen(sky, OBF2RealLight[5].y, OBF2RealLight[5].z);
	float real = 0.132 + 0.575 * pow(max(x, 1e-4), 0.6) + 0.293 * pow(max(x, 1e-4), 8.0);
	obf2GroundLight = OBF2RealLight[0].rgb * OBF2_REAL_GROUND * (0.026 * OBF2RealLight[1].w * saturate(4.0 - 4.0 * x) * (1.0 - obf2Around.w));
	// What hides the sun hides the bright sky round it too. Traced on Karkand, Fushe Pass and Clean Sweep: ground in shade was 0.2 to 0.3 stops too bright. Not under clouds: [6].w is 0 there.
	obf2Relief *= 1.0 - OBF2_REAL_SHADE_SKY * OBF2RealLight[6].w * (1.0 - saturate(sun / max(OBF2RealLight[1].w, 0.05)));
	obf2SunWarm = 0.0;
	float3 open = 2.0 * sunColour * OBF2RealLight[1].w + skyColour;
	float3 light = OBF2_RealLight(stock - lamps, sun, max(real, obf2Inside()), open);
	light *= obf2EveningSlope(stock - lamps, light, sun, open);
	return (light + lamps) * OBF2_RealPaint(sunColour, skyColour);
}

// Sunlight that comes back from the ground, for things that stand on it (soldiers, vehicles). down = part of the half sphere that looks at the ground, 0.5 on an upright face. lit = 1 where the sun
// reaches the ground here. Call it before OBF2_RealLight. The file of the level holds this light already (obf2Around, so call OBF2_UseBounceMap first). Path traced reference: an upright face in shade gets 20 % of the light on open ground at a sun height of 60 degrees, more than half of it this way.
void OBF2_GroundBounce(float down, float lit) { obf2Upright = saturate(2.0 * down); obf2GroundLight = OBF2RealLight[0].rgb * OBF2_REAL_GROUND * (OBF2RealLight[2].z * OBF2RealLight[1].w * saturate(down) * lit * (1.0 - obf2Around.w)); }

// Things that move: how much of the light of the sky reaches them, 1 = open ground. up = 1 looks up, 0 looks down. sky.w = part of the sky that is not hidden by the roof over the thing
// (Geom/EnhancedRoofShade.h), 1 = no roof; the original game gives an upward face the whole sky in a house too. The ground under a roof gets less light as well.
// 2 more = the mesh has thin cloth (flags), see OBF2_Cloth.
float OBF2_RoofOpen(float4 sky) { float open = sky.w - (sky.w > 1.5 ? 2.0 : 0.0); return open > 0.0 ? min(open, 1.0) : 1.0; }
bool OBF2_Cloth(float4 sky) { return sky.w > 1.5 && OBF2RealLight[0].w > 0.0; }
float OBF2_SkyPart(float3 ground, float4 sky, float up)
{
	float roof = OBF2_RoofOpen(sky);
	float part = obf2Lum(lerp(ground * saturate(2.0 * roof), sky.rgb * roof, up)) / max(obf2Lum(sky.rgb), 0.004);
	return roof < 1.0 ? max(part, obf2Inside()) : part;            // not darker than the walls of the room
}

// Highlights of the sun have the colour of the sun.
// It is added to the picture, not to the light, so the hue is the power 1/2.2 as in obf2Film. With the hue of the light itself the sun of an evening made neon orange spots (Kubra Dam, 2026-12-24).
float3 OBF2_RealSunTint()
{
	float bright = max(obf2Lum(OBF2RealLight[0].rgb), 1e-3);
	float3 hue = pow(max(OBF2RealLight[0].rgb / bright, 0.01), 1.0 / 2.2);
	return lerp(float3(1.0, 1.0, 1.0), hue * (bright / obf2Lum(hue)), OBF2RealLight[0].w);
}

#ifdef OBF2_REALLIGHT_WALL
// Normal of the triangle in the world, towards the camera. clip = the interpolated clip position. 0 when the camera rows are not set (neither many lights nor cloud shadows on).
float3 OBF2_FlatNormal(float4 clip)
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 n = cross(ddx(fromCam), ddy(fromCam));
	n *= rsqrt(max(dot(n, n), 1e-30));
	return dot(n, fromCam) > 0.0 ? -n : n;
}

// Houses. open = obf2BakedOpenWall of the blue of the light map. The light maps lift blue by a fixed amount: a place that sees no sky still has 0.30 to 0.50, in reality 1 to 8 %. The curves are the
// medians of 17 600 traced points in 13 buildings on 4 maps (study of light in buildings, curve.hlsl; the last part of it is softer here, because of the steps in the light maps); half of the points lie within a factor of 1.8 of them. They hold the direction of the wall already.
// face = N.L of the flat wall without any shadow. A wall that looks away from the sun has its own shadow on the ground before it, so the light from below is blue light of the sky and not yellow light of the
// sun. Without this the shade side of a house was brown.
float3 OBF2_RealWall(float3 stock, float sun, float seen, float3 n, float3 open, float face)
{
	float x = max(seen, 1e-4), up = saturate(n.y), down = saturate(-n.y), side = 1.0 - up - down;
	obf2Upright = 1.0 - up;
	float sky = up * (0.017 + 0.698 * pow(x, 1.07) + 0.285 * pow(x, 12.0)) + side * (0.035 + 0.474 * pow(x, 0.85)) + down * 0.078;
	float bounce = up * (0.009 + 0.019 * pow(x, 0.6)) + side * (0.019 + 0.094 * pow(x, 0.6)) + down * 0.060;       // light of the sun that comes from the ground and the walls around
	float3 fromSun = OBF2RealLight[0].rgb * OBF2_REAL_GROUND;
	float3 fromSky = OBF2RealLight[1].rgb * (obf2Lum(fromSun) / max(obf2Lum(OBF2RealLight[1].rgb), 1e-3));       // as bright, other colour
	float own = OBF2_REAL_OWN_SHADE * (1.0 - abs(n.y)) * saturate(1.0 - 4.0 * face);
	obf2GroundLight = lerp(fromSun, fromSky, own) * (OBF2RealLight[1].w * bounce);
	if (obf2SkyKnown >= 0.0) sky = obf2SkyKnown;
	if (obf2BackKnown >= 0.0) obf2GroundLight *= obf2BackKnown / max(obf2Lum(obf2GroundLight), 1e-4);
	sky = max(sky, obf2Inside());
	// The file of the level has a point every 2 m, so in houses some light leaks through walls and floors. The light map of the house has no leaks, but cannot tell a deep room from an open roof. Both know
	// something: the file may differ from the light map by this factor, not more. Against 31 389 traced points on 11 buildings the mean error goes from 1.37 to 0.89 stops, that of a whole building from
	// 0.34 to 0.21 stops.
	// With a new light map (obf2BackKnown) the file gives only the colour, and nothing has to be held.
	// The fine points (switch bounceFine) do not leak and need no limit either. The limit made it worse: a crate in a dark garage has six times too much light in the light map of the original game, and with it the
	// crate got that light, less the factor (Mashtuur City on a computer without the new light maps, 2026-12-26). In 16 traced views the mean error of walls and things is 0.38 stops with the points every 2 m, 0.20 with these.
	[branch] if (obf2BakedWall * obf2Around.w > 0.0 && obf2BackKnown < 0.0 && obf2AroundFine < 0.5)
	{
		float known = obf2Lum(OBF2RealLight[1].rgb) * sky * obf2SkyWay + obf2Lum(obf2GroundLight), file = max(obf2Lum(obf2Around.rgb), 1e-4);
		obf2Around.rgb *= clamp(file, known / OBF2_REAL_FILE_HOLD, known * OBF2_REAL_FILE_HOLD) / file;
	}
	obf2GroundLight *= 1.0 - obf2Around.w;
	return OBF2_RealLight(stock, sun, sky, open);
}
#endif
#endif
