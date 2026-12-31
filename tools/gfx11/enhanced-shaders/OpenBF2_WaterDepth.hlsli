// OpenBF2: water that gets darker with its depth (openbf2.gfx.enhanced.waterDepthColor, off by default). Own code from the common law of absorption (Beer and Lambert) and of refraction (Snell).
// Include after OpenBF2_WaterMirror.hlsli and OpenBF2_WaterLook.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The original water has one colour. How much of the bottom shows comes from a coarse light map. Here each pixel knows how much water lies over the bottom, from the picture that
// openbf2_watersource.fx made just before the water:
//   - the bottom gets the colour of the water and then disappears, over the same three metres as in the light maps of the original game (OBF2_WATER_CLEAR),
//   - the water ends softly on the bank and round a pole, with no hard line,
//   - ripples bend the picture of the bottom,
//   - "2026 realistic": ripples gather the light of the sun into bright lines on a shallow bottom.
// The colour of deep water stays near the one of the map. Where the map lets no water be seen (alpha 0 in the original) there is none here.
//
//   OBF2WaterMirror[3].w  1 = on, and OBF2WaterSource holds the picture
#ifndef OBF2_WATERDEPTH_HLSLI
#define OBF2_WATERDEPTH_HLSLI

static float3 OBF2WaterFar = float3(0, 0, 1);            // place in the picture * z, z = distance along the view
static float2 OBF2WaterHere = float2(0.5, 0.5);          // place in the picture, 0..1
static float3 OBF2WaterRay = float3(0, 0, 1);            // from the camera, for 1 metre along the view ...
static float2 OBF2WaterTurn = float2(0, 0);              // ... and the change of its y for one place of the picture to the right (x) and down (y)

// Once per pixel, outside of every branch (it needs the neighbour pixels). view = from the camera to the water, away = see OBF2WaterFar.
void OBF2_WaterDepthPrepare(float3 view, float3 away)
{
	OBF2WaterFar = away;
	OBF2WaterRay = view / away.z;
	OBF2WaterHere = float2(away.x / away.z * 0.5 + 0.5, 0.5 - away.y / away.z * 0.5);
	float2 pixels = 1.0 / max(abs(float2(ddx(OBF2WaterHere.x), ddy(OBF2WaterHere.y))) * max(OBF2WaterMirror[3].yz, 1.0), 1e-6);   // screen pixels for one place of the picture
	OBF2WaterTurn = float2(ddx(OBF2WaterRay.y), ddy(OBF2WaterRay.y)) * pixels;
}

bool OBF2_WaterDepthOn(float3 view)
{
	return OBF2WaterMirror[3].w > 0.5 && view.y < -0.01;  // not from below the water
}

// Colour (rgb) and depth under the surface in metres (a) of what lies behind the water at a place in the picture. The picture has half the size, so the four nearest places are mixed. Things that
// stand before the water (a boat, a soldier on the bank) are in the picture too and are left out: they are above the surface.
// surface = height of the water below the camera (negative). above = 0, or how high in metres the things are that hide everything here.
float4 obf2UnderWater(float2 uv, float surface, out float above)
{
	float2 size = OBF2WaterMirror[3].yz;
	float2 at = clamp(uv * size - 0.5, 0.0, size - 2.0), low = floor(at), part = at - low;
	float4 sum = float4(0, 0, 0, 0);
	float all = 0.0, high = 0.0;
	[unroll] for (int k = 0; k < 4; ++k)
	{
		float2 cell = low + float2(k == 1 || k == 3 ? 1.0 : 0.0, k > 1 ? 1.0 : 0.0);
		float2 off = cell + 0.5 - OBF2WaterHere * size;
		float4 found = tex2Dlod(OBF2WaterSourceSampler, float4((cell + 0.5) / size, 0, 0));
		float deep = surface - (OBF2WaterRay.y + dot(OBF2WaterTurn, off)) * found.a;
		float weight = (1.0 - abs(cell.x - at.x)) * (1.0 - abs(cell.y - at.y)) + 0.02;
		high += weight * max(-deep, 0.0);
		weight *= deep > -0.02 ? 1.0 : 0.001;
		sum += float4(found.rgb, clamp(deep, 0.0, 100.0)) * weight;
		all += weight;
	}
	above = all < 0.01 ? high : 0.0;
	return sum / all;
}

// Far away the game draws the ground with fewer points, and a player who flies sees the bottom of shallow water move up and down by decimetres: the colour of the water jumped in large patches (Wake Island). So far
// water takes its depth from the height map, which stays the same. Things that stand in the water are not in that map: where the two are far apart, the picture counts.
float obf2FarDepth(float deep, float3 view)
{
	float share = saturate(OBF2WaterFar.z / 100.0 - 1.0);
	[branch] if (share > 0.0 && OBF2WaterFoam[0].x > 0.0)
	{
		float3 place = view + WorldSpaceCamPos.xyz;
		float2 run = view.xz / max(-view.y, 0.2 * length(view));                 // along the bottom for one metre down
		float first = clamp(place.y - tex2Dlod(OBF2WaterFoamSampler, float4(place.xz * OBF2WaterFoam[0].x + 0.5, 0, 0)).y, 0.0, 8.0);
		float2 uv = (place.xz + run * first) * OBF2WaterFoam[0].x + 0.5;
		float known = clamp(place.y - tex2Dlod(OBF2WaterFoamSampler, float4(uv, 0, 0)).y, 0.0, 100.0);
		share *= saturate((0.499 - max(abs(uv.x - 0.5), abs(uv.y - 0.5))) * 40.0);      // beside the map there is only the picture
		deep = lerp(deep, known, share * saturate(2.0 - 0.5 * abs(min(deep, 8.0) - min(known, 8.0))));
	}
	return deep;
}

// Light of the sun on the bottom, 1 = as without ripples. Ripples bend the rays, and where they come together it is brighter: 1 / change of area.
float obf2SunLines(float3 bottom, float deep)
{
	float2 sun = Lights[0].dir.xz * 0.75;                 // bent at the surface
	float2 top = bottom.xz - sun / sqrt(max(1.0 - dot(sun, sun), 0.1)) * deep;
	float light = 1.0;
	[unroll] for (int k = 0; k < 2; ++k)
	{
		float scale = k == 0 ? 3.1 : 7.7, reach = 0.4 / scale;       // short ripples do it, not the long ones
		float3 n[3];
		[unroll] for (int j = 0; j < 3; ++j)
		{
			float3 tex;
			tex.xy = (top + float2(j == 1 ? reach : 0.0, j == 2 ? reach : 0.0)) / float2(29.13, 31.81) + WaterScroll.xy * WaterCycleTime;
			tex.z = WaterCycleTime * 10.0 + tex.x * 0.7 + tex.y * 1.13;       // as in the vertex shader
			n[j] = tex3Dlod(WaterMapSampler, float4(tex.xy * scale, tex.z * sqrt(scale), 0)).xyz * 2.0 - 1.0;      // short waves change faster, by the root of their size
		}
		float bend = OBF2_WATER_BEND * OBF2_WATER_RIPPLE * min(deep, 1.0) / reach * (k == 0 ? 1.0 : 0.6);
		float4 change = float4(n[1].xz - n[0].xz, n[2].xz - n[0].xz) * bend;
		light /= max(abs((1.0 - change.x) * (1.0 - change.w) - change.y * change.z), 0.4);
	}
	// Lines that are thinner than a pixel would flicker.
	float pixel = OBF2WaterFar.z * length(OBF2WaterTurn) / max(-OBF2WaterRay.y, 0.02);
	return lerp(1.0, min(light, 2.5), OBF2_WATER_SUNLINES * saturate(deep * 4.0 - 0.08) * saturate(OBF2_WATER_CLEAR - deep) * saturate(2.0 - pixel / OBF2_WATER_THINNEST));      // starts and ends at 0
}

// envcol = what the water mirrors, share = how much of it (0..1), colour = colour of the water of the map, glint = light of the sun on the water, mask = alpha of the original water,
// normal = with ripples, view = from the camera to the water, shade = 1 in the sun, clearSky = 0..1, how much of the sun gets through the clouds. Returns the colour before the fog, and alpha for the usual blending.
float4 OBF2_WaterDepthColour(float3 envcol, float share, float3 colour, float3 glint, float mask, float3 normal, float3 view, float shade, float clearSky)
{
	float above;
	float4 under = obf2UnderWater(OBF2WaterHere, view.y, above);
	if (above > 0.5) under.a = 100.0;                     // only things before the water: high ones stand in deep water as far as we know, low ones are the bank
	else under.a = obf2FarDepth(under.a, view);
	float deep = under.a;

	// The bottom, seen through ripples. The sharp picture on the screen can not move, so it goes out where the water is deep enough to bend it.
	float moved = saturate(deep * 4.0 - 0.2) * saturate(2.0 - OBF2WaterFar.z / 40.0);
	float3 bottom = view + OBF2WaterRay * (deep / max(-OBF2WaterRay.y, 0.02));                             // from the camera
	[branch] if (moved > 0.0)
	{
		float3 calm = obf2Calmer(normal, OBF2_WATER_RIPPLE);
		float2 bend = clamp(calm.xz / max(calm.y, 0.3), -0.6, 0.6) * (-OBF2_WATER_BEND * min(deep, 2.0));
		float3 place = bottom + WorldSpaceCamPos.xyz + float3(bend.x, 0, bend.y);
		float3 clip = float3(dot(OBF2WaterMirror[0], float4(place, 1)), dot(OBF2WaterMirror[1], float4(place, 1)), dot(OBF2WaterMirror[2], float4(place, 1)));
		float2 there = float2(clip.x / max(clip.z, 0.05) * 0.5 + 0.5, 0.5 - clip.y / max(clip.z, 0.05) * 0.5);
		float4 other = obf2UnderWater(there, view.y, above);
		if (above <= 0.0 && other.a > 0.02 && all(abs(there - 0.5) < 0.5)) under = lerp(under, other, moved);      // only near water: obf2FarDepth begins where this ends
		deep = under.a;
	}
	// The picture has the fog of the air already, and the water gets it after this.
	float clear = max(OBF2WaterFogAway.w, 0.25);
	float3 ground = max((under.rgb - OBF2WaterFogAway.rgb * (1.0 - clear)) / clear, 0.0);
#if OBF2_REALISM
	[branch] if (deep > 0.02 && deep < OBF2_WATER_CLEAR && shade > 0.0)
		ground *= lerp(1.0, obf2SunLines(bottom + WorldSpaceCamPos.xyz, deep), shade * clearSky);      // a grey sky makes no lines
#endif

	// The way of the light through the water: down, and up again to the eye (bent at the surface, so never more than 1.5 times the depth). A colour that the water has little of goes first.
	float down = view.y / length(view);
	float way = deep * (1.1 + 1.0 / sqrt(1.0 - (1.0 - down * down) * 0.5625));
	float3 eats = max(colour, 0.02);
	eats = clamp(max(eats.r, max(eats.g, eats.b)) / eats, 1.0, 3.0);
	eats *= 3.0 / (eats.r + eats.g + eats.b);
	float3 left = exp(-way * eats * (1.1 / OBF2_WATER_CLEAR));                                           // 1/10 is left at OBF2_WATER_CLEAR, on the curve of the screen
	// In deeper water the map itself says that no bottom shows. The river of Songhua has ditches in its bed, and they stood as dark lines and dark edges in the water.
	left *= lerp(1.0, smoothstep(0.0, OBF2_WATER_MURKY, 1.0 - saturate(mask)), saturate(deep - 0.5));      // not in the first half metre: that map is coarse

	// Deep water also shows the sky that shines into it, at night as much as in the original: nothing else lights it. The original mixed 0.4 of the sky into the water at every angle, and the makers of the maps chose the colour of the water for that.
	float3 over = texCUBElod(CubeMapSampler, float4(0, 1, 0, 0)).rgb;
#if OBF2_REALISM
	if (OBF2_SkyIsThere()) over = pow(obf2SkyRead(float2(0.5, 0.5), 4.0), 1.0 / 2.2);                    // switch skyMirror
#endif
	float reached = lerp(OBF2_WATER_SKY_SHADE, 1.0, shade);
#ifdef OBF2_WATER_BODY_IN_SHADE
	// obf2BodyInShade makes the shade. In the full sun too: `shade` is sun x height of the sun there (0.30 on Clean Sweep), so water with 100 % of the sun was darker than water with 99 %. The light map of the
	// sea wavers between the two, and that stood as dark squares, dots and rims in the water 10 m and more from the bank.
	if (obf2BodyKnown) reached = 1.0;
#endif
	float3 body = lerp(colour, over, saturate(((OBF2_WATER_NIGHT ? 0.4 : OBF2_WATER_SKY) * reached - share) / (1.0 - min(share, 0.9))));
#ifdef OBF2_WATER_BODY_IN_SHADE
	body = obf2BodyInShade(body, envcol, share);
#endif

	// Without the picture's own part: `sharp` is what the usual blending keeps of the screen.
	float edge = saturate(deep * 12.0) * saturate(mask * 20.0);
	float sharp = (1.0 - share) * min(left.r, min(left.g, left.b)) * (1.0 - moved);
	float3 light = envcol * share + (1.0 - share) * (body * (1.0 - left) + ground * left) - ground * sharp;
	return float4(light / max(1.0 - sharp, 0.02) + glint, edge * (1.0 - sharp));
}
#endif
