// bf2ce-enhanced: the glass of a red dot sight and of a scope that magnifies, on foot, while you aim (openbf2.gfx.enhanced.redDotGlass and scopeGlass, both off by default). Own code.
//
// Red dot sight. The front glass is a mirror for the red of the lamp only: it throws the dot back to the eye and lets the rest through. So the world behind it is a little darker and has less red, a very weak
// red mirror picture lies on the glass, and the bright dot has a soft glow as in every eye. The dot itself is not touched and does not move: it is where the shot goes.
// Scope. Glass costs a little light and has a weak tint. Towards the rim a lens bends red and blue differently (coloured edges) and gets soft and darker, and the rim catches some light. The middle stays as sharp
// as it is. Nothing is moved or bent: every line of the reticle points at the same place of the world as before [CHOSEN]. The lines and the black tube are not changed.
// Neither of them ever makes anything brighter or clearer than it was, apart from glow and mirror light that lie over the world, so nobody sees more with it.
//
// Nobody tells the renderer what kind of sight a weapon has, so the picture is asked: the scene before the glass of the weapon was drawn against the scene after it.
//   A small red spot near the middle that was not there before = the dot. Muzzle fire is red too, but large.   No dot, no glass: iron sights stay as they are.
//   A dark, closed, round frame = the tube of a scope.
// Draws, only while the player aims:
//   1. OpenBF2GlassKeep   full size, A16B16G16R16F, before the glass: rgb = scene, a = 1 where the solid weapon is
//   2. OpenBF2GlassEdge   64 x 1: for 64 ways from the middle, x = how far to the frame (screen heights, 0 = none), y = how bright the frame is
//   3. OpenBF2GlassClose  64 x 1: the same without narrow things before the glass, like a front post or the lines of a reticle
//   4. OpenBF2GlassFind   1 x 1: x = there is a dot (0..1), yz = its place, w = radius of a scope (0 = none)
//   5. OpenBF2GlassApply  full size
// Inputs by SEMANTIC (RendDX9/EnhancedSightGlass.inl):
//   TEXLAYER0  target of draw 1; in draw 1 the scene   TEXLAYER1  scene copy after the glass; in draw 1 the depth, which holds only the weapon   TEXLAYER2  target of draw 2, for draw 5 that of draw 3   TEXLAYER3  target of draw 4, of the frame before in draws 2 and 4
//   GLASSVIEW   x = 1: the weapon shows a flat picture of its sight (zoomLod), 0 = its model   y = strength of the red dot glass   z = strength of the scope glass, 0 when the view is not narrow   w = part of the new value that draw 4 takes
//   GLASSSIZE   1 / width, 1 / height, width / height
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#define OBF2_GLASS_WAYS 64
#define OBF2_GLASS_SEARCH 0.12                              // screen heights round the middle in which the dot is looked for
#define OBF2_GLASS_THROUGH float3(0.84, 0.95, 0.94)       // red dot: part of the light that comes through. Real ones lose most of the deep red
#define OBF2_GLASS_MIRROR float3(0.050, 0.014, 0.018)     // ... and part that it throws back
#define OBF2_GLASS_GLOW 0.30                                // ... glow right at the dot
#define OBF2_SCOPE_THROUGH float3(0.93, 0.96, 0.89)       // scope: many lenses, each costs a little, blue most
#define OBF2_SCOPE_COLOUR 0.0022                            // ... red and blue lie so far apart at the rim, half of it, in screen heights
#define OBF2_SCOPE_SOFT 0.0024                              // ... radius of the soft picture at the rim
#define OBF2_SCOPE_DARK 0.40                                // ... light that is lost at the rim

float4 GlassView : GLASSVIEW;
float4 GlassSize : GLASSSIZE;
texture BeforeTex : TEXLAYER0;
texture AfterTex : TEXLAYER1;
texture EdgeTex : TEXLAYER2;
texture FoundTex : TEXLAYER3;
sampler BeforeSampler = sampler_state { Texture = (BeforeTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler AfterSampler  = sampler_state { Texture = (AfterTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler EdgeSampler   = sampler_state { Texture = (EdgeTex);   MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Wrap;  AddressV = Clamp; };
sampler FoundSampler  = sampler_state { Texture = (FoundTex);  MinFilter = Point;  MagFilter = Point;  MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT glassVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 before(float2 uv) { return tex2Dlod(BeforeSampler, float4(uv, 0, 0)); }
float3 after(float2 uv) { return tex2Dlod(AfterSampler, float4(uv, 0, 0)).rgb; }
float most(float3 c) { return max(c.r, max(c.g, c.b)); }
float red(float3 c) { return c.r - max(c.g, c.b); }
float2 place(float2 from, float2 way) { return from + way / float2(GlassSize.z, 1.0); }                    // way in screen heights

float gained(float3 now, float3 old) { return now.r > 0.35 ? saturate((red(now) - max(red(old), 0.0) - 0.15) * 4.0) : 0.0; }      // 1 = the red of a dot
// 1 = the weapon stands before the world here. In a flat picture that is what hides the world: a light tint does not count.
float covered(float4 old, float3 now)
{
	if (GlassView.x < 0.5) return old.a;
	float3 change = abs(now - old.rgb);
	return max(old.a, saturate((most(change) / max(most(old.rgb), 0.15) - 0.35) * 5.0) * (1.0 - gained(now, old.rgb)));
}

float4 keepPS(VS_OUT i) : COLOR { return float4(before(i.Tex).rgb, after(i.Tex).r < 1.0 ? 1.0 : 0.0); }

float4 edgePS(VS_OUT i) : COLOR
{
	float turn = (floor(i.Tex.x * OBF2_GLASS_WAYS) + 0.5) * (6.2831853 / OBF2_GLASS_WAYS);
	float4 found = tex2Dlod(FoundSampler, float4(0.5, 0.5, 0, 0));
	float2 way = float2(cos(turn), sin(turn)), middle = found.x > 0.5 ? found.yz : float2(0.5, 0.5);
	int run = 0;
	float4 answer = float4(0.0, 1.0, 0.0, 1.0);
	[loop] for (int k = 0; k < 150; ++k)
	{
		float r = 0.03 + float(k) * 0.004;
		float2 uv = place(middle, way * r);
		if (min(uv.x, uv.y) < 0.0 || max(uv.x, uv.y) > 1.0) break;
		run = covered(before(uv), after(uv)) > 0.5 ? run + 1 : 0;
		if (run >= 5) { answer = float4(r - 0.016, most(after(uv)), 0.0, 1.0); break; }          // a line of a reticle is thinner than that
	}
	return answer;
}

float edgeAt(int n) { return tex2Dlod(EdgeSampler, float4((float(n) + 0.5) / OBF2_GLASS_WAYS, 0.5, 0, 0)).r; }
float4 closePS(VS_OUT i) : COLOR
{
	int own = int(i.Tex.x * OBF2_GLASS_WAYS);
	float least = 1.0;
	for (int j = -5; j <= 5; ++j)
	{
		float far = 0.0;
		for (int k = -5; k <= 5; ++k) far = max(far, edgeAt(own + j + k));
		least = min(least, far);
	}
	return float4(least, 0.0, 0.0, 1.0);
}

float4 findPS(VS_OUT i) : COLOR
{
	float4 old = tex2Dlod(FoundSampler, float4(0.5, 0.5, 0, 0));
	if (GlassView.w >= 1.0) old = float4(0.0, 0.5, 0.5, 0.0);                             // the player has just begun to aim
	const int rows = 60;
	float3 sum = float3(0.0, 0.0, 0.0);
	float many = 0.0;
	[loop] for (int k = 0; k < rows * rows; ++k)
	{
		float2 way = (float2(float(k % rows), float(k / rows)) + 0.5) / float(rows) * 2.0 - 1.0, uv = place(float2(0.5, 0.5), way * OBF2_GLASS_SEARCH);
		float g = gained(after(uv), before(uv).rgb);
		sum += float3(uv, 1.0) * g;
		many += g > 0.3 ? 1.0 : 0.0;
	}
	float3 spot = old.xyz;
	if (many > 200.0) { }                                                                  // large: muzzle fire. What was known stays
	else if (sum.z > 0.3)
	{
		float2 middle = sum.xy / sum.z;
		float3 fine = float3(0.0, 0.0, 0.0);
		[loop] for (int m = 0; m < 33 * 33; ++m)                                            // once more, pixel by pixel: the glow must not jump
		{
			float2 uv = middle + float2(float(m % 33) - 16.0, float(m / 33) - 16.0) * GlassSize.xy;
			fine += float3(uv, 1.0) * gained(after(uv), before(uv).rgb);
		}
		spot = float3(lerp(old.x, 1.0, GlassView.w), many < 12.0 && fine.z > 0.3 ? fine.xy / fine.z : middle);
	}
	else spot.x = lerp(old.x, 0.0, GlassView.w);

	float radius = old.w;
	[branch] if (GlassView.z > 0.0)
	{
		float far = 0.0;
		for (int n = 0; n < OBF2_GLASS_WAYS; ++n) far = max(far, edgeAt(n));
		float3 ring = float3(0.0, 0.0, 0.0);                                              // radius, brightness of the frame, how many
		for (int o = 0; o < OBF2_GLASS_WAYS; ++o)
		{
			float2 e = tex2Dlod(EdgeSampler, float4((float(o) + 0.5) / OBF2_GLASS_WAYS, 0.5, 0, 0)).rg;
			if (e.x > 0.93 * far) ring += float3(e, 1.0);
		}
		// Thick lines of a reticle hide some ways and the edge of the screen others. In a dark place nothing is found, then the last answer stays.
		if (far > 0.2 && ring.z > 0.45 * OBF2_GLASS_WAYS && ring.y < 0.12 * ring.z) radius = old.w > 0.0 ? lerp(old.w, ring.x / ring.z, GlassView.w) : ring.x / ring.z;
	}
	return float4(spot, radius);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 uv = i.Tex;
	float4 found = tex2Dlod(FoundSampler, float4(0.5, 0.5, 0, 0)), scene = tex2Dlod(AfterSampler, float4(uv, 0, 0));
	float scope = found.w > 0.0 ? saturate(GlassView.z) * (1.0 - found.x) : 0.0;              // a round tube with a red dot is no scope
	[branch] if (scope > 0.0)
	{
		float2 way = (uv - 0.5) * float2(GlassSize.z, 1.0);
		float r = length(way) / found.w;
		[branch] if (r < 1.03)
		{
			float4 old = before(uv);
			float2 out2 = way / max(length(way), 1e-4), split = out2 * (OBF2_SCOPE_COLOUR * r * r * r);
			float soft = OBF2_SCOPE_SOFT * smoothstep(0.65, 1.0, r);
			float3 lens = float3(0.0, 0.0, 0.0);
			for (int k = 0; k < 8; ++k)
			{
				float turn = float(k) * 2.39996323;
				float2 at = float2(cos(turn), sin(turn)) * (soft * sqrt((float(k) + 0.5) / 8.0));
				lens += float3(before(place(uv, at + split)).r, before(place(uv, at)).g, before(place(uv, at - split)).b);
			}
			lens *= 0.125;
			const float3 through = OBF2_SCOPE_THROUGH;
			float edge = saturate((r - 0.72) / 0.28);
			lens *= through * (1.0 - OBF2_SCOPE_DARK * edge * edge);
			// the ground rim of the last lens catches light from above
			float rim = smoothstep(0.955, 0.98, r) * (1.0 - smoothstep(0.98, 1.0, r)) * saturate(0.35 - 0.65 * out2.y);
			lens += rim * 0.10 * before(float2(0.5, 0.15)).rgb;
			scene.rgb = max(scene.rgb + (lens - old.rgb) * ((1.0 - covered(old, scene.rgb)) * scope), 0.0);
		}
	}
	[branch] if (GlassView.y > 0.0 && found.x > 0.01)
	{
		float2 way = (uv - found.yz) * float2(GlassSize.z, 1.0);
		float far = length(way), frame = tex2Dlod(EdgeSampler, float4(atan2(way.y, way.x) / 6.2831853 + 1.0, 0.5, 0, 0)).r;
		[branch] if (far < frame)
		{
			float4 old = before(uv);
			float r = far / frame, dot1 = gained(scene.rgb, old.rgb);
			float amount = found.x * GlassView.y * (1.0 - covered(old, scene.rgb)) * (1.0 - smoothstep(0.985, 1.0, r));
			const float3 through = OBF2_GLASS_THROUGH, back = OBF2_GLASS_MIRROR;
			// What lies behind the shooter is not in the picture. The world before them, turned round and very soft, stands for it [CHOSEN].
			float3 behind = float3(0.0, 0.0, 0.0);
			for (int k = 0; k < 8; ++k)
			{
				float turn = float(k) * 2.39996323;
				behind += before(place(float2(0.5, 0.42), way * float2(-1.4, 0.9) + float2(cos(turn), sin(turn)) * (0.10 * sqrt((float(k) + 0.5) / 8.0)))).rgb;
			}
			behind *= 0.125;
			float3 seen = scene.rgb * through * (1.0 - 0.12 * smoothstep(0.75, 1.0, r)) + behind * back * (1.0 + 1.5 * smoothstep(0.6, 1.0, r));
			scene.rgb = lerp(scene.rgb, seen, amount * (1.0 - dot1));
			float glow = OBF2_GLASS_GLOW * (0.7 * exp(-far * far / (2.0 * 0.0050 * 0.0050)) + 0.3 / (1.0 + far * far / (0.010 * 0.010))) * amount * (1.0 - r);
			scene.rgb += float3(1.0, 0.10, 0.05) * glow * saturate(1.0 - scene.rgb);
		}
	}
	return scene;
}

technique OpenBF2GlassKeep
{
	pass P0
	{
		VertexShader = compile vs_2_0 glassVS();
		PixelShader  = compile ps_3_0 keepPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlassEdge
{
	pass P0
	{
		VertexShader = compile vs_2_0 glassVS();
		PixelShader  = compile ps_3_0 edgePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlassClose
{
	pass P0
	{
		VertexShader = compile vs_2_0 glassVS();
		PixelShader  = compile ps_3_0 closePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlassFind
{
	pass P0
	{
		VertexShader = compile vs_2_0 glassVS();
		PixelShader  = compile ps_3_0 findPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2GlassApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 glassVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
