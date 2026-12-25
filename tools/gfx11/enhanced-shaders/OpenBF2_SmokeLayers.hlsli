// OpenBF2: thick smoke without the light of pictures that nobody can see (switch openbf2.gfx.smokeLayers, off by default, DX11/DX12). Own code. Include inside
// `#if OBF2_TIER >= 2020 && OBF2_SM5`, after OpenBF2_SoftSmoke.hlsli.
//
// The pictures of smoke are drawn from far to near. In thick smoke the near ones cover the far ones, but the light of all of them is worked out. The renderer (ParticleRendererFast.inl) divides the
// pictures of a view into 16 slices with as many pictures in each, slice 0 the nearest. Then:
//   1. Measure: all pictures once more, 1/8 of the size on each side, into 16 fields of one texture (4 x 4). A field holds how thick the smoke of its slice is, the sum of -log(1 - alpha).
//   2. Find: for each pixel of a field, the first slice where the smoke up to there lets less than OBF2SmokeLayers.w of the light through. The thinnest of 3 x 3 places counts.
//   3. The usual draw. A picture in a slice behind that one gives black with its own alpha. No picture is left out and no alpha changes, so the smoke hides what it hid before. What is lost of the
//      colour is at most OBF2SmokeLayers.w (1/1024) of it.
#ifndef OBF2_SMOKELAYERS_HLSLI
#define OBF2_SMOKELAYERS_HLSLI

float4 OBF2SmokeLayers : OBF2SmokeLayers;           // x: 0 = off, 1 = measure, 2 = find, 3 = use; y, z = pixels of one field; w = the limit as thickness, -log(1/1024)
texture OBF2SmokeLayersMap : OBF2SmokeLayersMap;    // find: the 16 fields; use: the first slice that nobody sees
sampler OBF2SmokeLayersSampler = sampler_state { Texture = (OBF2SmokeLayersMap); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// Vertex shader: the renderer puts the slice into the index of the template, index + 16 * slice. Gives the slice, and the index alone.
float OBF2_SmokeSlice(inout float graphIndex)
{
	float slice = floor((graphIndex + 0.5) / 16.0);
	graphIndex -= 16.0 * slice;
	return slice;
}

// Vertex shader of the measurement: the place in the field of this slice. Without targets (x = 0) the picture disappears.
float4 OBF2_SmokeSlicePlace(float4 hpos, float slice)
{
	if (OBF2SmokeLayers.x < 0.5) return float4(0, 0, 0, 0);
	float row = floor((slice + 0.5) / 4.0), column = slice - 4.0 * row;
	return float4(hpos.xy * 0.25 + hpos.w * float2(0.5 * column - 0.75, 0.75 - 0.5 * row), hpos.zw);
}

// 0 outside of the field: a picture that hangs over the edge of the screen must not count in the field beside it.
float OBF2_SmokeInField(float4 clip)
{
	float2 at = clip.xy / clip.w, edge = 1.0 / OBF2SmokeLayers.yz;                  // half a pixel. The first pixel lies at -1, the last one two halves before 1 (y the other way)
	return at.x > -1.0 - edge.x && at.x < 1.0 - edge.x && at.y < 1.0 + edge.y && at.y > -1.0 + edge.y ? 1.0 : 0.0;
}

float obf2SliceThick(float2 field, float2 place, float2 away)
{
	return tex2Dlod(OBF2SmokeLayersSampler, float4((field + clamp(place + away, 0.0, OBF2SmokeLayers.yz - 1.0) + 0.5) / (4.0 * OBF2SmokeLayers.yz), 0, 0)).r;
}

// The first slice behind the limit, 16 when there is none. corner = 0..1 over the target.
float OBF2_SmokeFirstHidden(float2 corner)
{
	float2 place = floor(corner * OBF2SmokeLayers.yz + 0.5);
	float4 sides = 0.0, corners = 0.0;                                              // the smoke up to here, at the places round this one
	float middle = 0.0, first = 16.0;
	[loop] for (int slice = 0; slice < 16; ++slice)
	{
		float2 field = float2(slice % 4, slice / 4) * OBF2SmokeLayers.yz;
		middle += obf2SliceThick(field, place, 0.0);
		sides += float4(obf2SliceThick(field, place, float2(-1, 0)), obf2SliceThick(field, place, float2(1, 0)), obf2SliceThick(field, place, float2(0, -1)), obf2SliceThick(field, place, float2(0, 1)));
		corners += float4(obf2SliceThick(field, place, float2(-1, -1)), obf2SliceThick(field, place, float2(1, -1)), obf2SliceThick(field, place, float2(-1, 1)), obf2SliceThick(field, place, float2(1, 1)));
		float4 least = min(sides, corners);
		if (min(middle, min(min(least.x, least.y), min(least.z, least.w))) > OBF2SmokeLayers.w) { first = slice; break; }
	}
	return first;
}

// Pixel shader of the usual draw: true = nobody sees the colour of this picture here. slice = its slice.
bool OBF2_SmokeHidden(float4 clip, float slice)
{
	if (OBF2SmokeLayers.x < 2.5) return false;
	float2 at = float2(0.5, -0.5) * clip.xy / clip.w + 0.5;
	at = clamp(floor(at * OBF2SmokeLayers.yz + 0.01), 0.0, OBF2SmokeLayers.yz - 1.0);
	return slice > tex2Dlod(OBF2SmokeLayersSampler, float4((at + 0.5) / OBF2SmokeLayers.yz, 0, 0)).r + 0.5;
}
#endif
