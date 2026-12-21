// OpenBF2 mod: SDF name tags (RendDX9, Geom/NameTagRendererSdf.inl).
// Goes into openbf2_nametag_shader_client.zip, mounted as "Shaders" in the mod's ClientArchives.con.
// The retail Nametag.fx is not changed. The vertex math is the retail vsNametag, the pixel math is
// the "sdfoutline" pass of the mod's PortedMenuShader.fx.

float4		Transformations[64] : TransformationArray;
float		Alphas[64] : AlphaArray;
float		SlotScales[64] : SlotScaleArray;	// name size per slot (lanes); 0 = not set
float4		Colors[9] : ColorArray;
float2		vFadeoutValues : FadeOut;
float		crossFadeValue : CrossFadeValue;

// Set by name from the openbf2.hud.font.* tuning, in HUD units (alpha = 0.5 + 0.25 * distance).
float		fSdfOutline = 0.6;
float		fSdfFill = 0.1;

texture detail0 : TEXLAYER0;

sampler sampler0_bilin = sampler_state
{
	Texture = (detail0);
	AddressU = CLAMP;
	AddressV = CLAMP;
	MinFilter = LINEAR;
	MagFilter = LINEAR;
	MipFilter = LINEAR;
};

struct APP2VS
{
	float4 Pos	: POSITION;
	float2 Tex0	: TEXCOORD0;
	int4 Indices	: BLENDINDICES0;
};

struct VS2PS
{
	float4	Pos : POSITION;
	float2	Tex0 : TEXCOORD0;
	float4	Col : COLOR0;
};

VS2PS vsNametag(APP2VS input)
{
	VS2PS output = (VS2PS)0;

	float4 indexedTrans = Transformations[input.Indices.x];

	float slotScale = SlotScales[input.Indices.x];
	slotScale = slotScale > 0 ? slotScale : 1;
	output.Pos.xyz = float3(input.Pos.xy * slotScale, input.Pos.z) + indexedTrans.xyz;
	output.Pos.w = 1;

	output.Tex0 = input.Tex0;

	output.Col = lerp(Colors[input.Indices.y], Colors[input.Indices.z], crossFadeValue);
	output.Col.a = Alphas[input.Indices.x];
	output.Col.a *= 1 - saturate(indexedTrans.w * vFadeoutValues.x + vFadeoutValues.y);

	return output;
}

float4 psRank(VS2PS indata) : COLOR0
{
	return tex2D(sampler0_bilin, indata.Tex0) * indata.Col;
}

float4 psSdfOutline(VS2PS indata) : COLOR0
{
	float d = tex2D(sampler0_bilin, indata.Tex0).a;
	// About one screen pixel of anti-aliasing at any resolution.
	float w = max(0.5 * fwidth(d), 0.001);
	float fillEdge = 0.5 - 0.25 * fSdfFill;
	float outlineEdge = 0.5 - 0.25 * fSdfOutline;
	float fill = smoothstep(fillEdge - w, fillEdge + w, d);
	float cover = smoothstep(outlineEdge - w, outlineEdge + w, d);
	float4 result;
	result.rgb = lerp(float3(0.15, 0.15, 0.15), indata.Col.rgb, fill);
	result.a = cover * indata.Col.a;
	return result;
}

technique nametag_sdfrank
<
	int Declaration[] =
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_BLENDINDICES, 0 },
		DECLARATION_END	// End macro
	};
	int TechniqueStates = D3DXFX_DONOTSAVESHADERSTATE;
>
{
	pass p0
	{
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;

		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;

		VertexShader = compile vs_3_0 vsNametag();
		PixelShader = compile ps_3_0 psRank();
	}
}

technique nametag_sdf
<
	int Declaration[] =
	{
		// StreamNo, DataType, Usage, UsageIdx
		{ 0, D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0 },
		{ 0, D3DDECLTYPE_FLOAT2, D3DDECLUSAGE_TEXCOORD, 0 },
		{ 0, D3DDECLTYPE_SHORT4, D3DDECLUSAGE_BLENDINDICES, 0 },
		DECLARATION_END	// End macro
	};
	int TechniqueStates = D3DXFX_DONOTSAVESHADERSTATE;
>
{
	pass p0
	{
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;

		CullMode = NONE;
		ZEnable = FALSE;
		ZWriteEnable = FALSE;

		VertexShader = compile vs_3_0 vsNametag();
		PixelShader = compile ps_3_0 psSdfOutline();
	}
}
