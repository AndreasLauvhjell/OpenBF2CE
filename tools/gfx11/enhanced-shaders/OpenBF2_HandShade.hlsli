// OpenBF2: the weapon in your hands throws shadows on itself and on the hands (switch openbf2.gfx.enhanced.handShade, "2026 realistic"). Own code. Include after OpenBF2_CloudShade.hlsli (OBF2ClipToWorld).
//
// In the original game a sight, a rail or a finger throws no shadow on the weapon, and the space between hand and grip is as bright as the outside. The passes that do this for the world run before
// the weapon is drawn. So the renderer keeps the depth picture of the weapon (openbf2_handdepth.fx, after the weapon is drawn), and in the next frame each pixel of it looks along the ray to the sun
// and round itself in that picture. The weapon hangs on the camera, so the picture of the last frame fits. Where it does not (a hand that moves while it loads), the pixel stays as it was.
// No thing is drawn once more. In a cockpit the frame of the window throws its shadow in the same way. But a cockpit hangs on the vehicle and not on the camera: when the head turned, the picture of the last frame lay
// beside it, and shadows came and went on the dashboard. So the renderer gives the way from the camera of now to the camera of the picture, for things that stand still in the vehicle. A gun that turns with the
// head hangs on the camera all the same: each pixel takes the way that fits the picture better.
//
//   OBF2HandDepth    red = metres from the camera, 0 = nothing there
//   OBF2HandShade    0: x, y = tangent of half the field of view of the weapon, z = strength, 0 = off, w = height of a texel of the picture, as a share of the whole
//                    1..3: from the camera of now to that of the picture for a thing that stands still in the vehicle, dot(row, float4(place, 1)). On foot nothing moves
#ifndef OBF2_HANDSHADE_HLSLI
#define OBF2_HANDSHADE_HLSLI

float4 OBF2HandShade[4];
texture OBF2HandDepth;
sampler OBF2HandSampler = sampler_state { Texture = (OBF2HandDepth); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

#define OBF2_HAND_FAR 1.6            // metres from the camera: nothing farther away belongs to the weapon
#define OBF2_HAND_STEPS 32           // places on the way to the sun
#define OBF2_HAND_REACH 0.34         // way to the sun that is searched, for each metre from the camera
#define OBF2_HAND_THICK 0.12         // how thick a part is taken to be, for each metre from the camera
#define OBF2_HAND_ROUND 0.065        // distance in which parts hide the sky from each other, for each metre from the camera

// Metres to the weapon at a place in the space of the camera, far away where there is nothing
float obf2HandAt(float3 place)
{
	float2 at = place.xy / (OBF2HandShade[0].xy * place.z);
	if (max(abs(at.x), abs(at.y)) >= 1.0) return 1.0e3;
	float metres = tex2Dlod(OBF2HandSampler, float4(at.x * 0.5 + 0.5, 0.5 - at.y * 0.5, 0, 0)).r;
	return metres > 0.0 ? metres : 1.0e3;
}

// Share of the sun. place, toSun = in the space of the camera, shift = 0..1, another one for each pixel
float obf2HandSun(float3 place, float3 toSun, float shift)
{
	float reach = OBF2_HAND_REACH * place.z, lit = 1.0, before = 0.0;
	[loop] for (int i = 0; i < OBF2_HAND_STEPS; ++i)
	{
		float t = (float(i) + shift) / OBF2_HAND_STEPS;
		float way = reach * t * (0.5 + 0.5 * t) + 0.002;          // closer together near the surface
		float3 q = place + toSun * way;
		if (q.z < 0.02) break;
		float behind = q.z - obf2HandAt(q), thick = OBF2_HAND_THICK * place.z + (way - before) * abs(toSun.z);      // a step may go right through a thin part
		before = way;
		float gap = 0.0015 + 0.03 * way;                              // the picture is a few pixels coarse
		float hit = saturate((behind - gap) / gap) * saturate(2.0 - 2.0 * behind / thick);
		lit = min(lit, 1.0 - hit * saturate(4.0 - 4.0 * t));          // ends softly
	}
	return lit;
}

// Share of the sky and the surroundings that the parts close by leave free. n = direction of the surface
float obf2HandSky(float3 place, float3 n, float shift)
{
	float reach = OBF2_HAND_ROUND * place.z, hidden = 0.0;
	[loop] for (int i = 0; i < 12; ++i)
	{
		float turn = 2.39996 * float(i) + 6.2832 * shift, far = reach * sqrt((float(i) + 0.5) / 12.0);
		float3 q = place + float3(cos(turn) * far, sin(turn) * far, 0.0);
		q *= obf2HandAt(q) / q.z;                                     // the surface that the picture has there
		float3 off = q - place;
		float away = max(length(off), 1e-4);
		hidden += saturate(dot(n, off) / away - 0.1) * saturate(3.5 - away / reach);
	}
	return saturate(1.0 - 1.8 * hidden / 12.0);
}

// How badly the picture of the last frame fits the pixel, as a share of its distance. The picture can have half the size, and a weapon moves a little from frame to frame: the texels round it count too,
// or the edge of a hand that lies on the grip gets a bright line.
float obf2HandMisfit(float3 place)
{
	float2 at = place.xy / (OBF2HandShade[0].xy * place.z) * float2(0.5, -0.5) + 0.5, next = OBF2HandShade[0].w * float2(OBF2HandShade[0].y / OBF2HandShade[0].x, 1.0);
	float least = 1.0e3;
	[unroll] for (int i = 0; i < 5; ++i)
	{
		float2 off = i == 4 ? float2(0.0, 0.0) : float2(i & 1 ? next.x : -next.x, i & 2 ? next.y : -next.y);
		least = min(least, abs(tex2Dlod(OBF2HandSampler, float4(at + off, 0, 0)).r - place.z));
	}
	return least / place.z;
}

// x = share of the sun, y = share of the sky. clip = the interpolated clip position, toSun = direction to the sun in the world. Pixel shader only.
// asked = false: nobody needs x.
float2 OBF2_HandShade(float4 clip, float3 toSun, bool asked)
{
	float2 share = float2(1.0, 1.0);
	float3 place = float3(clip.xy * OBF2HandShade[0].xy, clip.w), side = cross(ddx(place), ddy(place));
	[branch] if (OBF2HandShade[0].z > 0.0 && clip.w < OBF2_HAND_FAR && clip.w > 0.02)
	{
		side *= rsqrt(max(dot(side, side), 1e-30));
		side = dot(side, place) > 0.0 ? -side : side;                // towards the camera
		float3 there = float3(dot(OBF2HandShade[1], float4(place, 1.0)), dot(OBF2HandShade[2], float4(place, 1.0)), dot(OBF2HandShade[3], float4(place, 1.0)));
		float misfit = obf2HandMisfit(place), seated = there.z > 0.02 ? obf2HandMisfit(there) : 1.0e3;
		bool rides = seated <= misfit;
		float same = 1.0 - smoothstep(0.012, 0.03, min(misfit, seated));
		[branch] if (same > 0.0)
		{
			// The columns of the rows: right, up and forward of the camera in the world.
			float3 sun = float3(dot(toSun, normalize(float3(OBF2ClipToWorld[0].x, OBF2ClipToWorld[1].x, OBF2ClipToWorld[2].x))),
			                    dot(toSun, normalize(float3(OBF2ClipToWorld[0].y, OBF2ClipToWorld[1].y, OBF2ClipToWorld[2].y))),
			                    dot(toSun, normalize(float3(OBF2ClipToWorld[0].z, OBF2ClipToWorld[1].z, OBF2ClipToWorld[2].z))));
			if (rides)
			{
				place = there;
				side = float3(dot(OBF2HandShade[1].xyz, side), dot(OBF2HandShade[2].xyz, side), dot(OBF2HandShade[3].xyz, side));
				sun = float3(dot(OBF2HandShade[1].xyz, sun), dot(OBF2HandShade[2].xyz, sun), dot(OBF2HandShade[3].xyz, sun));
			}
			float shift = frac(52.9829189 * frac(dot(floor(clip.xy / clip.w * 4096.0), float2(0.06711056, 0.00583715))));
			[branch] if (asked) share.x = obf2HandSun(place, sun, shift);
			share.y = obf2HandSky(place, side, 0.0);
			share = lerp(float2(1.0, 1.0), share, same * OBF2HandShade[0].z);
		}
	}
	return share;
}
#endif
