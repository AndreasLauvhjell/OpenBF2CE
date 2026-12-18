// [CHOSEN, not recovered] Windows x64 D3DX texture-load policy; see
// docs/reconstruction-choices.md, "Uncompressed mipmaps for single-level DXT1 menu pictures".
#ifndef BF2_GEOM_SWIFFTEXTURELOADPOLICY_H
#define BF2_GEOM_SWIFFTEXTURELOADPOLICY_H

namespace dice { namespace hfe { namespace geom {

// Selects the uncompressed load only for the real Windows x64 D3DX backend.
// ImageInfo supplies D3DXIMAGE_INFO's fields; failed queries never read them.
template<class ImageInfo>
inline bool swiffTextureNeedsUncompressedMips(bool realWindows64D3dx,
                                             bool infoSucceeded, const ImageInfo& info)
{
    return realWindows64D3dx && infoSucceeded &&
        info.Format == 0x31545844u /* D3DFMT_DXT1 */ && info.MipLevels <= 1 &&
        (info.Width > 1 || info.Height > 1);
}

} } } // namespace dice::hfe::geom
#endif
