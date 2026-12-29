// bf2ce-enhanced: ENHANCED water base (vanilla form). Served INSTEAD OF shaders/RaShaderWaterBase.fx when openbf2.gfx.enhanced.water is 1
// (order in Geom/WaterShader.cpp: this file; else openbf2_waterbase.fx for openbf2.water.shader 1; else stock). Without water.shader 1 the wave constants stay 0: flat water.
// Built from the Real-water thread's openbf2_waterbase.fx (branch theoretical/ce/feature/real-water, commit 0f2249d56 + 1942f7438): the wave vertex code is THEIRS
// (shared include openbf2_waterwaves.fxh, install it next to this file), the technique and the pixel shader below are a copy of theirs with ONE change:
// the final composition is `OBF2_WaterLook(...)` (OpenBF2_WaterLook.fxh) while any OBF2_WATER_* look define is set; otherwise their exact lines run.
// Keep the pixel part in sync with theirs (their interface comment block is kept below). Their OPENBF2_WATER_FOAM is not defined when enhanced.water is 1.
// The XPACK form is NOT handled here (see 06-water-reflection.md section 7): the redirect should send the xpack include to their xpack file.
// [CHOSEN, not recovered] OpenBF2 water shader layer (real-water thread, step 6).
//
// Loaded INSTEAD OF the shipped shaders/RaShaderWaterBase.fx when openbf2.water.shader is 1: the engine
// maps that include to this file (RendDX9/Ra/EffectManager.cpp, raIncludeOpen) and maps the name
// "shaders/openbf2_orig_waterbase.fx" to the shipped file, which this file includes. Nothing shipped is
// edited or copied. The shipped technique is renamed away; this file adds a replacement technique named
// defaultTechnique (the name RaShader::build looks up first) for the 3D water with the PS_20 pixel shader
// (Water3D, WaterHighEnd3D, WaterDistant3D, WaterSurrounding3D). Every other variant (2D water, the 1.x
// pixel shaders) keeps the shipped technique untouched.
//
// Vertex shader (vs_2_0): forward Gerstner displacement with the constants the game publishes from the same
// wave set the physics uses (Physics/WaterWaves.cpp, water_waves::shaderData). With no wave data the
// amplitudes are 0 and the surface is flat.
// Pixel shader: the shipped look, plus
//   OPENBF2_WATER_PHASES  two-phase flow-style normal scroll (half-period offset, triangle weights, UV jump,
//                         position noise on the phase)
//   OPENBF2_WATER_FOAM    white caps from the compression of the Gerstner surface (Jacobian)
// These two are compile-time switches taken from the virtual RaDefines.fx (openbf2.water.shaderPhases,
// openbf2.water.shaderFoam); reload the effects after changing them.

#if defined(USE_3DTEXTURE) && defined(PS_20) && !_FORCE_1_3_SHADERS_
#define OPENBF2_WATER 1
#define defaultShader OpenBF2_ShippedWaterTechnique
#endif

// The two-phase scroll needs more than the 64 arithmetic slots of ps_2_0 (PSVERSION 20); that profile keeps
// the single sample, so the effect always compiles. ps_2_a/2_b/3_0 (PSVERSION 21, 22, 30) get the phases.
#if defined(OPENBF2_WATER_PHASES) && defined(PSVERSION)
#if PSVERSION < 21
#undef OPENBF2_WATER_PHASES
#endif
#endif

#include "shaders/openbf2_orig_waterbase.fx"
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_RadialFog.hlsli"   // switch radialFog
#if !(OBF2_TIER >= 2020 && OBF2_SM5)
#undef OBF2_WATER_DEPTHCOLOR                             // it needs the picture of what lies under the water. The light map does not help: its r is the depth on lakes only, not on the sea
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_SpecularAA.hlsli"
#if OBF2_REALISM
#include "shaders/OpenBF2_RealLight.hlsli"
#endif
#endif
#include "shaders/OpenBF2_WaterLook.fxh"
#if OBF2_TIER >= 2020 && OBF2_SM5
#include "shaders/OpenBF2_WaterMirror.hlsli"
#include "shaders/OpenBF2_WaterFoam.hlsli"
#include "shaders/OpenBF2_WaterWake.hlsli"
#include "shaders/OpenBF2_WaterAir.hlsli"
#if OBF2_TIER >= 2026
#include "shaders/OpenBF2_Night.hlsli"
#endif
#if OBF2_REALISM
#include "shaders/OpenBF2_BounceMap.hlsli"
#include "shaders/OpenBF2_LocalMirror.hlsli"
#include "shaders/OpenBF2_SkyMirror.hlsli"
#endif
#endif

#ifdef OPENBF2_WATER
#undef defaultShader

// ---- constants set by the game by name (not listed in the parameter blocks) ------------------------------
vec4 OpenBF2PsCtl;       // x normal strength of the wave slope, y foam threshold (Jacobian), z foam gain, w 0
vec4 OpenBF2Phase;       // x phase 0..1 of the flow cycle, y cycle counter, zw uv displacement over one cycle
vec4 OpenBF2FoamColor;   // rgb foam colour

// Wave vertex code (constants OpenBF2WaveA/B, the OPENBF2_VS_OUT interpolants with the Wave slope/Jacobian,
// OPENBF2_WAVE, openbf2WaterVertexShader) lives in the shared include; the DX12 water look uses the same file.
#define OPENBF2_WAVES_VANILLA 1
#include "shaders/openbf2_waterwaves.fxh"

#if OBF2_TIER >= 2026 && OBF2_SM5
#define OBF2_WATER_NIGHT OBF2_IsNight()
#if OBF2_REALISM
float obf2WaterSky() { return OBF2_IsNight() ? OBF2Night[4].z : 1.0; }      // switch nightSky: the sky in the water is as dark as the sky over it. By day 1
static float2 obf2Roof = float2(1.0, 1.0);       // OBF2_WaterRoof
#define OBF2_WATER_OWN (_WaterColor.rgb * obf2WaterSky())      // the colour of the water itself is light of the sky that comes back out of it
#endif
#else
#define OBF2_WATER_NIGHT false
#endif
// The sun, from it to the scene, in the world. A lake behind a dam can be an object with water on it (Fushe Pass), and an object gets Lights[0].dir turned as the object is turned: its fog had not the glow
// that the sky beside it has (a dark blue field with sharp edges in the haze, 2026-12-29), and the sun glittered in the wrong place, as in the original game.
#if OBF2_REALISM && OBF2_TIER >= 2020 && OBF2_SM5
float4 OBF2SunDirection;       // from the sun to the scene, world space (Geom/EnhancedTextures.cpp)
#define OBF2_WATER_SUN OBF2SunDirection.xyz
#else
#define OBF2_WATER_SUN Lights[0].dir
#endif
#ifndef OBF2_WATER_OWN
#define OBF2_WATER_OWN _WaterColor.rgb
#endif
#ifdef OBF2_WATER_DEPTHCOLOR
#include "shaders/OpenBF2_WaterDepth.hlsli"
#endif

#if OBF2_REALISM && OBF2_SM5
// "2026 realistic": the fog in front of the water gets the same light as the fog in front of the land (openbf2_fogvolume.fx). The fixed fog of the pass has one colour for all directions, so the
// vertex shader turns it off (1 = no fog) and the pixel shader does it. Without the switch volumetricFog the colour is the one of the map, as before.
#include "shaders/OpenBF2_FogLight.hlsli"
float4 OBF2FogLight[4];                  // see OpenBF2_FogLight.hlsli; [2].w = 1 or more when the switch is on and the level has values
#include "shaders/OpenBF2_LampAir.hlsli"
#endif
#if OBF2_SHARP_SUN
#include "shaders/OpenBF2_SunMap.hlsli"
#endif
#if (OBF2_REALISM || OBF2_TIER >= 2020) && OBF2_SM5
#define OBF2_WATER_PLACE 1                               // the pixel shader knows its place in the picture
struct OBF2_WATER_OUT { OPENBF2_VS_OUT Base; float3 Far : TEXCOORD9; };      // z = distance along the view, xy = place in the picture * z
OBF2_WATER_OUT obf2WaterVS(vec4 inPos : POSITION0, vec2 lmtex : TEXCOORD1)
{
	OBF2_WATER_OUT Out;
	Out.Base = openbf2WaterVertexShader(inPos, lmtex);
	Out.Far = Out.Base.Pos.xyw;
#if OBF2_REALISM
	Out.Base.Fog = 1.0;
#else
	Out.Base.Fog = OBF2_FogCorner(Out.Base.Pos);      // with radialFog in the pixel shader
#endif
	return Out;
}
#else
OPENBF2_VS_OUT obf2WaterFogVS(vec4 inPos : POSITION0, vec2 lmtex : TEXCOORD1)
{
	OPENBF2_VS_OUT Out = openbf2WaterVertexShader(inPos, lmtex);
	Out.Fog = calcFog(OBF2_FogWay(Out.Pos));
	return Out;
}
#endif

// ---- Public interface of the pixel shader (read by the DX12 water look, keep names and meaning) -------------
//   TN         normal after TN.xz += Wave.xy * OpenBF2PsCtl.x and, with OPENBF2_WATER_PHASES, the two-phase blend
//              (the flow blend); the wave slope is in VsData.Wave.xy, the Jacobian in VsData.Wave.z
//   lookup     -(WorldSpaceCamPos - VsData.Position), the view ray used for reflect()
//   lightmap   baked lightmap sample (r = alpha mask, g = baked sun shadow) or PointColor with NO_LIGHTMAP
//   shadFac    lightmap.g times the dynamic sun shadow factor
//   foam       saturate((OpenBF2PsCtl.y - VsData.Wave.z) * OpenBF2PsCtl.z), only with OPENBF2_WATER_FOAM; the
//              foam mask. Skipped when openbf2.gfx.enhanced.water is 1 (the engine then does not define
//              OPENBF2_WATER_FOAM and the enhanced file's coastal foam replaces it)
//   envcol     texCUBE(CubeMapSampler, reflection), reflection = reflect(lookup, TN)
//   specular   pow(saturate(dot(-Lights[0].dir, normalize(reflection))), SpecularPower) * SpecularColor.a
//              (USE_SPECULAR only)

vec4 openbf2Water
(
in OPENBF2_VS_OUT VsData
) : COLOR
{
	vec4 finalColor;

#ifdef NO_LIGHTMAP
	vec4 lightmap = PointColor;
#else
	vec4 lightmap = tex2D(LightMapSampler, VsData.lmtex);
#endif

#ifdef OPENBF2_WATER_PHASES
	// Two layers of the same texture, half a cycle apart. Each layer slides along the flow for one cycle and
	// fades in and out with a triangle weight, so the sliding never shows its reset. A jump per cycle breaks the
	// repetition; a slow position noise shifts the phase so neighbouring areas do not reset together.
	scalar noise = (abs(frac(dot(VsData.Position.xz, vec2(0.0049, 0.0075))) - 0.5)
	              + abs(frac(dot(VsData.Position.xz, vec2(-0.0084, 0.0030))) - 0.5) - 0.5) * 0.5;
	scalar t0 = OpenBF2Phase.x + noise;
	scalar p0 = frac(t0);
	scalar p1 = frac(t0 + 0.5);
	scalar f0 = t0 - p0;
	scalar f1 = t0 + 0.5 - p1;
	scalar w0 = 1 - abs(1 - 2 * p0);
	scalar w1 = 1 - w0;
	vec3 tex0 = VsData.Tex;
	vec3 tex1 = VsData.Tex;
	tex0.xy += -OpenBF2Phase.zw * (p0 - 0.5) + vec2(0.248, 0.208) * (OpenBF2Phase.y + f0);
	tex1.xy += -OpenBF2Phase.zw * (p1 - 0.5) + vec2(0.248, 0.208) * (OpenBF2Phase.y + f1);
	vec3 TN = (tex3D(WaterMapSampler, tex0) * 2 - 1) * w0 + (tex3D(WaterMapSampler, tex1) * 2 - 1) * w1;
	TN = normalize(TN);
#else
	vec3 TN = tex3D(WaterMapSampler, VsData.Tex);
	TN = (TN * 2) - 1;
#endif

	// Slope of the displaced surface tilts the normal (x and z of the normal map are world x and z, y is up).
	TN.xz += VsData.Wave.xy * OpenBF2PsCtl.x;
#if OBF2_TIER >= 2020 && OBF2_SM5
	if (any(VsData.Wave.xy * OpenBF2PsCtl.x != 0.0))      // flat water stays as it was
	{
		float longer = length(TN);
		TN /= longer;                                    // reflect() needs the length 1
		OBF2WaterWaves = VsData.Wave.xy * OpenBF2PsCtl.x / longer;
	}
	OBF2_WakePrepare(VsData.Position.xz);                // openbf2.gfx.enhanced.waterWake, 0 change while it is off
	[branch] if (any(obf2WakeSlope != 0.0))
	{
		TN.xz += obf2WakeSlope;
		float wakeLonger = length(TN);
		TN /= wakeLonger;
		OBF2WaterWaves = (OBF2WaterWaves + obf2WakeSlope) / wakeLonger;      // a true slope, like that of the waves
	}
#endif

	vec3 lookup = -(WorldSpaceCamPos - VsData.Position);
#if OBF2_TIER >= 2020 && OBF2_SM5
	{
		// Short ripples. The normal map of the game lies 29 metres wide on the water, so its smallest ripples are half a metre long, and the mirror shows them soft and large, like syrup (Clean Sweep). The same map
		// again, 6 and 2 metres wide. Each size ends where its ripples get as small as two pixels. 2.2 and 3.6 are the roots of 4.7 and 13.3: shorter ripples change faster, but not as much as they are shorter.
		float2 wide = max(abs(ddx(VsData.Tex.xy)), abs(ddy(VsData.Tex.xy)));
		float pixel = max(wide.x, wide.y);
		float2 shown = saturate(1.6 - pixel * float2(4.7, 13.3) * 24.0);
		[branch] if (shown.x > 0.0)
		{
			obf2Ripples = (tex3Dlod(WaterMapSampler, float4(VsData.Tex.yx * 4.7 + 0.31, VsData.Tex.z * 2.2, 0)).xz * 2.0 - 1.0).yx * shown.x;
			[branch] if (shown.y > 0.0) obf2Ripples += (tex3Dlod(WaterMapSampler, float4(VsData.Tex.xy * float2(13.3, -13.3) + 0.67, VsData.Tex.z * 3.6, 0)).xz * 2.0 - 1.0) * float2(1.0, -1.0) * shown.y;
			obf2Ripples *= OBF2_WATER_FINE;
		}
	}
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	TN = OBF2_WaterAirNormal(TN, VsData.Position, length(lookup));      // under a helicopter, switch wind
#endif
	vec3 reflection = reflect(lookup, TN);
	vec3 envcol = texCUBE(CubeMapSampler, reflection);
#if OBF2_REALISM && OBF2_TIER >= 2026 && OBF2_SM5
	envcol *= obf2WaterSky();
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	float4 bank = OBF2_WaterMirrorFind(VsData.Position, lookup, TN, VsData.Wave.xy * OpenBF2PsCtl.x + obf2WakeSlope);      // what stands on the bank, a = 0 while the switch waterMirror is off
	#if OBF2_REALISM
	{
		float3 way = reflect(normalize(lookup), normalize(obf2Calmer(TN, OBF2_MIRROR_RIPPLE)));
		way.y = max(way.y, 0.02);
		way = normalize(way);
		// Switch skyMirror: the clouds that stand over the water now. Far water has more ripples in one pixel than the normal map shows: a wider part of the sky.
		float least = OBF2_SkyLeast(way);
		float rippled = 0.25 * OBF2_SpecTurn(way) * OBF2_SpecAA();      // switch specularAA: ripples smaller than a pixel. The mirrored direction turns twice as far as the water
		[branch] if (OBF2_SkyIsThere()) envcol = pow(OBF2_SkySeen(way, OBF2_SpecRough(lerp(0.1, 0.35, saturate(length(lookup) / 150.0)), rippled), least), 1.0 / 2.2);
		envcol = OBF2_WaterFarColour(envcol, way);           // the same sky with the fog that stands before it, 0 change while waterMirror is off
	#if OBF2_TIER >= 2026
		// Switch backgroundLight: in the closed dock of the carrier of Wake Island the water was bright blue, because neither the sky in it nor its own colour knew of the roof. Beside a wall nothing changes here.
		obf2Roof = OBF2_WaterRoof(VsData.Position);
		envcol *= smoothstep(0.0, 0.15, obf2Roof.x);
	#endif
		// Switch localMirror: the picture on the screen does not hold the underside of a bridge, and the sky lay in the water there with a hard edge. The pictures of the level know walls and bridges. The sky itself
		// stays the one of the sky map: it has the clouds.
		// Where the picture on the screen shows the sky for the whole way of the ray, the sky is there. The pictures of the level are made for places many metres away and took the trees of the bank for it: a dark wedge
		// with straight edges on the lake of Dragon Valley. The same where the bank in the picture covers all: there they need not be read.
		float3 white = OBF2WaterFoam[1].rgb + OBF2WaterFoam[2].rgb;      // a white thing in the sun
		float unseen = (1.0 - obf2FarKnown) * (1.0 - obf2FarSky * obf2MirrorOpen);
		float asks = unseen * (1.0 - bank.a);
		[branch] if (OBF2LocalMirror[0].w > 0.5 && OBF2RealLight[0].w > 0.0 && white.g > 0.0)
		{
			[branch] if (asks > 0.004)
			{
				float4 here = OBF2_LocalMirror(VsData.Position + float3(0.0, 0.4, 0.0), way, OBF2_SpecRough(0.1, rippled));
				// Not here.a: where no picture is sure of the point, the ray still meets the bridge. The sky came in there, as white torn patches in the water under it. obf2LocalTrust takes away what is only drawn long: the thin posts of the boathouse on Songhua gave streaks over the whole river.
				envcol = lerp(envcol, obf2Lum(white) * obf2Film(here.rgb), obf2LocalKnown * obf2LocalThing * obf2LocalTrust * unseen * OBF2RealLight[0].w);
			}
			obf2LocalKnown = max(obf2LocalKnown, 1.0 - asks);       // what the picture on the screen shows is known too
		}
	}
	#endif
	envcol = lerp(envcol, bank.rgb, bank.a);
#endif

#ifdef USE_SPECULAR
	scalar specular = saturate(dot(-OBF2_WATER_SUN, normalize(reflection)));
#if OBF2_TIER >= 2020 && OBF2_SM5
	specular = OBF2_SpecPow(specular, SpecularPower, OBF2_SpecTurn(normalize(reflection)) * OBF2_SpecAA()) * SpecularColor.a;      // switch specularAA
#else
	specular = pow(specular, SpecularPower) * SpecularColor.a;
#endif
#endif

	scalar shadFac = lightmap.g;
#if OBF2_SHARP_SUN
	{
		// The light map holds sun x slope, so flat water in the sun has the height of the sun there (Clean Sweep 0.30, Daqing 0.87). The picture must not lift the smear of a shadow above that: it lifted it to 1,
		// and a bright, flat rim with steps lay round each shadow on the sea of Clean Sweep.
		scalar open = max(saturate(-OBF2_WATER_SUN.y), 0.05);
		shadFac = OBF2_SunMapThing(shadFac, VsData.Position, VsData.Position, open * smoothstep(0.04, 0.35, lightmap.g / open));       // switch sunMap: no sun glints under a bridge, and a clear edge of its shadow
	}
#endif
	scalar moving = 1;
#ifdef USE_SHADOWS
	moving = getShadowFactor(ShadowMapSampler, VsData.TexShadow);
#endif
#if OBF2_SHARP_SUN
	moving = OBF2_ThingPlantIn(shadFac, moving, VsData.Position);      // switch thingShadows: boats, helicopters and soldiers on the water
#endif
	shadFac *= moving;
	scalar inLight = shadFac;                                // where the water has all its light
#if OBF2_TIER >= 2026 && OBF2_SM5
	if (OBF2_IsNight()) inLight = 1;                        // night levels: the light map has no sun, so all water lay in the "shade" and was black. Its light is the sky
#endif
	scalar lerpMod = -(1 - saturate(inLight+SHADOW_FACTOR));
	scalar clearSky = 1;
#if OBF2_REALISM && OBF2_TIER >= 2020 && OBF2_SM5
	// The original mirrors less where the sun does not reach the water. But the sky still shines on water in the shade of a hill or a house, so the edge of that shade stood on the water as a line between waves and a flat,
	// dark surface. Under a bridge localMirror knows what stands above. Where no picture of the level is near, a part of the old rule stays.
	if (OBF2_SkyIsThere()) lerpMod *= OBF2_WATER_SHADE_MIRROR * (1.0 - obf2LocalKnown);
	if (OBF2WaterFoam[1].w > 0.5) clearSky = saturate(OBF2WaterFoam[2].w);      // how much of the sun gets through the clouds of this map
	{
		// The colour of the water itself is light that comes back out of it, so it gets darker where the sun does not reach the water, see obf2BodyInShade. In the sun nothing changes: the makers of the maps chose
		// the colour for that.
		vec3 white = OBF2WaterFoam[1].rgb + OBF2WaterFoam[2].rgb;
		scalar inSun = saturate(inLight / max(saturate(-OBF2_WATER_SUN.y), 0.05));                        // the light map holds sun x slope
		obf2BodyKnown = obf2Lum(white) > 0.0;
		if (obf2BodyKnown) obf2BodyLeft = lerp(1.0, pow(saturate(OBF2WaterFoam[2].rgb / max(white, 1e-3)), obf2BodyCurve()), OBF2_WATER_BODY_SHADE * (1.0 - inSun));
	#if OBF2_TIER >= 2026
		if (obf2BodyKnown) obf2BodyLeft *= lerp(obf2Roof.y, 1.0, OBF2_IsNight() ? 0.0 : inSun);
	#endif
	}
#endif

#if defined(OBF2_WATER_LOOK)
#ifdef OBF2_WATER_GLITTER
	vec3 TN2 = tex3D(WaterMapSampler, VsData.Tex * vec3(3.1, 3.1, 1.76)) * 2 - 1;      // 1.76 = root of 3.1: short waves change faster, but not as much as they are shorter
#else
	vec3 TN2 = vec3(0,0,0);
#endif
#ifdef USE_SPECULAR
	finalColor = OBF2_WaterLook(envcol, OBF2_WATER_OWN, SpecularColor, specular, lerpMod, lightmap.r, _WaterColor.w, TN, TN2, lookup, OBF2_WATER_SUN, shadFac, clearSky);
#else
	finalColor = OBF2_WaterLook(envcol, OBF2_WATER_OWN, vec3(0,0,0), 0, lerpMod, lightmap.r, _WaterColor.w, TN, TN2, lookup, OBF2_WATER_SUN, shadFac, clearSky);
#endif
#ifdef OBF2_WATER_DEPTHCOLOR
	[branch] if (OBF2_WaterDepthOn(lookup))
		finalColor = OBF2_WaterDepthColour(envcol, OBF2WaterShare, OBF2_WATER_OWN, OBF2WaterGlint, finalColor.a, TN, lookup, saturate(inLight), OBF2_WATER_NIGHT ? 0 : clearSky);
#endif
#else
#ifdef USE_SPECULAR
	finalColor.rgb = (specular * SpecularColor * shadFac) + lerp(_WaterColor, envcol, COLOR_ENVMAP_RATIO + lerpMod);
#else
	finalColor.rgb = lerp(_WaterColor, envcol, COLOR_ENVMAP_RATIO + lerpMod);
#endif
	finalColor.a = lightmap.r + _WaterColor.w;
#endif

#ifdef OPENBF2_WATER_FOAM
	// White caps where the surface is compressed (Jacobian below the threshold), lit like the water.
	scalar foam = saturate((OpenBF2PsCtl.y - VsData.Wave.z) * OpenBF2PsCtl.z);
	finalColor.rgb = lerp(finalColor.rgb, OpenBF2FoamColor.rgb * (0.4 + 0.6 * shadFac), foam);
	finalColor.a = max(finalColor.a, foam * lightmap.r);
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
	finalColor = OBF2_WaterFoamOver(float4(finalColor.rgb, saturate(finalColor.a)), saturate(lightmap.r + _WaterColor.w), VsData.Position, length(lookup), TN, saturate(shadFac));     // openbf2.gfx.enhanced.waterFoam, 0 change while it is off
	finalColor = OBF2_WakeOver(finalColor, saturate(lightmap.r + _WaterColor.w), VsData.Position.xz, length(lookup), TN, saturate(shadFac));      // openbf2.gfx.enhanced.waterWake, 0 change while it is off
	finalColor = OBF2_WaterAirSpray(finalColor, saturate(shadFac));
#endif
#if OBF2_SM5
	finalColor.a = saturate(finalColor.a);               // the sum above goes over 1 in deep water. A target of 8 bits stops it, a float target (openbf2.gfx.enhanced.floatScene) does not
#endif
	return finalColor;
}

#ifdef OBF2_WATER_PLACE
vec4 obf2WaterPS(OBF2_WATER_OUT In) : COLOR
{
	vec3 fog = FogColor.rgb;
	scalar f = saturate(calcFog(OBF2_FogWay(float4(In.Far.xy, 0.0, In.Far.z))));      // calcFog goes far below 0 behind the end of the fog: without the limit the sea had a white line at the horizon
	vec3 toWater = In.Base.Position - WorldSpaceCamPos.xyz;
#ifdef OBF2_WATER_DEPTHCOLOR
	OBF2_WaterDepthPrepare(toWater, In.Far);
#endif
#if !OBF2_REALISM
	OBF2WaterFogAway = vec4(fog, f);
	vec4 water = openbf2Water(In.Base);
	water.rgb = OBF2_FogHere(water.rgb, float4(In.Far.xy, 0.0, In.Far.z));      // with radialFog off the fixed fog of the pass comes after this shader
	return water;
#else
	if (OBF2FogLight[2].w > 0.5)
	{
		vec3 view = normalize(toWater);
		fog = OBF2_FogGlow(OBF2FogLight, OBF2_FogOnScreen(OBF2FogLight, dot(view, -OBF2_WATER_SUN), view.y, 1.0), FogColor.rgb, view.y);
	}
#if OBF2_TIER >= 2020
	OBF2WaterFogAway = vec4(fog, f);                     // read by OBF2_WaterMirrorFind
#endif
	vec4 water = openbf2Water(In.Base);
	water.rgb = lerp(fog, water.rgb, f);
	water.rgb = OBF2_DustOnScreen(OBF2FogLight, water.rgb, dot(normalize(toWater), -OBF2_WATER_SUN), OBF2_DustAlong(length(toWater), f) * obf2OpenAir(OBF2FogLight[2].w), 1.0 - f, OBF2_DustBright(OBF2FogLight));       // the same dust in the air as over the land
	[branch] if (OBF2_LampAirOn())                         // and the same lamps
	{
		scalar metres = length(toWater);
		float2 pixel = float2(In.Far.x / In.Far.z * 0.5 + 0.5, 0.5 - In.Far.y / In.Far.z * 0.5) * OBF2ManyLightsParams.yz;
		water.rgb = OBF2_LampAirOnScreen(water.rgb, OBF2_LampsInAir(WorldSpaceCamPos, toWater / metres, metres, pixel, FogRange, FogColor.w, OBF2_FogWay(float4(In.Far.xy, 0.0, In.Far.z)) / metres, OBF2FogLight[3].w));
	}
	return water;
#endif
}
#endif

technique defaultTechnique
{
	pass P0
	{
#ifdef OBF2_WATER_PLACE
		vertexshader	= compile vs_2_0 obf2WaterVS();
		pixelshader		= compile PSMODEL obf2WaterPS();
#else
		vertexshader	= compile vs_2_0 obf2WaterFogVS();
		pixelshader		= compile PSMODEL openbf2Water();
#endif

		fogenable		= true;
#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif
		CullMode		= NONE;
		AlphaBlendEnable= true;
		AlphaTestEnable = true;
		alpharef = 1;

		SrcBlend		= SRCALPHA;
		DestBlend		= INVSRCALPHA;
	}
}

#endif // OPENBF2_WATER
