// bf2ce-enhanced: the eye gets used to the light (openbf2.gfx.enhanced.exposure), for "2026 realistic" with realLight. Own code; the mean of the logarithm of the brightness is the common measure.
//
// With the light of the real sun and sky a dark shed is so dark that nobody would see anything in it. The eye opens there within seconds, and when you step out the street is too bright for a moment.
//   1. OpenBF2ExposureMeasure  one pixel, A32B32G32R32F: reads the scene at 24 x 14 places, the middle counts most, and goes a step from the last value to the new one.
//      It sorts the places by brightness and takes the mean of the logarithm from the 40th to the 95th percent, as film cameras weigh the bright parts. With the mean of everything, sandbags or
//      a shady wall close to the eye opened the eye, and the sunny ground behind them turned white (Fushe Pass, 23.12).
//   2. OpenBF2ExposureApply    full size: scene * exposure, then a soft shoulder in place of a hard white
//      OpenBF2ExposureApplyHdr the same, and in a second target how much brighter each pixel is on an HDR screen (openbf2.gfx.hdr)
// Drawn after the whole scene with the first person weapon, before bloom, polish and the HUD. Not through a scope, night vision or a camera screen (the value of before stays, see drawExposure in
// PostProductionFrameWork.cpp).
//
// Glare (openbf2.gfx.enhanced.glare). A small part of the light that enters the eye spreads inside it. Measured by Stiles and Holladay, and in the formula of the CIE: the haze round a light gets
// 10 / angle^2 of the light on the eye (angle in degrees, 1 to 30). So each ring, three times as wide as the one before, gets the same share: 2.1 % of the light. Five pictures, each a third as wide
// and as high as the one before, make these rings; together they follow the formula within 10 %. Only what is brighter than the screen can show is spread: the rest happens in the eye of the player anyway,
// and dark places beside a bright sky stay as dark as they were. So the sun, a glint on metal and a door seen from a dark room glow, a white wall does not.
//   3. OpenBF2GlareFirst, OpenBF2GlareNext   the five small pictures, LIGHT (not gamma), after the exposure
//      OpenBF2GlareJoin                      their sum, as large as the largest of them. So the full-size draw reads one small picture with 4 reads, not five with 20
//
// Each part of the picture for itself (openbf2.gfx.enhanced.localExposure). One exposure for the whole picture cannot show a dark shed and the sunny street outside its door. The eye can: it looks from one
// to the other. So the brightness of the surroundings of a pixel is measured, a very bright part gets a little darker and a very dark part a little lighter, and the detail inside each part stays. A
// blurred picture would give grey edges round the door. This is a bilateral grid (Chen, Paris, Durand 2007): 48 x 27 places times 16 steps of brightness, so the dark wall and the bright street beside it
// lie in different layers and do not mix. The 16 layers lie side by side in one picture of 768 x 27.
//   4. OpenBF2LocalFill   768 x 27: each texel reads 8 x 8 places of its part of the scene. x = sum of the logarithm of the brightness, y = how many belong to this layer
//   5. OpenBF2LocalBlur   768 x 27: soft between neighbours, 5 x 5 places and 3 layers
//
// The pictures of the game are gamma values. exposure is a factor for LIGHT, so it goes to the power 1 / 2.2 on the picture.
// Inputs by SEMANTIC:
//   TEXLAYER0 scene copy   TEXLAYER1 the pixel of the last frame
//   TEXLAYER2 to 6 the five small pictures of the glare      TEXLAYER7 the grid      LOCALPARAMS x = strength of localExposure, 0 = off, y = how bright the level is meant to be (1 = a day, 0.29 = the dim morning of Clean Sweep)
//               z = 1: the player is in the open and localExposureIndoors is on. Then common shade stays as dark as it is, and only dark rooms get lighter (OBF2_LOCAL_DARK_OPEN). 0 = everywhere as in a house
//   GLAREPARAMS  xy = size of a texel of the picture that is drawn (0..1), z = 1: TEXLAYER2 is the sum of the five (OpenBF2GlareJoin), 0: a program without that draw, w = strength, 0 = no glare      GLARESIZES, GLARESIZESFAR, GLARESIZESLAST  width and height of the five in texels
//   EXPOSUREPARAMS  x = share of the way to the new value for getting used to the dark, y = the same for bright light (1 = at once), z = 1 the scene is a float target, w = strength 0..1
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_EXPOSURE_WIDE 24
#define OBF2_EXPOSURE_TALL 14
#define OBF2_EXPOSURE_FIRST (-6.2146)     // log(0.002)
#define OBF2_EXPOSURE_STEP 0.234

float4 ExposureParams : EXPOSUREPARAMS;
float4 GlareParams : GLAREPARAMS;
float4 GlareSizes : GLARESIZES;
float4 GlareSizesFar : GLARESIZESFAR;
float4 GlareSizesLast : GLARESIZESLAST;
float4 LocalParams : LOCALPARAMS;
float levelDim() { return LocalParams.y > 0.0 ? LocalParams.y : 1.0; }
texture SceneTex : TEXLAYER0;
texture LastTex : TEXLAYER1;
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler PixelSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler LastSampler = sampler_state { Texture = (LastTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

texture GlareTex0 : TEXLAYER2;
texture GlareTex1 : TEXLAYER3;
texture GlareTex2 : TEXLAYER4;
texture GlareTex3 : TEXLAYER5;
texture GlareTex4 : TEXLAYER6;
sampler GlareSampler0 = sampler_state { Texture = (GlareTex0); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GlareSampler1 = sampler_state { Texture = (GlareTex1); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GlareSampler2 = sampler_state { Texture = (GlareTex2); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GlareSampler3 = sampler_state { Texture = (GlareTex3); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GlareSampler4 = sampler_state { Texture = (GlareTex4); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

texture LocalTex : TEXLAYER7;
sampler LocalSampler = sampler_state { Texture = (LocalTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT exposureVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 measurePS(VS_OUT i) : COLOR
{
	// 32 steps of brightness, 0.234 of a natural logarithm each: from black (0.002) to the most that counts below (2.8). A place counts in the two steps next to it, so nothing jumps.
	float count[33];
	[unroll] for (int c = 0; c < 33; ++c) count[c] = 0.0;
	float all = 0.0;
	[loop] for (int row = 0; row < OBF2_EXPOSURE_TALL; ++row)
	{
		// The whole row is read at once. This is one pixel, so nothing else runs beside it: with one read in each turn of the loop the card waited for the memory 336 times.
		float3 seen[OBF2_EXPOSURE_WIDE];
		[unroll] for (int r = 0; r < OBF2_EXPOSURE_WIDE; ++r)
			seen[r] = tex2Dlod(SceneSampler, float4((float(r) + 0.5) / OBF2_EXPOSURE_WIDE, (float(row) + 0.5) / OBF2_EXPOSURE_TALL, 0, 0)).rgb;
		[loop] for (int k = 0; k < OBF2_EXPOSURE_WIDE; ++k)
		{
			float2 at = float2((float(k) + 0.5) / OBF2_EXPOSURE_WIDE, (float(row) + 0.5) / OBF2_EXPOSURE_TALL);
			float2 off = (at - 0.5) * 2.0;
			float weight = 0.25 + exp(-2.0 * dot(off, off));
			float bright = min(dot(max(seen[k], 0.0), float3(0.299, 0.587, 0.114)), 1.6);      // the disc of the sun is one point of many: it must not pull the mean when a point hits it
			float rung = clamp((log(pow(bright, 2.2) + 0.002) - OBF2_EXPOSURE_FIRST) / OBF2_EXPOSURE_STEP, 0.0, 31.0);       // 0.002: black corners do not count without end
			int whole = (int)rung;
			float part = rung - (float)whole;
			count[whole] += weight * (1.0 - part);
			count[whole + 1] += weight * part;
			all += weight;
		}
	}
	float2 sum = float2(0.0, 0.0), top = float2(0.0, 0.0);
	float before = 0.0;
	[loop] for (int s = 0; s < 33; ++s)
	{
		float after = before + count[s];
		float counts = max(min(after, OBF2_EXPOSURE_TO * all) - max(before, OBF2_EXPOSURE_FROM * all), 0.0);
		sum += float2(OBF2_EXPOSURE_FIRST + OBF2_EXPOSURE_STEP * (float)s, 1.0) * counts;
		top += float2(OBF2_EXPOSURE_FIRST + OBF2_EXPOSURE_STEP * (float)s, 1.0) * max(min(after, OBF2_EXPOSURE_TO * all) - max(before, OBF2_EXPOSURE_TOP * all), 0.0);
		before = after;
	}
	float mean = exp(sum.x / max(sum.y, 1e-4));
	float low = ExposureParams.z > 0.5 ? OBF2_EXPOSURE_LEAST : 1.0;                        // an 8-bit scene has lost what is above white: closing the eye would only make it grey
	// Outside the eye opens a little for dark ground and shade, and only in a house or a hangar as far as it can. Before, it opened to the most beside a dark tank under a grey sky too, and the picture
	// was bright and flat (Daqing Oilfields, 2026-12-23).
	// A dim morning is meant to be dim: there the eye opens from the brightness of that level on, and dark ground outside is no house.
	float dim = levelDim();
	float wanted = mean > OBF2_EXPOSURE_MIDDLE ? max(pow(OBF2_EXPOSURE_MIDDLE / mean, OBF2_EXPOSURE_POWER), low) : max(pow(OBF2_EXPOSURE_MIDDLE * dim / mean, OBF2_EXPOSURE_SHADE), 1.0);
	if (mean < OBF2_EXPOSURE_HOUSE * dim)
	{
		float inside = smoothstep(0.0, 1.0, log(OBF2_EXPOSURE_HOUSE * dim / mean) / log(OBF2_EXPOSURE_HOUSE / OBF2_EXPOSURE_ROOM));
		wanted *= pow(OBF2_EXPOSURE_MOST / wanted, inside);
	}
	wanted = min(wanted, OBF2_EXPOSURE_MOST);
	// A shady wall that fills half of the view opens the eye, and the sunny ground beside it gets nearly white (Fushe Pass: 202 of 255). So the bright part sets a limit. A small bright window in a dark
	// room is less than this part and does not count.
	float limit = max(OBF2_EXPOSURE_BRIGHT / exp(top.x / max(top.y, 1e-4)), 1.0);
	if (wanted > limit) wanted = limit * pow(wanted / limit, 0.3);                           // soft: a room with a wide door must not get black
	float last = tex2Dlod(LastSampler, float4(0.5, 0.5, 0, 0)).x;
	last = (last >= 0.05 && last <= 20.0) ? last : wanted;                                    // first picture
	float now = last * pow(wanted / last, wanted > last ? ExposureParams.x : ExposureParams.y);
	return float4(now, wanted, mean, 1.0);
}

// The exposure as a factor on a gamma value.
float exposureNow() { return pow(max(lerp(1.0, tex2Dlod(LastSampler, float4(0.5, 0.5, 0, 0)).x, ExposureParams.w), 0.05), 1.0 / 2.2); }

// Sixteen reads, each between the pixels: a soft hat, two texels of the target wide. The places are the same for every ratio of the sizes.
static const float kGlarePlace[4] = { -0.75, -0.25, 0.25, 0.75 };
static const float kGlareWeight[4] = { 0.125, 0.375, 0.375, 0.125 };
// The middle of the texel that is drawn. The quad has the texture places of a target as large as the screen: in a small picture they lie nearly half a texel too far up and left, and over five pictures
// the glow would stand a tenth of the screen beside its light.
float2 glareMiddle(float2 tex) { return (floor(tex / GlareParams.xy) + 0.5) * GlareParams.xy; }

float4 glareFirstPS(VS_OUT i) : COLOR
{
	float exposure = exposureNow();
	float2 middle = glareMiddle(i.Tex);
	// First only the reads. Light = colour to the power 2.2, so where no channel of the 16 colours reaches the limit no light does, and the powers are not worked out: that is most of a picture.
	float3 seen[16];
	float most = 0.0;
	[unroll] for (int k = 0; k < 16; ++k)
	{
		seen[k] = max(tex2Dlod(SceneSampler, float4(middle + float2(kGlarePlace[k % 4], kGlarePlace[k / 4]) * GlareParams.xy, 0, 0)).rgb, 0.0) * exposure;
		most = max(most, max(seen[k].r, max(seen[k].g, seen[k].b)));
	}
	float3 sum = 0.0;
	[branch] if (most > 0.999 * pow(OBF2_GLARE_FROM, 1.0 / 2.2))
	{
		[unroll] for (int n = 0; n < 16; ++n)
		{
			float3 light = pow(seen[n], 2.2);
			float bright = dot(light, float3(0.299, 0.587, 0.114));
			sum += min(light * (max(bright - OBF2_GLARE_FROM, 0.0) / max(bright, 0.0001)), 50000.0) * (kGlareWeight[n % 4] * kGlareWeight[n / 4]);      // a half float ends at 65504
		}
	}
	return float4(sum, 1.0);
}

float4 glareNextPS(VS_OUT i) : COLOR
{
	float2 middle = glareMiddle(i.Tex);
	float3 sum = 0.0;
	[loop] for (int y = 0; y < 4; ++y)
		[unroll] for (int x = 0; x < 4; ++x)
			sum += tex2Dlod(SceneSampler, float4(middle + float2(kGlarePlace[x], kGlarePlace[y]) * GlareParams.xy, 0, 0)).rgb * (kGlareWeight[x] * kGlareWeight[y]);
	return float4(sum, 1.0);
}

// Where to read a small picture so that no squares show: a cubic B-spline over 4 x 4 texels with four reads (the usual way; places in xy and zw, share of the first one in `part`).
void glareRead(float2 uv, float2 size, out float4 at, out float2 part)
{
	float2 p = uv * size - 0.5, base = floor(p), f = p - base, f2 = f * f, f3 = f2 * f;
	float2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0, w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0, w3 = f3 / 6.0, w2 = 1.0 - w0 - w1 - w3;
	part = w0 + w1;
	at = float4((base - 0.5 + w1 / part) / size, (base + 1.5 + w3 / (1.0 - part)) / size);
}
#define OBF2_GLARE_READ(map, size, uv, result) \
	{ float4 at; float2 part; glareRead(uv, size, at, part); \
	  result = lerp(lerp(tex2Dlod(map, float4(at.zw, 0, 0)).rgb, tex2Dlod(map, float4(at.xw, 0, 0)).rgb, part.x), \
	                lerp(tex2Dlod(map, float4(at.zy, 0, 0)).rgb, tex2Dlod(map, float4(at.xy, 0, 0)).rgb, part.x), part.y); }

// The light of all rings at a place of the screen. joined = the first picture holds the sum of the five.
float3 glareAll(float2 uv, bool joined)
{
	float3 far, near;
	[branch] if (joined)
		OBF2_GLARE_READ(GlareSampler0, GlareSizes.xy, uv, far)
	else
	{
		OBF2_GLARE_READ(GlareSampler4, GlareSizesLast.xy, uv, far)
		[branch] if (max(far.r, max(far.g, far.b)) > 0.0)                                     // the widest one holds everything that glows near here: none, none in the others
		{
			OBF2_GLARE_READ(GlareSampler3, GlareSizesFar.zw, uv, near) far += near;
			OBF2_GLARE_READ(GlareSampler2, GlareSizesFar.xy, uv, near) far += near;
			OBF2_GLARE_READ(GlareSampler1, GlareSizes.zw, uv, near) far += near;
			OBF2_GLARE_READ(GlareSampler0, GlareSizes.xy, uv, near) far += near;
		}
	}
	return far;
}

// The sum of the five, in the size of the first one. That one goes in as it is, because the full-size draw makes it soft. The others are at least three times as coarse, so the second soft read
// changes them by next to nothing.
float4 glareJoinPS(VS_OUT i) : COLOR
{
	float2 middle = glareMiddle(i.Tex);
	float3 far, near;
	OBF2_GLARE_READ(GlareSampler4, GlareSizesLast.xy, middle, far)
	[branch] if (max(far.r, max(far.g, far.b)) > 0.0)
	{
		OBF2_GLARE_READ(GlareSampler3, GlareSizesFar.zw, middle, near) far += near;
		OBF2_GLARE_READ(GlareSampler2, GlareSizesFar.xy, middle, near) far += near;
		OBF2_GLARE_READ(GlareSampler1, GlareSizes.zw, middle, near) far += near;
		far += tex2Dlod(GlareSampler0, float4(middle, 0, 0)).rgb;
	}
	return float4(far, 1.0);
}

// The grid of localExposure. Brightness as a logarithm of the light, in stops.
static const float2 kLocalPlaces = float2(48.0, 27.0);
#define OBF2_LOCAL_LAYERS 16
#define OBF2_LOCAL_FIRST (-10.0)          // stops of the first layer, white = 0
#define OBF2_LOCAL_STEP 0.8125            // stops from one layer to the next: the last one is at 2.2
float localStops(float3 colour) { return clamp(log2(pow(dot(max(colour, 0.0), float3(0.299, 0.587, 0.114)), 2.2) + 0.001), OBF2_LOCAL_FIRST, OBF2_LOCAL_FIRST + OBF2_LOCAL_STEP * (OBF2_LOCAL_LAYERS - 1)); }

float4 localFillPS(VS_OUT i) : COLOR
{
	float2 at = floor(i.Tex * kLocalPlaces * float2(OBF2_LOCAL_LAYERS, 1.0));
	float layer = floor((at.x + 0.5) / kLocalPlaces.x);
	at.x -= layer * kLocalPlaces.x;
	float2 sum = 0.0;
	[loop] for (int k = 0; k < 64; ++k)
	{
		float2 place = (at + (float2(k % 8, k / 8) + 0.5) / 8.0) / kLocalPlaces;
		float stops = localStops(tex2Dlod(SceneSampler, float4(place, 0, 0)).rgb);
		float part = max(1.0 - abs((stops - OBF2_LOCAL_FIRST) / OBF2_LOCAL_STEP - layer), 0.0);        // it belongs to the two layers next to it
		sum += float2(stops, 1.0) * part;
	}
	return float4(sum / 64.0, 0.0, 1.0);
}

float4 localBlurPS(VS_OUT i) : COLOR
{
	const float weight[5] = { 0.0625, 0.25, 0.375, 0.25, 0.0625 };
	float2 at = floor(i.Tex * kLocalPlaces * float2(OBF2_LOCAL_LAYERS, 1.0));
	float layer = floor((at.x + 0.5) / kLocalPlaces.x);
	at.x -= layer * kLocalPlaces.x;
	float2 sum = 0.0;
	[loop] for (int k = 0; k < 75; ++k)
	{
		int x = k % 5, y = (k / 5) % 5, z = k / 25;
		float from = layer + (float)z - 1.0;
		float2 place = clamp(at + float2(x, y) - 2.0, 0.0, kLocalPlaces - 1.0);
		float share = weight[x] * weight[y] * (z == 1 ? 0.5 : 0.25) * (from >= 0.0 && from <= OBF2_LOCAL_LAYERS - 1.0 ? 1.0 : 0.0);
		sum += tex2Dlod(PixelSampler, float4((place.x + from * kLocalPlaces.x + 0.5) / (kLocalPlaces.x * OBF2_LOCAL_LAYERS), (place.y + 0.5) / kLocalPlaces.y, 0, 0)).xy * share;
	}
	return float4(sum, 0.0, 1.0);
}

// Factor on a gamma value for the surroundings of this pixel. exposure = the one of the whole picture, for a gamma value.
float localExposure(float2 uv, float3 colour, float exposure)
{
	float own = localStops(colour);
	float layer = min((own - OBF2_LOCAL_FIRST) / OBF2_LOCAL_STEP, OBF2_LOCAL_LAYERS - 1.001), low = floor(layer);
	float x = clamp(uv.x * kLocalPlaces.x, 0.5, kLocalPlaces.x - 0.5);
	float2 a = tex2Dlod(LocalSampler, float4((x + low * kLocalPlaces.x) / (kLocalPlaces.x * OBF2_LOCAL_LAYERS), uv.y, 0, 0)).xy;
	float2 b = tex2Dlod(LocalSampler, float4((x + (low + 1.0) * kLocalPlaces.x) / (kLocalPlaces.x * OBF2_LOCAL_LAYERS), uv.y, 0, 0)).xy;
	float2 found = lerp(a, b, layer - low);
	float around = found.y > 1e-5 ? found.x / found.y : own;
	float above = around + 2.2 * log2(max(exposure, 0.05)) - log2(OBF2_EXPOSURE_MIDDLE * levelDim());              // stops above an open sunny place of this level
	// Only what the eye has opened is taken back, and only where the surroundings are as bright as an open place outside. So bright fog and a bright sky stay bright (with less light they were grey, Songhua
	// Stalemate, 2026-12-23), and the runway before a dark hangar looks nearly as it does from outside (Operation Clean Sweep, 2026-12-23).
	float less = OBF2_LOCAL_BRIGHT * max(2.2 * log2(max(exposure, 0.05)), 0.0) * smoothstep(OBF2_LOCAL_BRIGHT_FROM, OBF2_LOCAL_BRIGHT_TO, around);
	float more = OBF2_LOCAL_DARK * max(-above - lerp(OBF2_LOCAL_DARK_FROM, OBF2_LOCAL_DARK_OPEN, saturate(LocalParams.z)), 0.0);
	more = OBF2_LOCAL_DARK_MOST * (1.0 - exp(-more / OBF2_LOCAL_DARK_MOST));
	float deep = OBF2_LOCAL_DEEP * max(-above - OBF2_LOCAL_DEEP_FROM, 0.0);
	more += OBF2_LOCAL_DEEP_MOST * (1.0 - exp(-deep / OBF2_LOCAL_DEEP_MOST));
	return exp2((more - less) * LocalParams.x / 2.2);
}

// The picture of this pixel after the exposure and the glare, a gamma value. Bright light is still above 1.
float3 exposedAt(float2 tex, out float exposure)
{
	float3 c = max(tex2D(PixelSampler, tex).rgb, 0.0);
	exposure = exposureNow();
	[branch] if (LocalParams.x > 0.0)
		exposure *= localExposure(tex, c, exposure);
	c *= exposure;
	[branch] if (GlareParams.w > 0.0)
	{
		float3 far = glareAll(tex, GlareParams.z > 0.5);
		[branch] if (max(far.r, max(far.g, far.b)) > 0.0)
			c = pow(pow(c, 2.2) + far * (OBF2_GLARE_SHARE * GlareParams.w), 1.0 / 2.2);
	}
	return c;
}

// Up to the knee nothing changes. Above it the brightest channel bends softly towards top and the two others go along, so a bright colour keeps its hue; very bright light turns white, as on film.
// When the eye opens in a dark room the bend starts earlier, so the street outside the door gets bright but keeps its houses.
// top = the brightest gamma value that the screen shows: 1 = white of a common screen; more with HDR.
float3 bendTo(float3 c, float exposure, float top)
{
	float peak = max(c.r, max(c.g, c.b));
	float knee = OBF2_EXPOSURE_KNEE / clamp(exposure, 1.0, 1.75);
	if (peak > knee)
	{
		float room = top - knee, least = min(c.r, min(c.g, c.b));
		float bent = knee + room * (1.0 - exp((knee - peak) / room));
		// The colour of a fire: red is full first, and with an even bend it pulled green and blue down with it, so the whole flame was one flat salmon pink. There each channel bends for itself, as in the original
		// game and on film: the hot middle goes to yellow. Only for a strong orange or red that is much brighter than the picture can show. The evening sky and sand in the low sun have too little colour for it.
		float3 each = c < knee ? c : knee + room * (1.0 - exp((knee - c) / room));
		float fire = c.r < peak ? 0.0 : 0.75 * smoothstep(1.2, 1.8, peak) * smoothstep(0.5, 0.8, (c.r - c.b) / peak);
		c *= bent / peak;
		// A strong colour turns white later: a flame is several pictures one on the other, and its middle was a flat white area (Sharqi Peninsula, 2026-12-24).
		float plain = 1.0 - 0.6 * (peak - least) / peak;
		c = lerp(c, float3(bent, bent, bent), saturate((peak / top - 1.0) * 0.35 * plain));
		c = lerp(c, each, fire);
	}
	return c;
}

float4 applyPS(VS_OUT i) : COLOR
{
	float exposure;
	float3 c = exposedAt(i.Tex, exposure);
	return float4(saturate(bendTo(c, exposure, 1.0)), 1.0);
}

#if OBF2_SM5
// HDR10 (openbf2.gfx.hdr). The picture itself stays the one of a common screen, so the passes after this one, the HUD and screenshots do not change. The second target says how much brighter each
// pixel is on a screen that can show more than white: a factor on the gamma value, 1 = the same. The renderer puts the two together after the HUD (Platform/Gfx11/HdrOutput.h).
//   HDRTOP  x = the brightest gamma value of the screen, in parts of white: (brightest / white of the picture, both in nits) ^ (1 / 2.2)
float4 HdrTop : HDRTOP;
struct HDR_OUT { float4 Picture : COLOR0; float4 Brighter : COLOR1; };
HDR_OUT applyHdrPS(VS_OUT i)
{
	HDR_OUT o;
	float exposure;
	float3 c = exposedAt(i.Tex, exposure);
	float3 shown = saturate(bendTo(c, exposure, 1.0));
	float top = max(HdrTop.x, 1.0);
	float3 bright = min(bendTo(c, exposure, top), top);
	o.Picture = float4(shown, 1.0);
	o.Brighter = float4(bright / max(shown, 1e-3), 1.0);
	o.Brighter.rgb = shown < 1e-3 ? 1.0 : o.Brighter.rgb;
	return o;
}
#endif

technique OpenBF2ExposureMeasure
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 measurePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2LocalFill
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 localFillPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2LocalBlur
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 localBlurPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlareFirst
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 glareFirstPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlareNext
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 glareNextPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlareJoin
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 glareJoinPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2ExposureApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

#if OBF2_SM5
technique OpenBF2ExposureApplyHdr
{
	pass P0
	{
		VertexShader = compile vs_2_0 exposureVS();
		PixelShader  = compile ps_3_0 applyHdrPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
#endif
