// OpenBF2: the shock wave of an explosion bends the light (openbf2.gfx.enhanced.shockwave, off by default). Own code after text book optics, nothing copied.
//
// The wave is a ball of dense air in the world (Geom/HeatHazeSources.cpp): dense behind the front, thinner farther in. A ray that goes through it is turned by
//   bend = 2 b * integral of (dn/dr) / sqrt(r^2 - b^2) dr,  b = nearest distance of the ray to the centre.
// With a density that falls evenly from the front to nothing over the thickness H, that has the closed form below. So the edge of the ball shows most, as on film of real explosions.
// Half of the bend happens where the ray goes in, half where it comes out. What lies before one of them is not moved by it, so walls and soldiers hide the wave.
// The ground close to a blast also throws up dust for a second, where it is flat, dry and bare. It lies on the ground only: soldiers and vehicles stay as clear as before.
//
// OpenBF2ShockwaveDepth: before the first person weapon, with the depth of the scene. OpenBF2Shockwave: after everything, without depth (MSAA) and without dust.
// Constants by SEMANTIC (enhancedShockValues in RendDX9/EnhancedDepthEffects.cpp): TEXLAYER0 = the picture, TEXLAYER1 = depth of the scene (INTZ)
#define OBF2_SHOCK_COUNT 4
#define OBF2_SHOCK_MOST 0.0065         // heights of the picture: 7 pixels at 1080 lines, 9 at 1440, times shockwaveStrength and shockClear
#define OBF2_SHOCK_DUST 0.6            // most that the dust covers

float4 ShockBall[OBF2_SHOCK_COUNT] : SHOCKBALL;   // centre as the camera sees it (metres), radius
float4 ShockWave[OBF2_SHOCK_COUNT] : SHOCKWAVE;   // strength (0 = not used), thickness, width of the front, cube root of the charge (0 or less = no dust)
float4 ShockRight : SHOCKRIGHT;                   // x axis of the world as the camera sees it
float4 ShockUp : SHOCKUP;                         // y axis of the world
float4 ShockView : SHOCKVIEW;                     // projection m22, m32 (view z = m32 / (depth - m22)), tangents of half the field of view (right, up)
float4 ShockSize : SHOCKSIZE;                     // 1 / width, 1 / height of the picture, z = switch shockwaveStrength (0 = an older program: 1)
texture SceneCopy : TEXLAYER0;
texture DepthTex : TEXLAYER1;
sampler SceneCopySampler = sampler_state { Texture = (SceneCopy); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT shockVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float shockDistance(float2 uv) { return ShockView.y / (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - ShockView.x); }
float3 shockRay(float2 uv) { return float3((uv.x * 2.0 - 1.0) * ShockView.z, (1.0 - uv.y * 2.0) * ShockView.w, 1.0); }
float shockAcosh(float x) { x = max(x, 1.0); return log(x + sqrt(x * x - 1.0)); }

// A large explosion may move the picture farther: hand grenade 1, large bomb 2. The program makes it stronger by the same (clearness in Geom/HeatHazeSources.cpp). 0 = an older program: 1
float shockClear(float size) { return size == 0.0 ? 1.0 : clamp(pow(abs(size), 0.6), 0.75, 2.0); }

// How far the picture moves here (texture coordinates). behind = metres to what the pixel shows, nearest = view z of the nearest front that moves it.
float2 shockMove(float2 uv, float behind, out float nearest)
{
	float3 ray = shockRay(uv);
	float stretch = length(ray);
	float3 way = ray / stretch;
	float2 move = 0.0;
	float clear_ = 0.75;
	nearest = 1e9;
	for (int k = 0; k < OBF2_SHOCK_COUNT; ++k)
	{
		float3 centre = ShockBall[k].xyz;
		float R = ShockBall[k].w, H = ShockWave[k].y, soft = ShockWave[k].z;
		float middle = dot(centre, way);
		float3 off = way * middle - centre;                                             // from the centre to the nearest place of the ray
		float b = max(length(off), 0.001);
		if (ShockWave[k].x <= 0.0 || b >= R) continue;
		float reach = sqrt(R * R - b * b);
		float bend = 2.0 * b * ((shockAcosh(R / b) - shockAcosh(max(b, R - H) / b)) / H - 1.0 / sqrt(reach * reach + 2.0 * R * soft)) * ShockWave[k].x;
		bend *= smoothstep(0.0, soft, R - b);                                           // no hard line at the edge
		// A bend close to what lies behind it moves that little. 0 when the front is behind it, or behind the camera.
		float into = middle - reach, out_ = middle + reach;
		float much = 0.5 * ((into > 0.3 ? saturate(1.0 - into / behind) : 0.0) + (out_ > 0.3 ? saturate(1.0 - out_ / behind) : 0.0));
		if (much <= 0.0) continue;
		move += off.xy / b * (bend * much);                                             // the turn of the ray, radians: as good as tangents for so little
		clear_ = max(clear_, shockClear(ShockWave[k].w));
		nearest = min(nearest, max(into > 0.3 ? into : out_, 0.0) / stretch);
	}
	float2 heights = move * float2(0.5, -0.5) / ShockView.w * stretch;                      // to heights of the picture
	float most = OBF2_SHOCK_MOST * clear_ * (ShockSize.z > 0.0 ? ShockSize.z : 1.0);
	heights *= most / (most + length(heights));
	return heights * float2(ShockView.w / ShockView.z, 1.0);
}

float shockHash(float2 p) { precise float h = frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); return h; }      // precise: one number for each corner of a cell (BF2_SHADER_FASTMATH)
float shockNoise(float2 p)
{
	float2 c = floor(p), f = p - c;
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(shockHash(c), shockHash(c + float2(1, 0)), f.x), lerp(shockHash(c + float2(0, 1)), shockHash(c + float2(1, 1)), f.x), f.y);
}

float3 shockPoint(float2 uv) { return shockRay(uv) * shockDistance(uv); }

float3 shockDust(float2 uv, float3 colour)
{
	float3 here = shockPoint(uv);
	float3 forward = cross(ShockRight.xyz, ShockUp.xyz);
	float much = 0.0;
	for (int k = 0; k < OBF2_SHOCK_COUNT; ++k)
	{
		float size = ShockWave[k].w;
		float3 from = here - ShockBall[k].xyz;
		float r = length(from), lag = ShockBall[k].w - r;
		if (size <= 0.0 || lag <= 0.0) continue;
		float z = max(r / size, 0.5);
		float push = saturate((0.085 / z + 0.3 / (z * z) + 0.8 / (z * z * z)) * 3.6 - 0.10);        // pressure when the front went by here (Sadovsky): full at 0.3 bar, none at 0.03 to 0.08
		if (push <= 0.0) continue;
		float age = lag / 340.0;
		float2 plane = float2(dot(from, ShockRight.xyz), dot(from, forward));
		float2 drift = plane / max(r, 0.5) * (1.5 * (1.0 - exp(-age * 3.0)));                       // the dust slides outward a little, then stands
		float cloud = 0.6 * shockNoise((plane - drift) * 0.9 + k * 17.0) + 0.4 * shockNoise((plane - drift) * 2.7 + 5.0);
		much = max(much, push * (1.0 - exp(-age * 14.0)) * saturate((1.35 - age) / 1.1) * saturate(cloud * 2.4 - 0.45));
	}
	if (much <= 0.01) return colour;
	// Flat ground? The nearer of the two neighbours on each side, so that the edge of a thing in front does not count.
	float2 px = ShockSize.xy;
	float3 a = shockPoint(uv + float2(px.x, 0)) - here, b = here - shockPoint(uv - float2(px.x, 0));
	float3 c = shockPoint(uv + float2(0, px.y)) - here, d = here - shockPoint(uv - float2(0, px.y));
	float3 normal = cross(dot(a, a) < dot(b, b) ? a : b, dot(c, c) < dot(d, d) ? c : d);
	float level = abs(dot(normal, ShockUp.xyz)) / max(length(normal), 1e-9);
	much *= smoothstep(0.80, 0.93, level);
	if (much <= 0.01) return colour;
	// Colour of the ground round this place. Green (plants) and blue (water) give no dust.
	float2 wide = float2(max(ShockSize.x * 5.0, 0.0015), max(ShockSize.y * 5.0, 0.0025));
	float3 mean = colour;
	mean += tex2Dlod(SceneCopySampler, float4(uv + float2(wide.x, wide.y * 0.4), 0, 0)).rgb;
	mean += tex2Dlod(SceneCopySampler, float4(uv + float2(-wide.x, -wide.y * 0.4), 0, 0)).rgb;
	mean += tex2Dlod(SceneCopySampler, float4(uv + float2(wide.x * 0.4, -wide.y), 0, 0)).rgb;
	mean += tex2Dlod(SceneCopySampler, float4(uv + float2(-wide.x * 0.4, wide.y), 0, 0)).rgb;
	mean *= 0.2;
	float most = max(max(mean.r, mean.g), max(mean.b, 1e-4));
	much *= saturate(1.0 - 9.0 * max(mean.g - mean.r, 0.0) / most) * saturate(1.0 - 6.0 * max(mean.b - mean.r, 0.0) / most);
	// Seen low along the ground the eye looks through more of it.
	float down = abs(dot(here, ShockUp.xyz)) / max(length(here), 1e-3);
	float cover = OBF2_SHOCK_DUST * (1.0 - exp(-much * 0.45 / max(down, 0.08)));
	float3 dust = lerp(mean, dot(mean, float3(0.3, 0.59, 0.11)) * float3(1.08, 1.0, 0.88), 0.4) * 1.28;       // loose dust is lighter than the ground that it comes from
	return lerp(colour, dust, cover);
}

float4 shockPS(VS_OUT i) : COLOR
{
	float nearest;
	return tex2Dlod(SceneCopySampler, float4(i.Tex + shockMove(i.Tex, 1e9, nearest), 0, 0));
}

float4 shockDepthPS(VS_OUT i) : COLOR
{
	float nearest;
	float2 from = i.Tex + shockMove(i.Tex, shockDistance(i.Tex) * length(shockRay(i.Tex)), nearest);
	if (shockDistance(from) < nearest) from = i.Tex;                                        // a wall in front must not smear into the air behind it
	float4 colour = tex2Dlod(SceneCopySampler, float4(from, 0, 0));
	return float4(shockDust(from, colour.rgb), colour.a);
}

technique OpenBF2Shockwave
{
	pass P0
	{
		VertexShader = compile vs_2_0 shockVS();
		PixelShader  = compile ps_3_0 shockPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2ShockwaveDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 shockVS();
		PixelShader  = compile ps_3_0 shockDepthPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
