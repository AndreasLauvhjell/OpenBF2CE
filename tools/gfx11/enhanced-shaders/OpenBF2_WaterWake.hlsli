// OpenBF2: foam and bow waves behind boats (openbf2.gfx.enhanced.waterWake, off by default). Own code. Include after OpenBF2_WaterFoam.hlsli, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The renderer gives the way of each boat in the last seconds (Geom/EnhancedWake.cpp). Along it lies the churned water of the hull and the propeller: white and thick at the stern, then holes open in it
// and it gets wider and thinner. The foam lies still on the water, the boat only leaves it behind. On both sides a bow wave runs away. A slow boat has the known angle of 19.5 degrees; a fast one goes
// faster than the waves that its length can make, so its angle is smaller: 0.2 * sqrt(g * length) metres per second to the side. The waves turn only the normal: the surface stays flat, as does the foam.
//
//   OBF2Wake[0]          rgb = what the sun adds to a white thing in the picture, w = number of boats
//   OBF2Wake[1]          rgb = the same thing in the shade, w = strength (0 = off)
//   then for each boat   0: x, z of the lowest corner and x, z of the highest corner of all that it changes;  1: half width, half length, fastest speed of the bow wave to the side, number of points
//                        points: world x, z, seconds since the stern was there (the first one is the bow: below 0), speed in metres per second
#ifndef OBF2_WATERWAKE_HLSLI
#define OBF2_WATERWAKE_HLSLI

#define OBF2_WAKE_POINTS 24                                  // kWakePoints
#define OBF2_WAKE_BOATS 4                                    // kWakeBoats
#define OBF2_WAKE_ROWS (2 + OBF2_WAKE_POINTS)
float4 OBF2Wake[2 + OBF2_WAKE_BOATS * OBF2_WAKE_ROWS];

static float2 obf2WakeSlope = float2(0, 0);                  // to add to the normal of the water (x, z)
static float  obf2WakeFoam = 0.0;                            // foam 0..1, without the holes
static float  obf2WakeMilk = 0.0;                            // small bubbles under the surface: the water is lighter

// place = world x, z. Call it before the normal of the water is used.
void OBF2_WakePrepare(float2 place)
{
	[branch] if (OBF2Wake[1].w > 0.0)
	{
		int boats = (int)min(OBF2Wake[0].w + 0.5, (float)OBF2_WAKE_BOATS);
		[loop] for (int b = 0; b < boats; ++b)
		{
			int first = 2 + b * OBF2_WAKE_ROWS;
			float4 room = OBF2Wake[first], boat = OBF2Wake[first + 1];
			[branch] if (all(place > room.xy) && all(place < room.zw))
			{
				// The nearest place on the way.
				float nearest = 1.0e6, age = 0.0, speed = 0.0;
				float2 away = float2(1, 0);
				int points = (int)min(boat.w + 0.5, (float)OBF2_WAKE_POINTS);
				[loop] for (int i = 0; i + 1 < points; ++i)
				{
					float4 from = OBF2Wake[first + 2 + i], to = OBF2Wake[first + 3 + i];
					float2 way = to.xy - from.xy, here = place - from.xy;
					float part = dot(here, way) / max(dot(way, way), 0.01);
					if (part >= 0.0 || i > 0)                    // no wake before the bow
					{
						part = saturate(part);
						float2 gap = here - way * part;
						float far = dot(gap, gap);
						if (far < nearest) { nearest = far; age = lerp(from.z, to.z, part); speed = lerp(from.w, to.w, part); away = gap; }
					}
				}
				[branch] if (nearest < 1.0e5)
				{
					float metres = sqrt(nearest), old = max(age, 0.0);
					away /= max(metres, 0.01);
					float power = smoothstep(1.0, 9.0, speed), left = saturate((OBF2_WAKE_LIFE - old) * 0.33);
					float lead = min(2.0 * boat.y / max(speed, 0.1), 3.0);

					// Churned water behind the stern. It spreads fast at first, then slowly.
					float halfWidth = boat.x * 0.75 + 0.55 * sqrt(old) * (0.4 + 0.6 * power);
					float core = age > 0.0 ? smoothstep(1.0, 0.35, metres / halfWidth) : 0.0;
					float thick = 1.1 * exp(-old * 0.45) + 0.42 * exp(-old * 0.14);

					// Bow wave: from the bow to both sides.
					float outward = min(0.354 * speed, boat.z);
					float arm = 0.3 * boat.x + outward * (age + lead), off = metres - arm;
					float wave = clamp(0.5 * boat.y, 1.2, 6.0), weak = 1.0 / (1.0 + 0.35 * (age + lead));
					float crest = exp(-1.5 * off * off / (wave * wave));
					float steep = OBF2_WAKE_STEEP * power * weak * left * crest * cos(6.2832 * off / wave);
					float white = exp(-off * off / (0.10 + 0.05 * boat.x * boat.x)) * exp(-(age + lead) * 0.75) * 0.9;

					obf2WakeFoam = max(obf2WakeFoam, power * left * saturate(max(core * thick, white)));
					obf2WakeMilk = max(obf2WakeMilk, power * left * core * exp(-old * 0.22));
					// Broken water: small slopes that go everywhere.
					float2 rough = float2(obf2FoamHills(place * 1.7), obf2FoamHills(place * 1.7 + 53.1)) - 0.5;
					obf2WakeSlope += OBF2Wake[1].w * (away * steep + rough * (0.5 * core * power * exp(-old * 0.3)));
				}
			}
		}
		obf2WakeFoam *= OBF2Wake[1].w;
		obf2WakeMilk *= OBF2Wake[1].w;
	}
}

// Arguments as OBF2_WaterFoamOver.
float4 OBF2_WakeOver(float4 water, float mapAlpha, float2 place, float metres, float3 normal, float shade)
{
	[branch] if (obf2WakeFoam + obf2WakeMilk > 0.002)
	{
		float3 light = OBF2Wake[0].rgb * shade + OBF2Wake[1].rgb;
		float2 at = place + clamp(normal.xz, -1.0, 1.0) * 0.10;
		float2 bend = float2(obf2FoamHills(at * 1.9), obf2FoamHills(at * 1.9 + 31.4)) - 0.5;
		float patches = 0.6 * obf2FoamHills(at * 0.9 + float2(5.0, 2.0)) + 0.4 * (bend.x + 0.5);
		at += bend * 0.6;                                                 // no regular holes
		float holes = max(0.95 * obf2FoamHoles(at * 2.4), 0.8 * obf2FoamHoles(at * 6.3 + 7.7));
		float thick = obf2WakeFoam * (0.55 + 0.75 * patches);
		float covers = smoothstep(0.0, 0.85, thick * 1.5 - holes * (1.0 - 0.75 * thick)) * clamp(0.2 + 0.95 * thick, 0.0, 0.92);
		covers = lerp(covers, obf2WakeFoam * 0.5, saturate(metres / 60.0 - 0.4));      // far away the holes are finer than a pixel
		float there = saturate(mapAlpha * 8.0);                           // where the map shows no water there is no foam
		float milk = OBF2_WAKE_MILK * obf2WakeMilk * there;
		water.rgb = lerp(water.rgb, OBF2_FOAM_WHITE * light * float3(0.45, 0.62, 0.60), milk);
		covers *= there;
		float3 foam = min(OBF2_FOAM_WHITE * light, 0.92);
		float alpha = water.a + covers - water.a * covers;
		water = float4((foam * covers + water.rgb * water.a * (1.0 - covers)) / max(alpha, 0.001), alpha);
	}
	return water;
}
#endif
