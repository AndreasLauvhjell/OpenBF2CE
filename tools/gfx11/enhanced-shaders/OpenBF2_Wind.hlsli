// OpenBF2: one wind for all plants (openbf2.gfx.enhanced.wind, tier 2015 and up). Own code. Include only inside `#if OBF2_TIER >= 2015 && OBF2_SM5`.
//
// Gusts are waves that travel over the map with the wind. They depend only on the world position and on the shared time, so all players see nearly the same movement.
// Rules (checked by our offline test windsim): the movement has the mean 0 over time, grass moves no more on average than before, and soldiers in grass are hidden as before.
//
// Constants, the same for the whole view. All 0 = switch off = the movement of the original game:
//   OBF2WindParams : x = strength 0..1 (0 = off), y = shared time in seconds, 0..512 (every wave below fits a whole number of times in 512 s, so nothing jumps), z, w = direction of the wind (x, z), length 1
#ifndef OBF2_WIND_HLSLI
#define OBF2_WIND_HLSLI

float4 OBF2WindParams;

// Up to 4 places that push the plants away: explosions and helicopters close to the ground (effectPlantPushes in Geom/EffectFlashLights.cpp). The used ones come first.
//   OBF2WindPush[i] : xyz = place, w = reach in metres (0 = not used)
//   OBF2WindPushState[i] : 0 or more = seconds since the explosion, below 0 = strength of the wind under a helicopter
float4 OBF2WindPush[4];
float4 OBF2WindPushState;

// Up to 4 machines that move the air: rotors that turn, and fast jets (Geom/EnhancedAirFlow.cpp). The used ones come first.
//   [2i]     : xyz = middle, w = radius of the rotor in metres, below 0 = a jet, 0 = not used
//   [2i + 1] : rotor: xyz = air right under it, m/s. Jet: xyz = its speed in m/s, w = strength 0..1
float4 OBF2AirMachines[8];

static const float OBF2_WIND_TURN = 6.2831853 / 512.0;      // one turn in 512 seconds
static const float OBF2_WIND_FAR_LIFT = 32.0;               // value of the byte 255 for distant trees, squared scale; kWindLiftRange in OverGrowthCellRender.cpp

// The gust at a place, -1..1, mean 0. Three waves with different directions, 31 m, 17 m and 11 m long, 6 to 8 m/s.
float OBF2_WindGust(float2 p)
{
	float2 d = OBF2WindParams.zw, side = float2(-d.y, d.x);
	float along = dot(p, d), across = dot(p, side), t = OBF2WindParams.y * OBF2_WIND_TURN;
	return 0.5 * sin(along * 0.203 + across * 0.031 - t * 116.0)
	     + 0.3 * sin(along * 0.352 - across * 0.108 - t * 187.0 + 1.7)
	     + 0.2 * sin(along * 0.530 + across * 0.205 - t * 262.0 + 4.1);
}

// The air of rotors and jets at a place in m/s. Own formulas after measured outwash of helicopters: under the rotor the air falls, near the ground it turns and runs away to all sides. It is fastest
// at 1.3 times the radius of the rotor and goes in rings, because each blade leaves a whirl. Behind a jet a tube of air rushes after its exhaust and to the sides, and it gets wide and weak.
// lively = 1: with the rings and whirls. 0 = the mean of the air, for things that are carried along. jets = share of the air of jets.
float3 obf2MachineAir(float3 p, float lively, float jets)
{
	float3 sum = float3(0.0, 0.0, 0.0);
	float t = OBF2WindParams.y * OBF2_WIND_TURN;
	[loop] for (int i = 0; i < 4; i++)
	{
		float4 body = OBF2AirMachines[2 * i], move = OBF2AirMachines[2 * i + 1];
		if (body.w == 0.0) break;
		float3 d = p - body.xyz;
		float speed = max(length(move.xyz), 0.01);
		float3 ahead = move.xyz / speed;
		float along = dot(d, ahead);
		float3 aside = d - ahead * along;
		float r = length(aside);
		float3 out1 = aside / max(r, 0.3);
		if (body.w > 0.0)
		{
			float x = r / body.w, q = x / 1.3, high = max(along, 0.0) / (4.0 * body.w);
			if (x > 9.0 || along < -0.3 * body.w) continue;
			float reaches = 1.0 / ((1.0 + high * high) * (1.0 + high * high));                       // from high up little of it comes down here
			float turn = atan2(d.z, abs(d.x) < 1e-4 ? 1e-4 : d.x);
			float rings = 0.72 + 0.28 * sin(t * 1222.0 - r * 1.3 + 0.7 * sin(turn * 2.0 + t * 163.0)) + 0.16 * sin(turn * 5.0 + r * 0.6 - t * 407.0);
			rings = lerp(0.72, rings, lively);
			float run = 2.0 * q / (1.0 + q * q) / (1.0 + x * x * 0.04) * smoothstep(9.0, 6.0, x);
			float core = exp(-x * x * x * x);
			sum += (out1 * (run * rings) + ahead * (core * saturate(along / body.w + 0.3) * 0.8)) * (speed * reaches);
		}
		else
		{
			float behind = -along;                                                                    // metres: the jet has been here
			if (behind < 0.0 || behind > speed * 1.6) continue;
			float wide = 5.0 + 0.2 * behind, x = r / wide;
			if (x > 2.5) continue;
			float whirl = 0.75 + 0.25 * sin(t * 1467.0 - behind * 0.35 + dot(p.xz, float2(0.31, 0.23)));
			whirl = lerp(0.75, whirl, lively);
			sum += (out1 * 0.8 - ahead * 0.6) * (32.0 * jets * move.w * exp(-x * x - 1.8 * behind / speed) * whirl);
		}
	}
	return sum;
}
float3 OBF2_MachineAir(float3 p) { return obf2MachineAir(p, 1.0, 1.0); }

// The push at a place: direction x, z, length 0..1. It is 0 right in the middle and grows over 4 m, so it opens no hole in the grass.
float2 obf2EffectPush(float3 p)
{
	float2 sum = float2(0.0, 0.0);
	[loop] for (int i = 0; i < 4; i++)
	{
		if (OBF2WindPush[i].w <= 0.0) break;
		float3 d = p - OBF2WindPush[i].xyz;
		float r = length(d), away = saturate(1.0 - r / OBF2WindPush[i].w) * saturate(r * 0.25), state = OBF2WindPushState[i], power;
		if (state >= 0.0)      // explosion: the front runs out with 60 m/s, then the plant swings back in about one second
		{
			float since = state - r / 60.0;
			power = since > 0.0 ? saturate(since * 12.0) * exp(-2.5 * since) * cos(since * 7.0) : 0.0;
		}
		else                   // helicopter: rings that run outwards. 8 rad/s, a whole number of turns in 512 s
			power = -state * (0.6 + 0.4 * sin(OBF2WindParams.y * OBF2_WIND_TURN * 652.0 - r * 1.6));
		sum += d.xz / max(length(d.xz), 0.5) * (away * power);
	}
	return sum / max(length(sum), 1.0);
}

// Both together: 25 m/s is the full push.
float2 OBF2_WindPush(float3 p)
{
	float2 sum = obf2EffectPush(p) + OBF2_MachineAir(p).xz * (1.0 / 25.0);
	return sum / max(length(sum), 1.0);
}

// Grass. `old` = the movement of the original game (a circle with a fixed radius), p = place of the plant. The circle gets smaller and a swing along the wind comes in.
float2 OBF2_WindGrass(float2 old, float3 p)
{
	float s = saturate(OBF2WindParams.x);
	if (s <= 0.0) return old;
	float2 swing = (OBF2WindParams.zw * (OBF2_WindGust(p.xz) * OBF2_WIND_GRASS_SWING * s) + OBF2_WindPush(p) * OBF2_WIND_PUSH_GRASS) * length(old);
	return old * lerp(1.0, OBF2_WIND_GRASS_CIRCLE, s) + swing;
}

// Trunk, branches and leaves of one tree, in the space of the tree. y = height over the root in metres, size = radius of the tree, toWorld = matrix of the tree.
// The bend grows with the square of the height, so the root stands still and the trunk at the height of a soldier moves about 1 cm.
float3 OBF2_WindTree(float y, float size, float4x4 toWorld)
{
	float2 root = toWorld[3].xz;
	float h = max(y, 0.0) / max(2.0 * size, 1.0);
	float t = OBF2WindParams.y * OBF2_WIND_TURN;
	// The gust pushes, and the tree swings back in its own time (2.5 to 3.5 s, not the same for neighbours).
	float own = sin(t * (146.0 + floor(frac(dot(root, float2(0.0731, 0.0517))) * 58.0)) + dot(root, float2(0.71, 0.43)));
	float2 push = OBF2WindParams.zw * ((0.7 * OBF2_WindGust(root) + 0.3 * own) * saturate(OBF2WindParams.x))
	            + OBF2_WindPush(toWorld[3].xyz + float3(0.0, y, 0.0)) * OBF2_WIND_PUSH_TREE;      // the height of this point, so trunk and leaves of one height get the same push
	float3 world = float3(push.x, 0.0, push.y) * (OBF2_WIND_TREE_BEND * 2.0 * size * h * h);
	return mul((float3x3)toWorld, world);                      // the matrix turns row vectors to world space, so this turns the vector back
}

// Distant trees (OverGrowth: many trees in one vertex buffer). lift = a byte the game writes for every vertex (OverGrowthCellRender.cpp): how far this point bends, already with the size
// of the tree. The bend is the one of OBF2_WindTree, so a tree does not jump when it changes between near and distant. packed = position as it is stored, toWorld = matrix of the cell.
float3 OBF2_WindFar(float lift, float3 packed, float4x4 toWorld)
{
	float3 p = mul(float4(packed, 1.0), toWorld).xyz;
	float t = OBF2WindParams.y * OBF2_WIND_TURN;
	float2 push = OBF2WindParams.zw * ((0.7 * OBF2_WindGust(p.xz) + 0.3 * sin(t * 175.0 + dot(p.xz, float2(0.071, 0.043)))) * saturate(OBF2WindParams.x))
	            + OBF2_WindPush(p) * OBF2_WIND_PUSH_TREE;
	return float3(push.x, 0.0, push.y) * (OBF2_WIND_TREE_BEND * OBF2_WIND_FAR_LIFT * lift * lift / toWorld[0][0]);
}

// Leaves: a small flutter on top of the bend. pos = place in the tree.
float3 OBF2_WindLeaf(float3 pos, float4x4 toWorld)
{
	float t = OBF2WindParams.y * OBF2_WIND_TURN, p = dot(pos, float3(1.9, 1.3, 2.3)) + dot(toWorld[3].xz, float2(0.37, 0.59));
	float wild = 0.6 + 0.4 * OBF2_WindGust(toWorld[3].xz);     // more flutter in a gust
	return float3(sin(p + t * 821.0), 0.6 * sin(p * 1.3 + t * 1013.0), sin(p * 0.8 + t * 911.0)) * (OBF2_WIND_LEAF * wild * saturate(OBF2WindParams.x));
}
#endif
