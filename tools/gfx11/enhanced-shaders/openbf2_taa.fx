// bf2ce-enhanced: smooth edges over time (openbf2.gfx.enhanced.temporalAA). Own code; the methods are common knowledge: a small shift of the picture in each frame, the old picture
// fetched from where each point was one frame ago, and old colours that do not fit the new surroundings are limited (variance clipping).
//
// Why: leaves, grass, wires and roof edges have steps and flicker when the camera moves. More samples per pixel (MSAA) cost much in this renderer and do not help cut-out leaves.
// Four draws. The first one after the whole world with smoke and water, the others after the first person weapon, before exposure, bloom, polish and the HUD:
//   0. OpenBF2TaaKeepDepth  size of the scene, R32F: the depth of the world, because the weapon clears the depth buffer
//   1. OpenBF2TaaMotion   one pixel for each 8 x 8 pixels of the scene, A16B16G16R16F: how far things moved by themselves since the last frame
//   2. OpenBF2TaaResolve  size of the finished picture, A16B16G16R16F: old picture and new picture together. This is also the old picture of the next frame
//   3. OpenBF2TaaApply    puts it into the scene and gives back the sharpness that the mixing took
// The game does not tell how soldiers, vehicles and leaves in the wind moved. The first draw finds it from the pictures: where the old picture does not fit, it looks for the place
// where it does, as a video encoder does. Our own vehicle, which goes with the camera, is one of the places that it tries first. The weapon in our hands goes with the camera too. What still does not fit is limited to the colours
// round the pixel, and there the new picture gets more weight. A soldier must never leave a trail.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0  the scene depth (INTZ, not linear): after draw 0 only the weapon is in it     TEXLAYER4  the result of draw 0
//   TEXLAYER1  scene copy     TEXLAYER2  the old picture, or the new one in the last draw
//   TEXLAYER3  the result of draw 1
//   TAAX, TAAY, TAAZ  place on the old screen: with s = (x, y, 1), x and y from -1 to 1, and z the distance along the view, the old place is (X, Y) / Z,
//                     each = dot(row.xyz, s) * z + row.w. The w part is the step that the camera made
//   TAAVIEW    projection m22 and m32 (view z = m32 / (depth - m22)), zw = shift of this frame in pixels, right and down
//   TAASIZE    1/width, 1/height, width, height of the scene
//   TAAOUT     the same for the finished picture. It is larger than the scene when the world is drawn smaller (openbf2.gfx.enhanced.temporalScale): then each frame brings samples at other places,
//              and after some frames the finished picture has more detail than any single frame. HUD and text are drawn later, in full size
//   TAAUSE     x = 1 when the old picture can be used
//   TAATILES   1/width, 1/height, width, height of draw 1
//   HAZEFOG, HAZEFOGCOLOR  FogRange and FogColor of the engine (calcFog in RaCommon.fx)
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 TaaX        : TAAX;
float4 TaaY        : TAAY;
float4 TaaZ        : TAAZ;
float4 TaaView     : TAAVIEW;
float4 TaaSize     : TAASIZE;
float4 TaaOutGiven : TAAOUT;
float4 TaaUse      : TAAUSE;
float4 TaaTiles    : TAATILES;
float4 TaaFog      : HAZEFOG;
float4 TaaFogColor : HAZEFOGCOLOR;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture OldTex   : TEXLAYER2;
texture MotionTex : TEXLAYER3;
texture WorldTex : TEXLAYER4;
#define TaaOut (TaaOutGiven.z > 0.5 ? TaaOutGiven : TaaSize)      // a renderer from before temporalScale does not send TAAOUT: its scene has the size of the finished picture
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler WorldSampler = sampler_state { Texture = (WorldTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler OldSampler   = sampler_state { Texture = (OldTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

sampler SoftSampler  = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler MotionSampler = sampler_state { Texture = (MotionTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT taaVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

// The mixing works in brightness and two colour differences. Very bright values are pressed together first, else one bright pixel flickers through all frames.
float3 toMix(float3 c)
{
	c = min(max(c, 0.0), 1000.0);            // a float scene can hold an invalid number or one without end: max gives 0 for the first, min stops the second
	c /= 1.0 + max(c.r, max(c.g, c.b));
	return float3(dot(c, float3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), 0.5 * c.g - 0.25 * (c.r + c.b));
}
float3 fromMix(float3 m)
{
	float a = m.x - m.z;
	float3 c = max(float3(a + m.y, m.x + m.z, a - m.y), 0.0);
	return c / max(1.0 - max(c.r, max(c.g, c.b)), 0.004);
}

float brightness(float3 c) { return toMix(c).x; }

// Depth of the world, or -1 where the weapon is. The weapon has other values than the world in the depth buffer; where it is not, that holds 1 (cleared) or still the world.
float rawDepth(float2 uv)
{
	float world = tex2Dlod(WorldSampler, float4(uv, 0, 0)).r, last = tex2Dlod(DepthSampler, float4(uv, 0, 0)).r;
	return last < 1.0 && last != world ? -1.0 : world;
}

// Where a thing that stands still was on the old screen: the step from its place now, in parts of the screen. False (y of the place = 10) when it was behind the camera.
float2 stepOfStill(float2 pixel, float raw)
{
	if (raw < 0.0) return float2(0.0, 0.0);                                                // the weapon
	float z = TaaView.y / (raw - TaaView.x);
	float2 fogVals = z * TaaFog.xy + TaaFog.zw;
	float clear = saturate(max(fogVals.y, TaaFogColor.w) - fogVals.x * fogVals.x * fogVals.x);      // calcFog: 1 = no fog
	float close = saturate(clear * 8.0);                                                   // the sky goes with the camera. It lies behind the fog of the map, so what is hidden by fog turns with the view but does not come nearer
	float2 uv = (pixel + 0.5) * TaaSize.xy;
	float3 s = float3(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0);
	float3 old = float3(dot(TaaX.xyz, s), dot(TaaY.xyz, s), dot(TaaZ.xyz, s)) * z + float3(TaaX.w, TaaY.w, TaaZ.w) * close;
	if (old.z < 0.05) return float2(0.0, 10.0);
	return float2(old.x / old.z * 0.5 + 0.5, 0.5 - old.y / old.z * 0.5) - uv;
}

// The old picture between its pixels, with a filter that keeps it sharp (Catmull-Rom, five fetches).
float3 oldPicture(float2 uv)
{
	float2 at = uv * TaaOut.zw, middle = floor(at - 0.5) + 0.5, f = at - middle;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2;
	float2 p0 = (middle - 1.0) * TaaOut.xy, p12 = (middle + w2 / w12) * TaaOut.xy, p3 = (middle + 2.0) * TaaOut.xy;
	float up = w12.x * w0.y, left = w0.x * w12.y, centre = w12.x * w12.y, right = w3.x * w12.y, down = w12.x * w3.y;
	float3 sum = tex2Dlod(OldSampler, float4(p12.x, p0.y, 0, 0)).rgb * up + tex2Dlod(OldSampler, float4(p0.x, p12.y, 0, 0)).rgb * left
	           + tex2Dlod(OldSampler, float4(p12.x, p12.y, 0, 0)).rgb * centre + tex2Dlod(OldSampler, float4(p3.x, p12.y, 0, 0)).rgb * right
	           + tex2Dlod(OldSampler, float4(p12.x, p3.y, 0, 0)).rgb * down;
	return max(sum / (up + left + centre + right + down), 0.0);
}

float4 keepPS(VS_OUT i) : COLOR { return tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r; }

// How badly the old picture fits the new one round a tile when the things there moved by `stride` pixels: mean difference in brightness of 16 places.
float misfit(float now[16], float2 at[16], float2 stride)
{
	float sum = 0.0;
	for (int k = 0; k < 16; ++k) sum += abs(brightness(tex2Dlod(OldSampler, float4(at[k] + stride * TaaSize.xy, 0, 0)).rgb) - now[k]);
	return sum / 16.0;
}
// The same for a place of the search, with its price for the distance. It ends as soon as the place cannot be better than `least` any more: the sum only grows, so the answer of the search stays the same.
float misfitBelow(float now[16], float2 at[16], float2 stride, float price, float least)
{
	float sum = 0.0;
	[loop] for (int row = 0; row < 4; ++row)
	{
		[unroll] for (int k = 0; k < 4; ++k) sum += abs(brightness(tex2Dlod(OldSampler, float4(at[row * 4 + k] + stride * TaaSize.xy, 0, 0)).rgb) - now[row * 4 + k]);
		if (sum / 16.0 + price >= least) break;
	}
	return sum / 16.0 + price;
}

// rg = own movement in pixels, on top of that of a still thing. b = misfit without it, a = misfit with it
float4 motionPS(VS_OUT i) : COLOR
{
	if (TaaUse.x < 0.5) return 0.0;
	float2 corner = floor(i.Tex * TaaTiles.zw) * 8.0 - 4.0;                                // 16 x 16 pixels round the 8 x 8 of the tile
	float2 last = TaaSize.zw - 2.0;
	float now[16];
	float2 at[16];
	float2 still = 0.0;
	float limit = OBF2_TAA_MOVED;
	for (int k = 0; k < 16; ++k)
	{
		float2 cell = float2(k % 4, k / 4);
		float2 q = clamp(corner + cell * 4.0 + 0.5 + frac(cell.yx * 0.5) * 2.0, 1.0, last);    // every second row and column lies one pixel further
		q = floor(q);
		float2 uv = (q + 0.5) * TaaSize.xy;
		now[k] = brightness(tex2Dlod(SoftSampler, float4(uv + TaaView.zw * TaaSize.xy, 0, 0)).rgb);      // the picture without its shift
		float raw = rawDepth(uv);
		if (raw < 0.0) limit = 0.3 * OBF2_TAA_MOVED;                                       // the weapon is near and always sways a little
		float2 stride = stepOfStill(q, raw);
		at[k] = uv + stride;
		still += stride / 16.0;
	}
	float none = misfit(now, at, float2(0.0, 0.0));
	if (none < limit) return float4(0.0, 0.0, none, none);                                  // almost the whole picture ends here
	float2 best = 0.0, middle = 0.0;
	float least = none;
	float2 with = -still * TaaSize.zw;                                                     // goes with the camera: our own vehicle
	float try0 = misfitBelow(now, at, with, 0.0, least);
	if (try0 < least) { least = try0; best = with; }
	middle = best;
	for (float size = 4.0; size > 0.4; size *= 0.5)                                        // steps of 4, 2, 1 and a half pixel round the best place so far
	{
		float reach = size > 3.0 ? 2.0 : 1.0;
		for (float y = -reach; y <= reach; y += 1.0)
		{
			for (float x = -reach; x <= reach; x += 1.0)
			{
				float2 stride = middle + float2(x, y) * size;
				float bad = misfitBelow(now, at, stride, 0.0004 * length(stride), least);
				if (bad < least) { least = bad; best = stride; }
			}
		}
		middle = best;
	}
	return least < none * OBF2_TAA_SURE ? float4(best, none, least) : float4(0.0, 0.0, none, none);
}

float4 resolvePS(VS_OUT i) : COLOR
{
	float2 middleUv = (floor(i.Tex * TaaOut.zw) + 0.5) * TaaOut.xy;
	float2 centre = middleUv * TaaSize.zw, pixel = floor(centre);                          // this place and its pixel in the scene
	float2 stretch = TaaOut.zw * TaaSize.xy;                                               // pixels of the finished picture in one pixel of the scene
	float2 last = TaaSize.zw - 2.0;                                                        // the shift can leave the outermost row and column undrawn: they take their neighbour
	float3 sum = 0.0, square = 0.0, low = 10.0, high = -10.0, fresh = 0.0;
	float weights = 0.0, nearest = 2.0;
	float2 place = pixel;
	for (int y = -1; y <= 1; ++y)
	{
		for (int x = -1; x <= 1; ++x)
		{
			float2 q = clamp(pixel + float2(x, y), 1.0, last);
			float4 uv = float4((q + 0.5) * TaaSize.xy, 0, 0);
			float3 c = toMix(tex2Dlod(SceneSampler, uv).rgb);
			sum += c;
			square += c * c;
			low = min(low, c);
			high = max(high, c);
			// Pixel q shows the point q - shift of the picture without shift. The nearer to the middle of our pixel, the more it counts.
			float2 d = (q + 0.5 - TaaView.zw - centre) * stretch;
			float w = exp(-OBF2_TAA_FILTER * dot(d, d));
			fresh += c * w;
			weights += w;
			float raw = rawDepth(uv.xy);
			if (raw < nearest) { nearest = raw; place = q; }                               // an edge moves with the thing in front
		}
	}
	fresh /= max(weights, 1e-6);
	// A smaller scene does not have a sample in every pixel of the finished picture in every frame. Then the new picture counts less there, and the old one keeps its detail.
	float sampled = stretch.x > 1.01 ? saturate(weights * OBF2_TAA_SAMPLED) : 1.0;
	float2 from = middleUv + stepOfStill(place, nearest);

	// Did something here move by itself? Then one of the four tiles round this pixel knows how far. The one that fits best at this pixel is taken.
	float2 own = 0.0;
	float2 corner = floor(centre / 8.0 - 0.5);
	float4 tile[4];
	float moved = 0.0;
	for (int k = 0; k < 4; ++k)
	{
		tile[k] = tex2Dlod(MotionSampler, float4((corner + float2(k % 2, k / 2) + 0.5) * TaaTiles.xy, 0, 0));
		moved += abs(tile[k].x) + abs(tile[k].y);
	}
	if (moved > 0.0 && TaaUse.x > 0.5)
	{
		float now[5];
		float2 arm[5];
		for (int m = 0; m < 5; ++m)
		{
			arm[m] = float2(m == 1 ? 1.0 : m == 2 ? -1.0 : 0.0, m == 3 ? 1.0 : m == 4 ? -1.0 : 0.0) * TaaSize.xy;
			now[m] = brightness(tex2Dlod(SoftSampler, float4(middleUv + arm[m] + TaaView.zw * TaaSize.xy, 0, 0)).rgb);
		}
		float least = 0.0;
		for (int n = 0; n < 5; ++n) least += abs(brightness(tex2Dlod(OldSampler, float4(from + arm[n], 0, 0)).rgb) - now[n]);
		least = least * 0.8 - 0.01;                                                        // a still thing is more likely
		for (int t = 0; t < 4; ++t)
		{
			if (abs(tile[t].x) + abs(tile[t].y) > 0.0)
			{
				float bad = 0.0;
				for (int p = 0; p < 5; ++p) bad += abs(brightness(tex2Dlod(OldSampler, float4(from + tile[t].xy * TaaSize.xy + arm[p], 0, 0)).rgb) - now[p]);
				if (bad < least) { least = bad; own = tile[t].xy; }
			}
		}
	}
	from += own * TaaSize.xy;
	if (TaaUse.x < 0.5 || min(from.x, from.y) < 0.0 || max(from.x, from.y) > 1.0) return float4(fromMix(fresh), 0.0);

	float3 mean = sum / 9.0, spread = sqrt(max(square / 9.0 - mean * mean, 0.0)) * OBF2_TAA_SPREAD + 0.0005;
	// Alpha of the old picture = how much the brightness of this place usually differs between frames. A wire or a joint in a wall that only some frames hit may differ that much, so it is not
	// taken for something wrong. Where a thing went away, the old place did not flicker, and the limit stays narrow. Only for a smaller scene: a full-size one hits everything in each frame.
	float usual = tex2Dlod(OldSampler, float4(from, 0, 0)).a;
	float3 extra = usual * OBF2_TAA_USUAL * saturate(stretch.x * 2.0 - 2.0) * float3(1.0, 0.5, 0.5);
	float3 most = min(mean + spread, high) + extra, least3 = max(mean - spread, low) - extra;
	float3 middle = 0.5 * (most + least3), room = max(0.5 * (most - least3), 0.0005);
	float3 before = toMix(oldPicture(from));
	float3 off = (before - middle) / room;
	float outside = max(abs(off.x), max(abs(off.y), abs(off.z)));
	float3 kept = outside > 1.0 ? middle + (before - middle) / outside : before;
	// How much of the old picture had to go, in brightness that one can see. Much = something moved here, or the light changed: then take more of the new picture.
	float wrong = saturate((abs(before.x - kept.x) - 0.01) / OBF2_TAA_WRONG);
	float speed = saturate(length((from - middleUv) * TaaOut.zw) * 0.25);
	float fraction = lerp(lerp(OBF2_TAA_NEW, OBF2_TAA_NEW_MOVING, speed) * sampled, OBF2_TAA_NEW_WRONG, wrong);
	return float4(fromMix(lerp(kept, fresh, fraction)), lerp(usual, min(abs(before.x - fresh.x), 0.25), lerp(OBF2_TAA_USUAL_NEW * sampled, 0.5, wrong)));
}

// Gives edges and texture back what the mixing took. The result never leaves the range of the five pixels, so there are no dark or bright rims.
float4 applyPS(VS_OUT i) : COLOR
{
	float2 px = TaaOut.xy;
	float3 c = tex2Dlod(OldSampler, float4(i.Tex, 0, 0)).rgb;
	float3 l = tex2Dlod(OldSampler, float4(i.Tex - float2(px.x, 0), 0, 0)).rgb, r = tex2Dlod(OldSampler, float4(i.Tex + float2(px.x, 0), 0, 0)).rgb;
	float3 u = tex2Dlod(OldSampler, float4(i.Tex - float2(0, px.y), 0, 0)).rgb, d = tex2Dlod(OldSampler, float4(i.Tex + float2(0, px.y), 0, 0)).rgb;
	float3 low = min(c, min(min(l, r), min(u, d))), high = max(c, max(max(l, r), max(u, d)));
	return float4(clamp(c + (c - 0.25 * (l + r + u + d)) * OBF2_TAA_SHARPEN, low, high), 1.0);
}

technique OpenBF2TaaKeepDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaMotion
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 motionPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaResolve
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 resolvePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
technique OpenBF2TaaApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 taaVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE;
	}
}
