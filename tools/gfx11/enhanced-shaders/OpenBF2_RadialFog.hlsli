// OpenBF2: fog by the real distance to the camera (switch openbf2.gfx.enhanced.radialFog). Own code. Include after OpenBF2_Tier.fxh.
//
// The original game counts fog by the distance straight ahead, clip.w. A thing at the side of the picture is farther away than that, so it got too little fog: with 90 degrees from side to side a
// player saw 1.4 times as far at the edge as in the middle, and could look into the fog by turning a little to the side. With the switch, fog is the same wherever the thing is in the picture.
// The middle of the picture stays as it is and the sides get more fog, so nobody sees farther than before.
//
// In a vertex shader:  calcFog(OBF2_FogWay(Out.Pos))  in place of  calcFog(Out.Pos.w). add-radial-fog.py writes it.
//   OBF2SwitchState.w  : 1 = on, and the rows are there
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
float OBF2_FogWay(float4 clip)
{
	if (OBF2SwitchState.w < 0.5) return clip.w;
	return length(float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw)));
}
#else
	#define OBF2_FogWay(clip) (clip).w
#endif
#endif
