// OpenBF2: the light of a picture of smoke, worked out once in a small square of a texture and not again for each pixel (switch openbf2.gfx.smokeLightMap, off by default, DX11/DX12). Own code. Include
// after OpenBF2_SmokeLayers.hlsli.
//
// Thick smoke has dozens of pictures over each other, each of them up to the size of the screen, and every pixel of every picture worked out sun, shade, sky, lamps and film curve. But the light only
// depends on the place on the ball (OpenBF2_SmokeLight.hlsli) and changes slowly over it. So the renderer (Geom/ParticleSystem/ParticleRendererFast.inl) draws two times:
//   1. SmokeLightWrite: each picture once into its own square of 8, 16 or 32 texels. Same steps as ParticleHighFast, without the textures of the smoke.
//   2. SmokeLightUse: the usual draw. Texture of the smoke times light from the square. Alpha, soft edge and fog are worked out for each pixel as before, so the smoke hides what it hid.
// Both use the two parameters of smokeLayers: OBF2SmokeLayers.x = 4 write, 5 use; y, z = texels of the texture; w = texels of a square. The number of the square comes as the slice of OBF2_SmokeSlice.
#ifndef OBF2_SMOKELIGHTMAP_HLSLI
#define OBF2_SMOKELIGHTMAP_HLSLI

sampler OBF2SmokeLightSampler = sampler_state { Texture = (OBF2SmokeLayersMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// The first texel of a square
float2 obf2SmokeSquare(float number)
{
	float across = floor(OBF2SmokeLayers.y / OBF2SmokeLayers.w + 0.5), row = floor((number + 0.5) / across);
	return float2(number - row * across, row) * OBF2SmokeLayers.w;
}

// Vertex shader of 1: the place of a corner. ball = -1..1, y up. The layer keeps the pixel positions of Direct3D 9: texel p has its middle at p.
float4 OBF2_SmokeLightPlace(float2 ball, float number)
{
	if (OBF2SmokeLayers.x < 3.5) return float4(0.0, 0.0, 0.0, 0.0);      // no texture: draw nothing
	float2 at = obf2SmokeSquare(number) - 0.5 + (ball * float2(0.5, -0.5) + 0.5) * OBF2SmokeLayers.w;
	return float4(at * float2(2.0, -2.0) / OBF2SmokeLayers.yz + float2(-1.0, 1.0), 0.0, 1.0);
}

// Pixel shader of 1: the first and the last texel stand for the edges of the picture, so a read between texels never leaves the square. This moves a value that is linear over the picture to that place.
float4 OBF2_SmokeLightEdge(float4 value, float2 ball)
{
	float2 further = ball * float2(0.5, -0.5) * OBF2SmokeLayers.w / (OBF2SmokeLayers.w - 1.0);
	return value + ddx(value) * further.x + ddy(value) * further.y;
}

// Vertex shader of 2: where the light of this corner lies, 0..1 over the texture
float2 OBF2_SmokeLightAt(float2 ball, float number)
{
	return (obf2SmokeSquare(number) + 0.5 + (ball * float2(0.5, -0.5) + 0.5) * (OBF2SmokeLayers.w - 1.0)) / OBF2SmokeLayers.yz;
}

float3 OBF2_SmokeLightRead(float2 at) { return tex2Dlod(OBF2SmokeLightSampler, float4(at, 0, 0)).rgb; }
#endif
