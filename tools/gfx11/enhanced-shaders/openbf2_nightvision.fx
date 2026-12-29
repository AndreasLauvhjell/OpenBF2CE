// OpenBF2: night vision goggles as they are (switch openbf2.gfx.enhanced.nightVision, both zips of 2026). Own code. Takes the place of the pass TVEffect_Gradient_Tex of the original game: a grey picture
// through a colour table with a little noise of a TV. Drawn by drawNightVision in RendDX9/EnhancedNightVision.inl.
//
// What a real tube does, and where it is here:
//   Colour      The cathode of a tube of the third generation (gallium arsenide) sees green, red and most of all near infrared, and nearly no blue. Leaves throw back most of the infrared, so they are bright.
//               The game has no infrared, so it is guessed from red, green and how green a thing is (tubeSees).
//   One colour  The picture comes from a phosphor. P43 is yellow-green, "white phosphor" (P45) is a pale blue-white.
//   Gain        The tube makes the light 40 000 times as strong, and an automatic circuit turns that down when much light comes in, for the whole picture at once (measurePS).
//   Halo        About a fifth of the electrons bounce off the plate inside the tube and land again up to twice the gap before the plate away (US 9177764 and US 7023126). A gap of 0.25 mm is 1.1 degrees of the
//               picture. So every point gives a fifth of its light to a round disc of that size. Round a lit pole that is 2 to 4 percent of its light, at the edge of a lit wall 10 at most: hardly seen. A lamp has
//               some thousand times the light of the wall beside it, so its disc is as bright as the tube can show: the well known round halo, always of the same size (haloPS).
//               All light in the picture makes a thin veil over the dark parts.
//   Grain       In the dark few photons come in, and each one is a spark: the picture boils. The less light the more noise and the less sharp. It is the noise of counting, the root of the number, so it
//               must not be the same everywhere as on a TV.
//
//   1. OpenBF2NightMeasure  one pixel, A32B32G32R32F: x = gain, y = light of the bright parts in the whole picture
//   2. OpenBF2NightBright   360 rows: x = the light as the tube shows it, y = lamps
//   3. OpenBF2NightHalo     360 rows: both, spread over a round, flat disc
//   4. OpenBF2NightApply    full size
//
// It shows no more than the original pass: the light and the fog of the level with night vision (nightvision.con) stay, so what the fog hides stays hidden, and the largest gain is held low.
// Inputs by SEMANTIC:
//   TEXLAYER0 the scene (1 and 2) or the bright parts (3)   TEXLAYER1 the pixel of this frame (2, 4) or of the last one (1)   TEXLAYER2 the halo
//   NIGHTTUBE   x = share of the way to a higher gain, y = to a lower one, z = number of the picture of the noise, w = share of the next one
//   NIGHTSHAPE  x, y = size of a texel of the target, z = width / height, w = radians for the height of the picture (small in a scope)
//   NIGHTCOLOUR rgb = colour of the phosphor (light, not gamma)
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

#define OBF2_TUBE_MIDDLE 0.16      // brightness (light, white = 1) that the gain tries to give the picture
#define OBF2_TUBE_LEAST 0.7        // least and most gain. Dark places are about as bright as in the original pass with 0.7 to 1.2 (12 places, pictures of 2026-12-28): the level is lit for night vision already,
#define OBF2_TUBE_MOST 1.2         // and more would show things that the original hides
#define OBF2_TUBE_FULL 0.9         // the phosphor shines no brighter
#define OBF2_TUBE_BEND 0.18        // from this brightness on, light counts less and less (tubeBends)
#define OBF2_TUBE_SLOPE 0.11       // and this is how much 2.7 times as much light adds there
#define OBF2_TUBE_DETAIL 1.5       // floors under strong lamps: how much stronger small differences show (applyPS)
#define OBF2_TUBE_HALO 0.019       // radius of the halo in radians: 1.1 degrees
#define OBF2_TUBE_BACK 0.2         // part of the electrons that bounces off
#define OBF2_TUBE_LAMP 300.0       // more light than this comes from a lamp only: OBF2_LampAirOnScreen in OpenBF2_LampAir.hlsli writes 40, and that is light 3300. Lit floors have 10 to 100 (pictures of 2026-12-29)
#define OBF2_TUBE_DISC 0.22        // light of the halo of a lamp
#define OBF2_TUBE_GRAIN 0.0011     // size of a spark in radians
#define OBF2_TUBE_NOISE 0.045      // noise of a surface with the signal 1, against that signal

float4 NightTube : NIGHTTUBE;
float4 NightShape : NIGHTSHAPE;
float4 NightColour : NIGHTCOLOUR;
texture SceneTex : TEXLAYER0;
texture GainTex : TEXLAYER1;
texture HaloTex : TEXLAYER2;
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GainSampler = sampler_state { Texture = (GainTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler HaloSampler = sampler_state { Texture = (HaloTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT nightVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

// The middle of the texel that is drawn: the quad has the texture places of a target as large as the screen (as glareMiddle in openbf2_exposure.fx).
float2 nightMiddle(float2 tex) { return (floor(tex / NightShape.xy) + 0.5) * NightShape.xy; }

// What the cathode gets from a colour of the picture, as light. Grey stays as bright as it is.
float tubeSees(float3 colour)
{
	float3 light = pow(clamp(colour, 0.0, 45.0), 2.2);
	float leaves = max(light.g - 0.5 * (light.r + light.b), 0.0);
	return dot(light, float3(0.6, 0.35, 0.05)) + 1.5 * leaves;
}
// The levels light their lamps 3 to 4 times as strong with night vision, on the scale of the picture; that is 10 to 20 times the light. So the ground under a lamp has up to 100 times the light that the
// phosphor can show. The original pass cuts that off: 10 to 55 % of its picture is one flat green. A modern tube switches itself on and off so fast that places in strong light keep their detail. Here: straight
// up to OBF2_TUBE_BEND, then the logarithm, with no step in between. Light 1 gives 0.41, light 6 gives 0.62, light 70 gives 0.89.
float tubeBends(float light) { return min(light, OBF2_TUBE_BEND) + OBF2_TUBE_SLOPE * log(1.0 + max(light - OBF2_TUBE_BEND, 0.0) / OBF2_TUBE_SLOPE); }
float3 sceneAt(float2 uv) { return tex2Dlod(SceneSampler, float4(uv, 0, 0)).rgb; }

float4 measurePS(VS_OUT i) : COLOR
{
	float2 sum = 0.0;
	float bright = 0.0;
	[loop] for (int row = 0; row < 14; ++row)
		[unroll] for (int k = 0; k < 24; ++k)
		{
			float2 at = float2((float(k) + 0.5) / 24.0, (float(row) + 0.5) / 14.0), off = (at - 0.5) * 2.0;
			float seen = tubeSees(sceneAt(at)), weight = 0.35 + exp(-1.5 * dot(off, off));
			sum += float2(min(seen, 1.5), 1.0) * weight;                                         // the circuit counts the current of the whole tube: the plain mean, not that of the logarithm
			bright += min(seen, 4.0) / 336.0;
		}
	float mean = sum.x / sum.y, wanted = clamp(OBF2_TUBE_MIDDLE / max(mean, 1e-4), OBF2_TUBE_LEAST, OBF2_TUBE_MOST);
	float last = tex2Dlod(GainSampler, float4(0.5, 0.5, 0, 0)).x;
	last = (last >= 0.05 && last <= 20.0) ? last : wanted;                                       // first picture
	return float4(last * pow(wanted / last, wanted > last ? NightTube.x : NightTube.y), bright, mean, 1.0);
}

float4 brightPS(VS_OUT i) : COLOR
{
	float gain = tex2Dlod(GainSampler, float4(0.5, 0.5, 0, 0)).x;
	float2 middle = nightMiddle(i.Tex), sum = 0.0;
	[unroll] for (int k = 0; k < 16; ++k)
	{
		float2 place = (float2(k % 4, k / 4) - 1.5) * 0.5;                                       // over 2 texels: the 64 places of haloPS lie 1.5 texels apart and must not miss a far lamp
		float light = tubeSees(sceneAt(middle + place * NightShape.xy));
		sum += float2(tubeBends(min(light, OBF2_TUBE_LAMP) * gain), saturate((light - OBF2_TUBE_LAMP) / 1000.0));
	}
	return float4(sum / 16.0, 0.0, 1.0);
}

// 64 places on a disc, all with the same weight: a flat, round spot with a clear edge. 48 of them inside, 16 on the rim: that is a little brighter, as in photographs through a tube.
float4 haloPS(VS_OUT i) : COLOR
{
	float2 middle = nightMiddle(i.Tex), size = OBF2_TUBE_HALO / max(NightShape.w, 0.01) * float2(1.0 / NightShape.z, 1.0);
	size = min(size, float2(0.25 / NightShape.z, 0.25));                                         // a scope that magnifies much
	float2 sum = 0.0;
	[loop] for (int k = 0; k < 64; ++k)
	{
		float rim = k < 48 ? sqrt((float(k) + 0.5) / 48.0) * 0.93 : 0.97, turn = 2.399963 * float(k);
		sum += tex2Dlod(SceneSampler, float4(middle + float2(cos(turn), sin(turn)) * rim * size, 0, 0)).xy;
	}
	return float4(sum / 64.0, 0.0, 1.0);
}

// Two numbers 0..1 for a cell of the noise and a picture of it. Whole numbers, so all cards make the same.
float2 nightHash(int2 cell, int picture)
{
	uint n = uint(cell.x) * 1597334677u ^ uint(cell.y) * 3812015801u ^ uint(picture) * 2798796415u;
	n = (n ^ (n >> 15)) * 2246822519u;
	n = (n ^ (n >> 13)) * 3266489917u;
	n ^= n >> 16;
	return float2(float(n & 65535u), float(n >> 16)) / 65535.0;
}
// Sparks: round soft spots at chance places. x = noise with the mean 0 and the spread 1, y = 0..1, near 1 only in the middle of a spot (for single bright sparks)
float2 nightGrain(float2 at, int picture)
{
	int2 cell = int2(floor(at));
	float2 inside = at - floor(at), result = 0.0;
	[unroll] for (int k = 0; k < 9; ++k)
	{
		int2 next = int2(k % 3 - 1, k / 3 - 1);
		float2 chance = nightHash(cell + next, picture);
		float2 away = float2(next) + 0.5 + 0.35 * (float2(frac(chance.x * 61.0), frac(chance.y * 61.0)) - 0.5) - inside;
		float near = exp(-3.0 * dot(away, away));
		result.x += (chance.x - 0.5) * near;
		result.y = max(result.y, chance.y * near);
	}
	return float2(result.x * 4.6, result.y);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 tube = tex2Dlod(GainSampler, float4(0.5, 0.5, 0, 0)).xy;
	float gain = tube.x, high = max(NightShape.w, 0.01);
	// The less light, the less sharp: 0.4 to 1.2 thousandths of the distance.
	float here = tubeSees(sceneAt(i.Tex)) * gain;
	float2 soft = lerp(0.0012, 0.0004, saturate(here * 6.0)) / high * float2(1.0 / NightShape.z, 1.0);
	float seen = here * 2.0;
	[unroll] for (int k = 0; k < 8; ++k)
	{
		float turn = 0.785398 * float(k) + 0.39;
		seen += tubeSees(sceneAt(i.Tex + float2(cos(turn), sin(turn)) * (k % 2 ? 1.0 : 0.6) * soft)) * gain;
	}
	seen = tubeBends(seen * 0.1);

	// The halo and the veil come from inside the tube. What the halo gives to the places around is lost at the place itself, so an even wall stays as bright as it is.
	float2 disc = tex2Dlod(HaloSampler, float4(i.Tex, 0, 0)).xy;
	float halo = OBF2_TUBE_BACK * (disc.x - seen) + OBF2_TUBE_DISC * (1.0 - exp(-500.0 * disc.y)), veil = 0.02 * min(tube.y * gain, 1.0) + 0.003;
	float signal = seen + halo + veil;
	// The switching of the tube works place by place: where all around is bright, small differences stay visible. Only there, so nothing dark gets clearer, and only small ones, so no edge gets a rim.
	signal += OBF2_TUBE_DETAIL * smoothstep(0.35, 0.6, min(disc.x, seen)) * clamp(seen - disc.x, -0.05, 0.05);

	// Noise of counting: spread = root of the light, and the gain makes both stronger. The eye adds up a few pictures of the tube, so one goes softly into the next.
	float2 at = i.Tex * float2(NightShape.z, 1.0) * high / OBF2_TUBE_GRAIN;
	at = at / max(1.0, 1.5 * NightShape.y * high / OBF2_TUBE_GRAIN);                               // a spark is never smaller than 1.5 pixels
	int picture = int(NightTube.z);
	float2 now = nightGrain(at, picture), then = nightGrain(at, picture + 1);
	float noise = lerp(now.x, then.x, NightTube.w) / sqrt(1.0 - 2.0 * NightTube.w * (1.0 - NightTube.w));
	float strength = OBF2_TUBE_NOISE * sqrt(max(seen + veil, 0.0) * gain);
	signal = max(signal + noise * strength, 0.0);
	float spark = max(now.y * (1.0 - NightTube.w), then.y * NightTube.w);
	signal += smoothstep(0.93, 1.0, spark) * 0.25 * saturate(1.0 - 5.0 * seen);                      // single sparks, only where it is dark

	// The phosphor: straight, then a soft end. Very bright parts look paler, for the eye and every camera.
	float shine = signal / pow(1.0 + pow(signal / OBF2_TUBE_FULL, 6.0), 1.0 / 6.0);
	float3 light = lerp(NightColour.rgb, float3(1.0, 1.0, 1.0), 0.35 * pow(shine, 3.0)) * shine;
	return float4(pow(light, 1.0 / 2.2), 1.0);
}

technique OpenBF2NightMeasure
{
	pass P0
	{
		VertexShader = compile vs_2_0 nightVS();
		PixelShader  = compile ps_3_0 measurePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2NightBright
{
	pass P0
	{
		VertexShader = compile vs_2_0 nightVS();
		PixelShader  = compile ps_3_0 brightPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2NightHalo
{
	pass P0
	{
		VertexShader = compile vs_2_0 nightVS();
		PixelShader  = compile ps_3_0 haloPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2NightApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 nightVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
