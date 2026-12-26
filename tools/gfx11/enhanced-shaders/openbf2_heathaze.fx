// OpenBF2: hot air bends the light (openbf2.gfx.enhanced.heatHaze, off by default). Own code, common technique: the picture is read a little beside the pixel.
//
// Each source is a piece of a cone in the picture (Geom/HeatHazeSources.cpp): fires, explosions, hot barrels, the exhaust of engines. The waves run along it, away from the heat.
// The picture is moved by OBF2_HAZE_MOST at most, and by a tenth of the width of the source, so nothing far away is hidden or shown.
// Nothing moves within OBF2_HAZE_MIDDLE of the middle of the screen: hot air never disturbs the aim.
//
// OpenBF2HeatHazeDepth: before the first person weapon, with the depth of the scene (tier 2020 and up, no MSAA). Things in front of the hot air hide it and are not bent into it.
// OpenBF2HeatHaze: after everything, without depth.
// Constants by SEMANTIC (enhancedHeatHazeValues and enhancedDrawHeatHaze in RendDX9/EnhancedDepthEffects.cpp): TEXLAYER0 = the picture, TEXLAYER1 = depth of the scene (INTZ)
#define OBF2_HAZE_COUNT 8
#define OBF2_HAZE_MOST 0.0028          // heights of the picture: 3 pixels at 1080 lines, 4 at 1440, times heatHazeStrength
#define OBF2_HAZE_MIDDLE 0.06          // heights of the picture round the middle that stay still; the haze is full from 0.10 on

float4 HazeFrom[OBF2_HAZE_COUNT] : HAZEFROM;     // place in the picture (0..1), radius in heights of the picture, distance along the view (below 0 = always in front)
float4 HazeTo[OBF2_HAZE_COUNT] : HAZETO;
float4 HazePower[OBF2_HAZE_COUNT] : HAZEPOWER;   // x = strength 0..1 (0 = not used), y = start of the waves
float4 HazeParams : HAZEPARAMS;                  // x = seconds, y = switch heatHazeStrength (0 = an older program: 1), w = width / height
float4 HazeView : HAZEVIEW;                      // projection m22, m32 (view z = m32 / (depth - m22)), tangent of half the field of view up
texture SceneCopy : TEXLAYER0;
texture DepthTex : TEXLAYER1;
sampler SceneCopySampler = sampler_state { Texture = (SceneCopy); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT hazeVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float hazeDistance(float2 uv) { return HazeView.y / (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - HazeView.x); }

// How far the picture moves here, in heights of the picture. behind = distance of what the pixel shows. nearest = distance of the nearest hot air that moves it.
float2 hazeMove(float2 uv, float behind, out float nearest)
{
	float2 wide = float2(HazeParams.w, 1.0), move = 0.0;
	float strong = HazeParams.y > 0.0 ? HazeParams.y : 1.0;
	nearest = 1e9;
	for (int k = 0; k < OBF2_HAZE_COUNT; ++k)
	{
		float4 a = HazeFrom[k], b = HazeTo[k];
		float2 here = (uv - a.xy) * wide, along = (b.xy - a.xy) * wide;
		float len2 = dot(along, along), part = saturate(dot(here, along) / max(len2, 1e-9));
		float radius = max(lerp(a.z, b.z, part), 1e-5);
		float2 off = here - along * part;
		float edge = saturate(1.0 - dot(off, off) / (radius * radius));
		float much = edge * edge * HazePower[k].x * (1.0 - 0.7 * part);                    // the air cools on its way
		if (much <= 0.0) continue;
		float far = lerp(a.w, b.w, part);
		if (far > 0.0)
			much *= saturate((behind - far) / max(1.2 * radius * far * HazeView.z, 0.05) + 0.5);      // solid things in front of the hot air, and softly those inside it
		// The waves lie across the stream and run along it. A source without a direction streams up.
		float2 way = len2 > 1e-7 ? along / sqrt(max(len2, 1e-9)) : float2(0.0, -1.0);
		float2 p = float2(dot(here, float2(-way.y, way.x)), dot(here, way)) / max(max(a.z, b.z), 0.004) * float2(3.1, 5.3);
		float t = HazeParams.x * 9.0 + HazePower[k].y;
		float2 wave = float2(sin(p.x * 1.3 + p.y - t) + 0.5 * sin(p.y * 2.1 - p.x * 0.8 - t * 1.67 + 1.7),
		                     sin(p.y * 1.1 - p.x * 0.7 - t * 0.78 + 2.6) + 0.5 * sin(p.x * 2.3 + p.y * 1.4 - t * 1.33)) * 0.6667;
		move += wave * much * min(OBF2_HAZE_MOST, 0.1 * radius) * strong;
		nearest = min(nearest, max(far, 0.0));
	}
	float size = length(move);
	move *= min(1.0, OBF2_HAZE_MOST * strong / max(size, 1e-6));
	return move * smoothstep(OBF2_HAZE_MIDDLE, 0.10, length((uv - 0.5) * wide)) / wide;
}

float4 hazePS(VS_OUT i) : COLOR
{
	float nearest;
	return tex2Dlod(SceneCopySampler, float4(i.Tex + hazeMove(i.Tex, 1e9, nearest), 0, 0));
}

float4 hazeDepthPS(VS_OUT i) : COLOR
{
	float nearest;
	float2 from = i.Tex + hazeMove(i.Tex, hazeDistance(i.Tex), nearest);
	if (hazeDistance(from) < nearest) from = i.Tex;                                         // a wall in front must not smear into the air behind it
	return tex2Dlod(SceneCopySampler, float4(from, 0, 0));
}

technique OpenBF2HeatHaze
{
	pass P0
	{
		VertexShader = compile vs_2_0 hazeVS();
		PixelShader  = compile ps_3_0 hazePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2HeatHazeDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 hazeVS();
		PixelShader  = compile ps_3_0 hazeDepthPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
