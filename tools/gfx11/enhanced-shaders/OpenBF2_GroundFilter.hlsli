// The ground at a flat angle (both versions of 2026). Own code. [CHOSEN, not recovered]
// Include after the textures of TerrainShader.fx, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`. Used by TerrainShader_Shared.fx and TerrainShader_Hi.fx.
//
// For a standing soldier a pixel of the ground 20 m away is ten times as long as it is wide, 60 m away thirty times. The original reads the detail textures with an anisotropic filter of 2, and the far map and
// the colour map with none, so the ground went soft across as much as along: from 15 m on it was a blur beside sharp walls. Here the same textures get the filter that such a pixel needs.
// Same textures, same number of samplers in each shader, and a filter keeps the average, so colour and brightness stay.
#ifndef OBF2_GROUNDFILTER_HLSLI
#define OBF2_GROUNDFILTER_HLSLI
#define OBF2_GROUND_ANISOTROPY 16      // detail textures and far map
#define OBF2_COLOUR_ANISOTROPY 8       // colour map and baked light: their texels are large

sampler obf2ColourMap = sampler_state { Texture = (texture0); AddressU = CLAMP; AddressV = CLAMP; MipFilter = LINEAR; MinFilter = ANISOTROPIC; MagFilter = LINEAR; MaxAnisotropy = OBF2_COLOUR_ANISOTROPY; };
sampler obf2FarMapTop = sampler_state { Texture = (texture4); AddressU = WRAP; AddressV = WRAP; MipFilter = LINEAR; MinFilter = ANISOTROPIC; MagFilter = LINEAR; MaxAnisotropy = OBF2_GROUND_ANISOTROPY; };
sampler obf2FarMapSideX = sampler_state { Texture = (texture4); AddressU = WRAP; AddressV = WRAP; MipFilter = LINEAR; MinFilter = ANISOTROPIC; MagFilter = LINEAR; MaxAnisotropy = OBF2_GROUND_ANISOTROPY; };
sampler obf2FarMapSideZ = sampler_state { Texture = (texture4); AddressU = WRAP; AddressV = WRAP; MipFilter = LINEAR; MinFilter = ANISOTROPIC; MagFilter = LINEAR; MaxAnisotropy = OBF2_GROUND_ANISOTROPY; };
// The samplers of TerrainShader.fx under their old names, from here on, and the filter of the detail textures (dsampler3Wrap, dsampler6Wrap in TerrainShader_Hi.fx)
#define sampler0Clamp obf2ColourMap
#define sampler4Wrap obf2FarMapTop
#define sampler4Wrap2 obf2FarMapSideX
#define sampler4Wrap3 obf2FarMapSideZ
#undef FILTER_TRN_MIP
#undef FILTER_TRN_DIFF_MIN
#undef FILTER_TRN_DIFF_MAG
#undef FILTER_TRN_DIFF_MAX_ANISOTROPY
#define FILTER_TRN_MIP LINEAR
#define FILTER_TRN_DIFF_MIN ANISOTROPIC
#define FILTER_TRN_DIFF_MAG LINEAR
#define FILTER_TRN_DIFF_MAX_ANISOTROPY OBF2_GROUND_ANISOTROPY
#endif
