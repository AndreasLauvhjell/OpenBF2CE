// OpenBF2: the round normal of soldiers and vehicles in the world. Own code, no constants of its own.
#ifndef OBF2_THINGNORMAL_HLSLI
#define OBF2_THINGNORMAL_HLSLI

// The shader has the normal of a normal map in the space of the texture only, but it has the directions to the sun and to the eye in both spaces, and two directions and their cross product are enough to carry it
// over. A mirrored texture turns the cross product round: the side of the triangle tells which way is right. plain = the normal without bumps in the space of the texture, (0, 0, 1), or for a normal map that
// holds the whole normal the normal itself. toSun, toEye = in the space of the texture; sun = to the sun, ray = from the camera, side = side of the triangle that is seen, in the world. All of length 1.
// w = 0 where one looks along the sun: there the two directions are one, and nothing is known.
float4 obf2CarryNormal(float3 normal, float3 plain, float3 toSun, float3 toEye, float3 sun, float3 ray, float3 side)
{
	float3 eye = -ray, over = cross(sun, eye);
	float a = dot(normal, toSun), b = dot(normal, toEye), d = dot(sun, eye), room = 1.0 - d * d;
	float3 both = cross(toSun, toEye), flat = sun * (a - b * d) + eye * (b - a * d);
	float turned = clamp(20.0 * dot(plain, both) * dot(over, side) / max(room, 0.03), -1.0, 1.0);      // not known where sun, eye and normal lie in one plane: there it goes softly through 0
	float3 world = flat + over * (dot(normal, both) * turned);
	return float4(normalize(world + side * 1e-3), smoothstep(0.03, 0.15, room) * smoothstep(-0.2, 0.2, dot(world, side) / max(room, 0.03)));
}
#endif
