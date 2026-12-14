// [CHOSEN, not recovered] OpenBF2 mod: the suppression screen effect. Retail has no such shader.
//
// Pack this file at the root of suppressioneffect_shader_client.zip and mount the zip as "Shaders" in the
// mod's ClientArchives.con. The renderer reads it at game start: edit, repack and restart, no rebuild.
// Without the file, or when it does not compile, the renderer blurs the whole screen with the retail
// Tinnitus pass instead.
//
// It shows the average of the last four frames (the retail tinnitus blur) outside a clear ellipse in the
// middle of the screen. The ellipse shrinks as the suppression grows.

texture texture0 : TEXLAYER0;       // history, newest first
texture texture1 : TEXLAYER1;
texture texture2 : TEXLAYER2;
texture texture3 : TEXLAYER3;
float2 sampleOffset : SAMPLEOFFSET;

float4 blurShare : SUPPRESSIONBLUR;     // x: blur in the clear centre (the retail tinnitus, else 0),
                                        // y: blur outside, z: suppression strength 0..1,
                                        // w: 1 draws the debug ring
float4 tunnel : SUPPRESSIONTUNNEL;      // x: outer radius, y: inner radius, z: soft edge, w: darkness;
                                        // a negative value means "use the default below"

// Defaults. A radius of 1 reaches the middle of each screen edge, 1.41 the corners.
#define DEFAULT_OUTER_RADIUS 1.4        // clear radius when the suppression starts
#define DEFAULT_INNER_RADIUS 0.35       // clear radius at full suppression
#define DEFAULT_SOFT_EDGE    0.45       // width of the transition
#define DEFAULT_DARKNESS     0.0        // darkening outside the clear ellipse, 0..1

#define RING_WIDTH           0.02       // half width of the debug ring

sampler history0 = sampler_state { Texture = (texture0); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; };
sampler history1 = sampler_state { Texture = (texture1); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; };
sampler history2 = sampler_state { Texture = (texture2); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; };
sampler history3 = sampler_state { Texture = (texture3); AddressU = CLAMP; AddressV = CLAMP; MinFilter = LINEAR; MagFilter = LINEAR; };

struct VertexIn
{
    float2 Pos       : POSITION0;
    float2 TexCoord0 : TEXCOORD0;
};

struct VertexOut
{
    float4 Pos    : POSITION;
    float2 Screen : TEXCOORD0;
    float2 Blur   : TEXCOORD1;
};

VertexOut vsSuppression(VertexIn input)
{
    VertexOut output;
    output.Pos = float4(input.Pos.x, input.Pos.y, 0, 1);
    output.Screen = input.TexCoord0;
    output.Blur = input.TexCoord0 - sampleOffset;
    return output;
}

float pick(float value, float fallback)
{
    return value < 0 ? fallback : value;
}

float4 psSuppressionTunnel(VertexOut input) : COLOR
{
    float3 blur = tex2D(history0, input.Blur).rgb * 0.5
                + tex2D(history1, input.Blur).rgb * 0.25
                + tex2D(history2, input.Blur).rgb * 0.125
                + tex2D(history3, input.Blur).rgb * 0.125;

    float strength = saturate(blurShare.z);
    float radius = lerp(pick(tunnel.x, DEFAULT_OUTER_RADIUS), pick(tunnel.y, DEFAULT_INNER_RADIUS), strength);
    float soft = max(pick(tunnel.z, DEFAULT_SOFT_EDGE), 0.001);
    float distance = length((input.Screen - 0.5) * 2.0);
    float outside = smoothstep(radius, radius + soft, distance);

    float share = lerp(blurShare.x, blurShare.y, outside);
    float dark = saturate(pick(tunnel.w, DEFAULT_DARKNESS)) * outside * saturate(strength * 2.0);

    // Blended ONE / INVSRCALPHA: result = (blur * share + scene * (1 - share)) * (1 - dark).
    float4 result = float4(blur * share * (1 - dark), 1 - (1 - share) * (1 - dark));

    // openbf2.suppression.debugRing: red lines at the end of the clear ellipse and, thinner, where the
    // full effect starts.
    float ring = max(1 - step(RING_WIDTH, abs(distance - radius)),
                     1 - step(RING_WIDTH * 0.5, abs(distance - radius - soft)));
    ring *= step(0.5, blurShare.w) * step(0.001, strength);
    return lerp(result, float4(1, 0, 0, 1), ring);
}

technique SuppressionTunnel
{
    pass p0
    {
        ZEnable = FALSE;
        StencilEnable = FALSE;
        AlphaBlendEnable = TRUE;
        SrcBlend = ONE;
        DestBlend = INVSRCALPHA;

        VertexShader = compile vs_2_0 vsSuppression();
        PixelShader = compile ps_2_0 psSuppressionTunnel();
    }
}
