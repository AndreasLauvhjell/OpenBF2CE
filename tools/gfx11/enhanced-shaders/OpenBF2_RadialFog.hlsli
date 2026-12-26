// OpenBF2: fog by the real distance to the camera (switch openbf2.gfx.enhanced.radialFog). Own code. Include after OpenBF2_Tier.fxh.
//
// The original game counts fog by the distance straight ahead, clip.w. A thing at the side of the picture is farther away than that, so it got too little fog: with 90 degrees from side to side a
// player saw 1.4 times as far at the edge as in the middle, and could look into the fog by turning a little to the side. With the switch, fog is the same wherever the thing is in the picture.
// The middle of the picture stays as it is and the sides get more fog, so nobody sees farther than before.
// All of the extra fog counts (OBF2_RADIAL_WAY in OpenBF2_Strength.fxh): the sides of the picture hide what the middle hides at the same distance, and more with the switch radialFogStrength. The passes over the finished picture must count the same: openbf2_fogvolume.fx, openbf2_bounce.fx, openbf2_gtao.fx, openbf2_sunhaze.fx.
//
// Small triangles, in the vertex shader:  calcFog(OBF2_FogWay(Out.Pos))  in place of  calcFog(Out.Pos.w). add-radial-fog.py writes it.
// Large triangles (walls, roads, water): the distance straight ahead is even over a triangle, the real distance is not. Where the camera stands close to the middle of a wall of 20 m, the corners
// are 10 m away and the middle would get the fog of 10 m. So these files count it in the pixel shader:
//   vertex shader:  OBF2_FogCorner(Out.Pos)        1 = no fog for the fixed fog of the pass; as in the original game with the switch off
//   pixel shader:   OBF2_FogHere(colour, clip)     the colour with its fog; the colour itself with the switch off
//                   OBF2_FogLeft(clip)             how much of the colour is left, 1 = no fog here (or the switch is off)
//   OBF2SwitchState.w  : switch radialFogStrength, 1 or more, when radialFog is on and the rows are there. 0 = off
//   OBF2ClipToWorld[3] : see OpenBF2_ManyLightsApply.hlsli
#ifndef OBF2_RADIALFOG_HLSLI
#define OBF2_RADIALFOG_HLSLI
#if OBF2_TIER >= 2020 && OBF2_SM5
#ifndef OBF2_SWITCHSTATE
#define OBF2_SWITCHSTATE
float4 OBF2SwitchState;        // Geom/EnhancedTextures.cpp
#endif
#ifndef OBF2_CLIPTOWORLD
#define OBF2_CLIPTOWORLD
float4 OBF2ClipToWorld[3];
#endif
#define OBF2_FogWay(clip) obf2FogWayOf((clip), FogRange)      // a macro: FogRange may be declared further down in the file
float obf2FogWayOf(float4 clip, float4 range)
{
#ifdef OBF2_GREY
	clip = float4(0.0, 0.0, 0.0, 0.0);      // the measuring view has no fog
#endif
	if (OBF2SwitchState.w < 0.5) return clip.w;
	float real = length(float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw)));
	return OBF2_RADIAL_WAY(clip.w, real, range, OBF2SwitchState.w);
}
// Macros, so that a file without the fog of the engine (RaCommon.fx) can have this include.
#define OBF2_FogCorner(clip) (OBF2SwitchState.w < 0.5 ? calcFog((clip).w) : 1.0)
#define OBF2_FogLeft(clip) (OBF2SwitchState.w < 0.5 ? 1.0 : saturate(calcFog(OBF2_FogWay(clip))))
#define OBF2_FogHere(colour, clip) lerp(FogColor.rgb, (colour), OBF2_FogLeft(clip))
#else
	#define OBF2_FogWay(clip) (clip).w
	#define OBF2_FogCorner(clip) calcFog((clip).w)
	#define OBF2_FogLeft(clip) 1.0
	#define OBF2_FogHere(colour, clip) (colour)
#endif
#endif
