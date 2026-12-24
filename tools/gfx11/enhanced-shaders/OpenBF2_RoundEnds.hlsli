// Switch roundEnds: the flat end of a sandbag wall gets the light of a round sack. For the wall shader of Direct3D 11 and 12, tier 2020 and up. Rows: Geom/EnhancedRoundEnds.cpp.
//   OBF2RoundEnds : per material. x, y = texture coordinate u of the two edges of the end face, z = 1 when the row is there
// The normal (tangent space) turns around the v axis, up to OBF2_ROUND_ANGLE at the edges. It is divided by the mean of the cosine, so the mean light of the face stays the same.
// The edges get a little darker, as the joint between two sacks, and the middle a little lighter for it.
float4 OBF2RoundEnds;
#define OBF2_ROUND_ANGLE 0.96          // 55 degrees
#define OBF2_ROUND_JOINT 0.25          // light lost at the very edge

// Bends `normal` and gives back the factor for the light. `u` = coordinate of the texture along the face.
float OBF2_RoundEnd(float u, inout float3 normal)
{
	if (OBF2RoundEnds.z < 0.5) return 1.0;
	const float margin = 0.004;          // parallax moves the coordinate a little
	if (u < OBF2RoundEnds.x - margin || u > OBF2RoundEnds.y + margin) return 1.0;
	float t = clamp(2.0 * (u - OBF2RoundEnds.x) / max(OBF2RoundEnds.y - OBF2RoundEnds.x, 1e-4) - 1.0, -1.0, 1.0);
	float s, c;
	sincos(t * OBF2_ROUND_ANGLE, s, c);
	normal = float3(normal.x * c + normal.z * s, normal.y, normal.z * c - normal.x * s) / (sin(OBF2_ROUND_ANGLE) / OBF2_ROUND_ANGLE);
	float t2 = t * t;
	return (1.0 - OBF2_ROUND_JOINT * t2 * t2) / (1.0 - 0.2 * OBF2_ROUND_JOINT);          // the mean of t^4 is 0.2
}
