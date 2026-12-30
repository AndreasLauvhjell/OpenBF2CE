// OpenBF2: light that the air bends, one pass for three switches, all off by default. Own code after text book optics, nothing copied.
//
// openbf2.gfx.enhanced.bulletWake: the trail that a bullet of your own leaves in the air for a third of a second. The bullet heats the air on its way: a tube of warm air, 0.6 kelvin in the middle and 5 cm
//   in radius after a tenth of a second. From the side it bends the light by 0.000003 radians, and nobody sees that. From behind the light goes along the tube for many metres, and the bend is a hundred times
//   as large. That is why spotters see the trail best from right behind the rifle, and best in a scope. In damp air the low pressure behind the bullet also makes a thin line of fine drops. Their light depends
//   on the angle to the sun: most of it when one looks towards a low sun, some with the sun behind, nearly none at right angles, as at noon.
// openbf2.gfx.enhanced.groundHeat: the air over ground in the sun trembles. The bend follows from the way of the ray over the ground (text book: C_n^2 falls with height^(-4/3), and the air near the eye counts most).
//   It is right for a scope: about a pixel. With the bare eye a real person sees nearly nothing of it either, and here it is the same.
// openbf2.gfx.enhanced.heatMirage: hot flat ground far away, seen at less than a third of a degree, shows the sky ("water on the road"). Only ground changes, never a thing or a soldier.
//
// Before the first person weapon, with the depth of the scene. Constants by SEMANTIC (RendDX9/EnhancedAir.inl): TEXLAYER0 = the picture, TEXLAYER1 = depth of the scene (INTZ), TEXLAYER2 = map of the ground, TEXLAYER3 = which ground shows a mirage.
#define OBF2_AIR_BULLETS 6             // kWakeBullets and kWakePoints in Geom/BulletWakes.h
#define OBF2_AIR_POINTS 10
#define OBF2_AIR_WAKE_MOST 0.008       // heights of the picture: 9 pixels at 1080 lines
#define OBF2_AIR_HEAT_MOST 0.0022      // 2.4 pixels, times groundHeat
#define OBF2_AIR_DROPS_MOST 0.35       // most that the fine drops cover: nothing hides behind a trail
#define OBF2_AIR_MIDDLE 0.03           // heights of the picture round the middle where the ground heat moves nothing; full from 0.08 on

float4 WakePoint[OBF2_AIR_BULLETS * OBF2_AIR_POINTS] : AIRPOINT;   // as the camera sees it (metres: right, up, forward), radius. Newest first
float4 WakeAir[OBF2_AIR_BULLETS * OBF2_AIR_POINTS] : AIRPOWER;     // refraction in the middle (below 0), share of light that the drops stop per metre, metres on the path
float4 WakeBox[OBF2_AIR_BULLETS] : AIRBOX;       // part of the picture: least u and v, most u and v. Empty = not used
float4 AirView : AIRVIEW;                        // projection m22, m32 (view z = m32 / (depth - m22)), tangents of half the field of view (right, up)
float4 AirSize : AIRSIZE;                        // 1 / width, 1 / height, number of bullets, seconds
float4 AirPower : AIRSTRENGTH;                   // bulletWake, groundHeat, heatMirage, heat of the ground 0..1 (height of the sun and clouds)
float4 AirRight : AIRRIGHT;                      // the ray of a pixel in the world is x * right + y * up + forward, x and y from -1 to 1
float4 AirUp : AIRUP;
float4 AirForward : AIRFORWARD;
float4 AirCamera : AIRCAMERA;                    // place in the world, w = height of the sea
float4 AirGround : AIRGROUND;                    // metres to a part of the map of the ground, 1 = there is a map, 1 = there is a map of the mirages (else all ground shows them)
float4 AirToSun : AIRTOSUN;                      // to the sun, w = 1: there is one
float4 AirSun : AIRSUN;                          // what the sun adds to a white thing in the picture
float4 AirShade : AIRSHADE;                      // a white thing in the shade
texture SceneCopy : TEXLAYER0;
texture DepthTex : TEXLAYER1;
texture GroundTex : TEXLAYER2;
texture MirageTex : TEXLAYER3;
sampler SceneCopySampler = sampler_state { Texture = (SceneCopy); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GroundSampler = sampler_state { Texture = (GroundTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler MirageSampler = sampler_state { Texture = (MirageTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT airVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float airNear(float2 uv) { return (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - AirView.x) / AirView.y; }      // 1 / view z: even over a flat surface
float2 airGround(float2 place) { return tex2Dlod(GroundSampler, float4(place * AirGround.x + 0.5, 0, 0)).xy; }      // x = sun, y = height
float2 airHash(float2 p) { precise float2 h = frac(sin(float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)))) * 43758.5453); return h * 2.0 - 1.0; }      // precise: the corner of a cell has one number, from whichever side it is reached (BF2_SHADER_FASTMATH)
float2 airNoise(float2 p)
{
	float2 c = floor(p), f = p - c;
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(airHash(c), airHash(c + float2(1, 0)), f.x), lerp(airHash(c + float2(0, 1)), airHash(c + float2(1, 1)), f.x), f.y);
}
float2 airErf(float2 x)                          // Abramowitz and Stegun 7.1.27, error below 0.0005
{
	float2 a = abs(x), d = 1.0 + a * (0.278393 + a * (0.230389 + a * (0.000972 + a * 0.078108)));
	d *= d;
	return sign(x) * (1.0 - 1.0 / (d * d));
}

// Light that drops of 2 micrometres throw this way, times pi: 1 = as much as white paper in the full sun. Fit of Jendersie and d'Eon (2023). c = cosine between the view and the sun.
float airDrops(float c)
{
	float forward = 0.00737 * pow(max(1.8429 - 1.8362 * c, 1e-3), -1.5);
	float wide = 0.02787 * pow(max(1.1502 - 0.775 * c, 1e-3), -1.5) * (1.0 + 11.379 * c * c) / 5.93;
	return 3.14159 * min(forward + wide, 3.0);
}

// The trails of the bullets. Returns the bend in radians (right, up); drops = what the fine drops hide (x), and metres to them (y).
// Along the line between two points the place of the ray against the middle of the tube changes evenly, so the way through a tube with a bell shaped profile has a closed form.
float2 airWakes(float2 uv, float2 way, float behind, float perPixel, inout float2 drops)
{
	float2 bend = 0.0;
	int count = (int)(AirSize.z + 0.5);
	[loop] for (int k = 0; k < OBF2_AIR_BULLETS; ++k)
	{
		if (k >= count) break;
		float4 box = WakeBox[k];
		if (any(uv < box.xy) || any(uv > box.zw)) continue;
		[loop] for (int i = 0; i < OBF2_AIR_POINTS - 1; ++i)
		{
			float4 a = WakePoint[k * OBF2_AIR_POINTS + i], b = WakePoint[k * OBF2_AIR_POINTS + i + 1];
			float middle = 0.5 * (a.z + b.z), size = length(b.xyz - a.xyz);
			float seen = saturate((behind - min(a.z, b.z)) / max(abs(a.z - b.z), 0.5));      // what a wall hides
			if (seen <= 0.0 || size < 0.01) continue;
			float4 power = 0.5 * (WakeAir[k * OBF2_AIR_POINTS + i] + WakeAir[k * OBF2_AIR_POINTS + i + 1]);
			float thin = 0.5 * (a.w + b.w), radius = max(thin, 0.7 * perPixel * middle);                      // narrower than a pixel: as wide as one, and weaker
			power.xy *= thin * thin / (radius * radius);
			float2 pa = way * a.z - a.xy, step_ = (way * b.z - b.xy) - pa;
			float across = length(step_);
			float2 along = across > 1e-5 ? step_ / across : float2(0.0, 1.0);
			across = max(across, 0.03 * radius);
			float start = dot(pa, along);
			float2 off = pa - along * start;
			if (dot(off, off) > 9.0 * radius * radius) continue;
			// The tube is not even: lumps and turns of about its own size, where a pixel is small enough to see them.
			float metres = lerp(WakeAir[k * OBF2_AIR_POINTS + i].z, WakeAir[k * OBF2_AIR_POINTS + i + 1].z, saturate(-start / across));
			float lump = 3.0 * thin, detail = saturate(1.5 - perPixel * middle * size / across / lump);
			float2 turn = airNoise(float2(metres / lump, k * 7.0)) * detail;
			off += turn * thin * 0.7;
			float2 ends = float2(start, start + across) / radius;
			float2 reach = airErf(ends), edge = exp(-ends * ends);
			float side = exp(-dot(off, off) / (radius * radius)), stretch = size / across;
			float through = 0.8862 * radius * stretch * (reach.y - reach.x) * side;                          // metres of the tube, weighted by its profile
			float2 change = -2.0 * off / (radius * radius) * through + along * (stretch * (edge.y - edge.x) * side);
			bend += change * (power.x * seen * (1.0 + 0.8 * turn.x) * saturate(1.0 - middle / behind));      // close to what lies behind it a bend moves that little
			float stopped = through * power.y * seen;
			drops += float2(stopped, stopped * middle);
		}
	}
	drops.y /= max(drops.x, 1e-6);
	drops.x = OBF2_AIR_DROPS_MOST * (1.0 - exp(-drops.x / OBF2_AIR_DROPS_MOST));
	return bend;
}

// The trembling of the air over warm ground: radians, one value for both directions (rms). far = metres to what the pixel shows.
float airTremble(float3 way, float far)
{
	static const float kAt[4] = { 0.05, 0.2, 0.42, 0.7 }, kMuch[4] = { 0.115, 0.13, 0.085, 0.045 };         // integral of (1 - s)^(5/3) = 0.375 in four parts
	far = min(far, 1500.0);
	float sum = 0.0;
	for (int i = 0; i < 4; ++i)
	{
		float3 place = AirCamera.xyz + way * (far * kAt[i]);
		float2 ground = airGround(place.xz);
		sum += kMuch[i] * (0.25 + 0.75 * ground.x) * pow(max(place.y - max(ground.y, AirCamera.w), 0.3), -4.0 / 3.0);
	}
	return sqrt(1.08e-11 * AirPower.w * sum * far);                                                          // 2.914 * C_n^2 (1e-12 at 1 m in the full sun) * D^(-1/3), D = 2 cm
}

float4 airPS(VS_OUT i) : COLOR
{
	float2 screen = float2(i.Tex.x * 2.0 - 1.0, 1.0 - i.Tex.y * 2.0), way = screen * AirView.zw;
	float near_ = max(airNear(i.Tex), 1e-5), behind = 1.0 / near_, stretch = sqrt(1.0 + dot(way, way));
	float perPixel = 2.0 * AirSize.y * AirView.w;                                                            // radians
	float2 toPicture = float2(0.5, -0.5) / AirView.zw * stretch;                                             // radians to a part of the picture
	float2 wide = float2(AirView.z / AirView.w, 1.0);

	float2 wake = 0.0, drops = 0.0;
	if (AirPower.x > 0.0 && AirSize.z > 0.5)
	{
		wake = airWakes(i.Tex, way, behind, perPixel, drops) * AirPower.x * toPicture;
		wake *= OBF2_AIR_WAKE_MOST / (OBF2_AIR_WAKE_MOST + length(wake * wide));
	}

	float2 heat = 0.0, sky = 0.0;
	float mirror = 0.0;
	float3 world = (screen.x * AirRight.xyz + screen.y * AirUp.xyz + AirForward.xyz) / stretch;
	if (AirPower.w > 0.0 && AirGround.y > 0.5 && AirPower.y + AirPower.z > 0.0 && behind > 40.0 && abs(world.y) < 0.12)
	{
		float2 angle = float2(atan2(world.x, world.z), world.y);
		float t = AirSize.w, small_ = saturate(2.0 - perPixel / 0.00025);
		float2 slow = airNoise(angle * float2(120.0, 260.0) + float2(t * 0.9, -t * 1.7)), quick = airNoise(angle * float2(420.0, 900.0) + float2(-t * 1.3, -t * 4.1)) * small_;
		float2 wave = 1.2 * slow + 1.2 * quick;                                                          // rms about 1 with both
		if (AirPower.y > 0.0)
		{
			heat = wave * (airTremble(world, behind * stretch) * AirPower.y) * toPicture;
			float most = OBF2_AIR_HEAT_MOST * AirPower.y;
			heat *= most / (most + length(heat * wide)) * smoothstep(0.12, 0.08, abs(world.y));
			heat *= smoothstep(OBF2_AIR_MIDDLE, 0.08, length((i.Tex - 0.5) * wide));
		}
		// Flat ground: 1 / z changes evenly from line to line, and its change gives the angle between the ray and the ground. A thing that stands there has the same z on all lines.
		if (AirPower.z > 0.0 && behind > 120.0 && near_ > 5e-5)
		{
			float2 line_ = float2(0.0, 2.0 * AirSize.y);
			float over = airNear(i.Tex - line_), under = airNear(i.Tex + line_), change = under - over;
			float grazing = 4.0 * perPixel * near_ / max(change, 1e-9);
			float3 place = AirCamera.xyz + world * (behind * stretch);
			float2 ground = airGround(place.xz);
			float most = 0.0052 * sqrt(AirPower.w * ground.x);                                       // 15 kelvin over the ground: total reflection below 0.3 degrees
			bool flat_ = change > 0.0 && abs(over + under - 2.0 * near_) < 0.25 * change && over > 0.0 && AirUp.y > 0.97 * length(AirUp.xyz);
			if (flat_ && grazing < most && place.y > AirCamera.w + 0.3 && abs(place.y - ground.y) < 2.0)
			{
				sky = float2(0.0, -2.0 * grazing * (1.0 + 0.25 * wave.y)) * abs(toPicture);
				sky.x = 0.1 * wave.x * abs(sky.y);
				float beyond = airNear(i.Tex + sky);
				if (beyond < 0.97 * near_) mirror = AirPower.z * smoothstep(most, 0.7 * most, grazing) * smoothstep(120.0, 200.0, behind);
				if (AirGround.z > 0.5) mirror *= tex2Dlod(MirageSampler, float4(place.xz * AirGround.x + 0.5, 0, 0)).x;
			}
		}
	}

	float2 from = i.Tex + wake + heat;
	if (airNear(from) > 1.15 * near_) from = i.Tex;                                                          // a thing in front must not smear into what lies behind it
	float4 colour = tex2Dlod(SceneCopySampler, float4(from, 0, 0));
	if (mirror > 0.0) colour.rgb = lerp(colour.rgb, tex2Dlod(SceneCopySampler, float4(i.Tex + sky, 0, 0)).rgb, mirror);
	if (drops.x > 0.0005)
	{
		float3 place = AirCamera.xyz + world * (drops.y * stretch);
		float lit = AirToSun.w * (AirGround.y > 0.5 ? airGround(place.xz).x : 1.0);
		float3 white = min(AirShade.rgb + AirSun.rgb * (lit * (0.15 + airDrops(dot(world, AirToSun.xyz)))), 1.6);      // 0.15: light of the sun that the ground and other drops send on
		colour.rgb = lerp(colour.rgb, white, drops.x);
	}
	return colour;
}

technique OpenBF2Air
{
	pass P0
	{
		VertexShader = compile vs_2_0 airVS();
		PixelShader  = compile ps_3_0 airPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
