// OpenBF2: a soft change between two levels of detail (switch openbf2.gfx.enhanced.lodFade, both zips of 2026). Own code. The other side is Geom/EnhancedLodFade.h.
// Include only inside `#if OBF2_SHARP_SUN && OBF2_SM5`.
//
// Both meshes are drawn for 0.3 seconds. The new one takes more and more pixels, the old one has the rest, so no pixel is empty and none has two.
//   OBF2LodFade : per draw. w = 1 all pixels (nearly always), 2 the new mesh, 3 the old one   z = part of the change that is over   x = 1: the pixels are given out the other way round
//                 w = 0: all pixels too, and this is the weapon in your own hands while your own body is in the pictures of thingShadows (Geom/EnhancedOwnBodyShadow.h)
//                 y = shift of the pattern, another one in each frame when temporalAA makes a smooth picture of it
#ifndef OBF2_LODFADE_HLSLI
#define OBF2_LODFADE_HLSLI

float4 OBF2LodFade;

// onScreen = the interpolated position on the screen before the division. size = width and height of the picture in pixels
void OBF2_LodFadeCut(float4 onScreen, float2 size)
{
	[branch] if (OBF2LodFade.w > 1.5)
	{
		float2 pixel = floor((onScreen.xy / onScreen.w * float2(0.5, -0.5) + 0.5) * size);
		float place = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))) + OBF2LodFade.y);      // interleaved gradient noise, as OpenBF2_SoftShadow.hlsli
		place = OBF2LodFade.x > 0.5 ? 1.0 - place : place;
		bool isNew = place < OBF2LodFade.z;
		clip((OBF2LodFade.w > 2.5) == isNew ? -1.0 : 1.0);
	}
}

#endif
