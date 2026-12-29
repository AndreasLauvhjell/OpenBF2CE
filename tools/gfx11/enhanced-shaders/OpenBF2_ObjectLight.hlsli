// OpenBF2: new light maps for walls, roofs and bridges, ray traced beforehand (switch openbf2.gfx.enhanced.objectLight, "2026 realistic"). Own code. Include after OpenBF2_BounceMap.hlsli, inside
// `#if OBF2_REALISM && OBF2_SM5`. The page takes the place of the original page (Geom/EnhancedObjectLight.cpp), and the engine gives it a NEGATIVE width in LightMapOffset.x.
//   alpha = part of the sun disc that is seen, green = light of the sky as part of that on open level ground (the angle to the wall counts already), red = lamps, as in the original,
//   blue = root of the light that comes back from ground and walls, 1 = OBF2BouncePlace[3].w. Brightness only: its colour comes from the bounce light file of the level, which has a point every 2 m
#ifndef OBF2_OBJECTLIGHT_HLSLI
#define OBF2_OBJECTLIGHT_HLSLI

// The pages are compressed: green has steps of 1/63 and blue of 1/31, and each block of 4 x 4 texels (20 cm) chooses its own. In the sun a smooth white door showed them as a pattern of small squares. The light of
// the sky and of the walls is soft, so where the third mip level (one texel for each such block, made from the light before it was compressed) says nearly the same, that one counts.
// root = pages with column `sky_root` (negative HEIGHT in LightMapOffset.y): green is the root of the light, so that a dock with 1 % of the sky has steps too, and the pages are BC7 with much finer steps.
float2 OBF2_ObjectLightEven(sampler2D map, float2 uv, float2 light, bool root)
{
	float2 size = 8192.0 / 4.0;                                        // texels of that level. A page may be less high: then the level is chosen a little early
	float2 dx = ddx(uv) * size, dy = ddy(uv) * size;
	float level = 2.0 + max(0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12)), 0.0);
	float2 even = tex2Dlod(map, float4(uv, 0, level)).gb;
	const float2 steps = root ? float2(0.008, 0.010) : float2(0.020, 0.040);
	float2 known = lerp(even, light, smoothstep(1.0, 2.5, abs(even - light) / steps));
	return root ? float2(known.x * known.x, known.y) : known;
}

// texel to the meaning of the original light map: r = lamps, g = sun, b = sky. side = the side of the flat wall (OBF2_FlatNormal).
// The original blue does not know the angle: a wall that sees all of its half of the sky has the same blue as the open ground. It is also lifted, and obf2BakedOpen takes that away again. So here comes
// the blue that obf2BakedOpenWall turns into the right number, and everything that reads blue goes on as before. obf2SkyKnown and obf2BackKnown hold the exact light for OBF2_RealWall
// and the bounce map.
// Night level: alpha = part of the moon, blue = root of the light of the lamps that comes back, on the scale of the .bounce file of the level. The sky comes out as it is, for OBF2_NightSkyWall, and green 0.5
// says that the shadow of the moon takes nothing more from it.
float3 OBF2_ObjectLight(float4 texel, float3 side)
{
	if (OBF2_IsNight())
	{
		obf2NightPage = texel.b;
		obf2NightMoonSeen = texel.a;
		obf2NightConed = OBF2Night[5].y > 0.5;
		return float3(texel.r, 0.5, texel.g);
	}
	obf2SkyKnown = texel.g;
	if (OBF2BouncePlace[3].w > 0.0) obf2BackKnown = texel.b * texel.b * OBF2BouncePlace[3].w;
	float open = saturate(texel.g / max(0.5 + 0.5 * side.y, 0.1));
	float lift = OBF2RealLight[2].x, top = OBF2RealLight[5].x;
	if (top <= lift) { lift = 0.4; top = 1.0; }                     // realLight is off: about the numbers of most maps
	return float3(texel.r, texel.a, lift + 0.02 + open * max(top - lift - 0.055, 0.05));
}
#endif
