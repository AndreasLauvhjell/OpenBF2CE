// OpenBF2: new light maps for walls, roofs and bridges, ray traced beforehand (switch openbf2.gfx.enhanced.objectLight, "2026 realistic"). Own code. Include after OpenBF2_BounceMap.hlsli, inside
// `#if OBF2_REALISM && OBF2_SM5`. The page takes the place of the original page (Geom/EnhancedObjectLight.cpp), and the engine gives it a NEGATIVE width in LightMapOffset.x.
//   alpha = part of the sun disc that is seen, green = light of the sky as part of that on open level ground (the angle to the wall counts already), red = lamps, as in the original,
//   blue = root of the light that comes back from ground and walls, 1 = OBF2BouncePlace[3].w. Brightness only: its colour comes from the bounce light file of the level, which has a point every 2 m
#ifndef OBF2_OBJECTLIGHT_HLSLI
#define OBF2_OBJECTLIGHT_HLSLI

// texel to the meaning of the original light map: r = lamps, g = sun, b = sky. side = the side of the flat wall (OBF2_FlatNormal).
// The original blue does not know the angle: a wall that sees all of its half of the sky has the same blue as the open ground. It is also lifted, and obf2BakedOpen takes that away again. So here comes
// the blue that obf2BakedOpenWall turns into the right number, and everything that reads blue goes on as before. obf2SkyKnown and obf2BackKnown hold the exact light for OBF2_RealWall
// and the bounce map.
float3 OBF2_ObjectLight(float4 texel, float3 side)
{
	obf2SkyKnown = texel.g;
	if (OBF2BouncePlace[3].w > 0.0) obf2BackKnown = texel.b * texel.b * OBF2BouncePlace[3].w;
	float open = saturate(texel.g / max(0.5 + 0.5 * side.y, 0.1));
	float lift = OBF2RealLight[2].x, top = OBF2RealLight[5].x;
	if (top <= lift) { lift = 0.4; top = 1.0; }                     // realLight is off: about the numbers of most maps
	return float3(texel.r, texel.a, lift + 0.02 + open * max(top - lift - 0.055, 0.05));
}
#endif
