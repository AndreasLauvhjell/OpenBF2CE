// Switch roundEnds: the flat end of a sandbag wall gets the light of a round sack. For the wall shader of Direct3D 11 and 12, tier 2020 and up. Rows: Geom/EnhancedRoundEnds.cpp.
//   OBF2RoundEnds : per material. x, y = texture coordinate u of the two edges of an end face, z, w = the same for a second end. A pair of 0, 0 = none
// The normal (tangent space) turns around the v axis, up to OBF2_ROUND_ANGLE at the edges. It is divided by the mean of the cosine, so the mean light of the face stays the same.
// The turn stops where a side would lose more than OBF2_ROUND_LOSS of the light of the flat face: one edge of a sunny end was black, beside the sunny long side of the same wall (Fushe Pass).
// Some meshes are shaded round over the corner already: there the end stays as the original game has it (turn: how far the axes of its vertices turn over the whole width, from the change of the direction to the
// sun. On a flat end it does not change). With both turns together the end of the guard tower's wall on Fushe Pass was black beside its sunny long side.
// The edges get a little darker, as the joint between two sacks, and the middle a little lighter for it.
float4 OBF2RoundEnds;
#define OBF2_ROUND_ANGLE 0.96          // 55 degrees
#define OBF2_ROUND_JOINT 0.25          // light lost at the very edge
#define OBF2_ROUND_LOSS  0.35

// 1 on an end face, else 0. The relief of the height map must not move it: the strip is only one sack wide, so the move brought in the sacks beside it, and their edges tore the face.
float OBF2_RoundEndHere(float u)
{
	return (OBF2RoundEnds.x < OBF2RoundEnds.y && u >= OBF2RoundEnds.x && u <= OBF2RoundEnds.y) || (OBF2RoundEnds.z < OBF2RoundEnds.w && u >= OBF2RoundEnds.z && u <= OBF2RoundEnds.w) ? 1.0 : 0.0;
}

// Bends `normal` and gives back the factor for the light. `u` = coordinate of the texture along the face, toSun = direction to the sun, both in the space of the texture. perU = change of toSun for one unit of u.
float OBF2_RoundEnd(float u, float3 toSun, float3 perU, inout float3 normal)
{
	const float margin = 0.004;          // parallax moves the coordinate a little
	float2 range = OBF2RoundEnds.z < OBF2RoundEnds.w && u >= OBF2RoundEnds.z - margin && u <= OBF2RoundEnds.w + margin ? OBF2RoundEnds.zw : OBF2RoundEnds.xy;
	if (range.y <= range.x || u < range.x - margin || u > range.y + margin) return 1.0;
	float flatEnd = 1.0 - smoothstep(0.10, 0.30, length(perU) * (range.y - range.x));
	if (flatEnd <= 0.0) return 1.0;
	float t = clamp(2.0 * (u - range.x) / (range.y - range.x) - 1.0, -1.0, 1.0);
	float s, c;
	sincos(t * OBF2_ROUND_ANGLE * flatEnd, s, c);
	float3 turned = float3(normal.x * c + normal.z * s, normal.y, normal.z * c - normal.x * s) / (sin(OBF2_ROUND_ANGLE) / OBF2_ROUND_ANGLE);
	float before = max(dot(normal, toSun), 0.0), after = max(dot(turned, toSun), 0.0);
	normal = lerp(normal, turned, before > after ? saturate(OBF2_ROUND_LOSS * before / (before - after)) : 1.0);
	float t2 = t * t;
	return lerp(1.0, (1.0 - OBF2_ROUND_JOINT * t2 * t2) / (1.0 - 0.2 * OBF2_ROUND_JOINT), flatEnd);          // the mean of t^4 is 0.2
}
