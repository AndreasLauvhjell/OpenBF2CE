// OpenBF2: real material of a surface (roughness and metal) for the sun highlight (openbf2.gfx.enhanced.surface, tier 2020 and up). Own code, text book formulas (GGX, Schlick).
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// What it changes: the SHAPE of the highlight, not how much light the surface sends back. Smooth = small and bright, rough = large and weak. The light of a GGX highlight, summed over all
// directions, is about its peak times a2 (a2 = roughness to the power of 4), so the peak is scaled by a2 of the old shape divided by a2 of the new one.
// The gloss picture of the artists still says HOW MUCH shines and where. Metal shines in its own colour, and does not get stronger at flat angles, since it is strong already.
//
// Safe without data: roughness 0 = "not known" keeps the shape of the old highlight, and metal 0 keeps its colour. Then a pixel is as without the switch, except that bumps smaller than a pixel make the highlight wider and weaker (NOT RUN YET).
//
// Constants and texture (one set per material; who sets them: note 21):
//   OBF2SurfaceParams : per view.     x = 1 when the switch is on (plus a quarter of specularAA, OpenBF2_SpecularAA.hlsli), y = roughness 0.05..1 (0 = not known), z = metal 0..1: values from the console, for tests. They win over the table
//                       w = strength of realGloss (OpenBF2_RealGloss.hlsli, vehicles, weapons and houses in "2026 realistic"), also when x is 0
//   OBF2SurfaceRow    : per material. x = roughness, y = metal (Geom/EnhancedSurface.cpp), z = 1 when the map below belongs to this material, w = size of the texture (OpenBF2_CloseDetail.hlsli); vehicles: below 0 = red of the normal map is turned round
//   OBF2SurfaceMap    : red = roughness, green = metal, blue = 1 when the gloss picture is in the roughness already (OBF2_GlossRough), same coordinates as the detail texture (houses) or the colour texture (vehicles). Never read without the flag
#ifndef OBF2_SURFACE_HLSLI
#define OBF2_SURFACE_HLSLI

#include "shaders/OpenBF2_SpecularAA.hlsli"      // OBF2SurfaceParams
float4 OBF2SurfaceRow;
texture OBF2SurfaceMap;
sampler OBF2SurfaceMapSampler = sampler_state { Texture = (OBF2SurfaceMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };

struct OBF2Surface { float a2; float metal; float turn;
#if OBF2_REALISM
	float mixed;
#endif
};      // a2 = roughness to the power of 4, 0 = as the old highlight. turn = what bumps smaller than a pixel add to a2. mixed = 1: the gloss is in the roughness already

// uv = coordinates of the map. n = normal of the pixel, in any space.
OBF2Surface OBF2_ReadSurface(float2 uv, float3 n)
{
	OBF2Surface s; s.a2 = 0.0; s.metal = 0.0; s.turn = 0.0;
#if OBF2_REALISM
	s.mixed = 0.0;
#endif
	if (OBF2SurfaceParams.x <= 0.0) return s;
	bool byHand = OBF2SurfaceParams.y > 0.0 || OBF2SurfaceParams.z > 0.0;
#if OBF2_REALISM
	float3 rm = float3(byHand ? OBF2SurfaceParams.yz : OBF2SurfaceRow.xy, 0.0);
#else
	float2 rm = byHand ? OBF2SurfaceParams.yz : OBF2SurfaceRow.xy;
#endif
	float2 dx = ddx(uv), dy = ddy(uv);
	float3 nx = ddx(n), ny = ddy(n);
	if (OBF2SurfaceParams.x < 0.5) return s;               // only specularAA is on
#if OBF2_REALISM
	[branch] if (!byHand && OBF2SurfaceRow.z > 0.5) rm = tex2Dgrad(OBF2SurfaceMapSampler, uv, dx, dy).rgb;
#else
	[branch] if (!byHand && OBF2SurfaceRow.z > 0.5) rm = tex2Dgrad(OBF2SurfaceMapSampler, uv, dx, dy).rg;
#endif
	s.metal = saturate(rm.y);
#if OBF2_REALISM
	s.mixed = step(0.5, rm.z);
#endif
	// Bumps that turn within one pixel make the surface rougher for the eye. Without this, smooth walls sparkle at a distance. It holds for a surface without a known roughness too.
	s.turn = min(0.5 * (dot(nx, nx) + dot(ny, ny)), 0.18);
	if (rm.x < 0.01) return s;
	float r = clamp(rm.x, OBF2_SURFACE_SMOOTHEST, 1.0);
	s.a2 = min(r * r * r * r + s.turn, 1.0);
	return s;
}

// Switch specularAA, after OBF2_ReadSurface. more = the larger one of OBF2_SpecTurn and OBF2_SpecBumps
void OBF2_SurfaceCalm(inout OBF2Surface s, float more)
{
	float turn = max(s.turn, more * OBF2_SpecAA());
	if (s.a2 > 0.0) s.a2 = min(s.a2 - s.turn + turn, 1.0);
	s.turn = turn;
}

#if OBF2_TIER >= 2026
// Houses. A sheet of steel that is rusty is not metal for the eye: rust is rough and has the colour in its depth, as brick has. The table knows only the texture as a whole, and with metal the rust got an
// orange highlight as strong as that of bare steel (corrugated walls on Kubra Dam). Rust = the table says metal, and the texture is strongly orange here. Grey and zinc parts of the sheet stay as they are.
void OBF2_SurfaceRust(inout OBF2Surface s, float3 albedo)
{
	// A map with a value for each texel (<texture>_rm.dds) lets the steel vary from 0.35 to 0.65, and the light spots of the compressed gloss picture come out smooth. The highlight and the mirror are then up to ten times
	// as strong there: square blotches on a garage door (Clean Sweep), pale streaks on the roof of a hangar (Daqing, 2026-12-28). Steel on houses is weathered: no smoother than the texture as a whole, as without a map.
	[branch] if (OBF2SurfaceRow.z > 0.5 && OBF2SurfaceParams.y <= 0.0 && OBF2SurfaceParams.z <= 0.0 && s.a2 > 0.0)
	{
#if OBF2_REALISM
		// Paint and stone in such a map get the limit too that they have without a map (OBF2_GlossRough): a painted door is no steel for the map, so its smooth spots stayed. Glass and glazed tiles (0.31 and less) keep theirs.
		// The map takes up to 0.23 from the roughness of the paint (0.50) where the gloss picture is light, so spots of a painted door went below 0.31 and kept their mirror while the door round them lost it: pale spots with an
		// outline. A texture that is paint or sheet steel as a whole (0.4 to 0.65 in the table) has its limit below that.
		float listed = sqrt(sqrt(max(s.a2 - s.turn, 0.0))), glassy = lerp(0.31, 0.21, smoothstep(0.37, 0.4, OBF2SurfaceRow.x) * (1.0 - smoothstep(0.65, 0.7, OBF2SurfaceRow.x)));
		float least = lerp(OBF2_GLOSS_WALL * smoothstep(glassy, glassy + 0.04, listed) * saturate(OBF2SurfaceParams.w), OBF2_GLOSS_STEEL * smoothstep(0.12, 0.2, listed), s.metal);
#else
		float least = OBF2SurfaceRow.x > 0.0 ? min(OBF2SurfaceRow.x, OBF2_GLOSS_STEEL) : OBF2_GLOSS_STEEL;
		least *= s.metal * smoothstep(0.12, 0.2, sqrt(sqrt(max(s.a2 - s.turn, 0.0))));      // polished steel and chrome (0.12 and less) stay
#endif
		s.a2 = max(s.a2, min(least * least * least * least + s.turn, 1.0));
	}
	float rust = saturate(5.9 * (albedo.r - albedo.b) / max(albedo.r, 0.02) - 1.47) * step(albedo.b, albedo.g) * smoothstep(0.05, 0.3, s.metal);      // 0.25 = not yet, 0.42 = all. The wall on Kubra Dam has about 0.4 on average
	s.metal *= 1.0 - rust;
	float rough = OBF2_RUST_ROUGH * OBF2_RUST_ROUGH;
	if (s.a2 > 0.0) s.a2 = max(s.a2, rough * rough * rust);
}
#endif

// The highlight, 1 at the peak of the old shape. nh = normal . half vector, oldA2 = a2 of the shape that the shader had before.
float OBF2_SurfaceLobe(float nh, float oldA2, OBF2Surface s)
{
	float a2 = s.a2 > 0.0 ? s.a2 : min(oldA2 + s.turn, 1.0);
	float d = nh * nh * (a2 - 1.0) + 1.0;
	return min(oldA2 / a2, OBF2_SURFACE_PEAK) * a2 * a2 / (d * d);
}

// Colour of the highlight. albedo = colour of the surface without light. Metal takes the hue of the surface, with the brightness of the highlight kept.
float3 OBF2_SurfaceTint(float3 albedo, OBF2Surface s)
{
	float grey = dot(albedo, float3(0.299, 0.587, 0.114));
	return lerp(float3(1.0, 1.0, 1.0), clamp(albedo / max(grey, 0.02), 0.0, 1.6), s.metal * saturate(grey * 20.0));
}
#endif
