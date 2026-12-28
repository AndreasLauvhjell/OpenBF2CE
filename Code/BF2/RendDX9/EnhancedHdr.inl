// [CHOSEN, not recovered] Own feature, no part of the original game: the picture for HDR10 (openbf2.gfx.hdr). Part of PostProductionFrameWork.cpp: it uses the helpers and the classes there.
// The exposure pass writes a second picture that says how much brighter each pixel is on a screen that can show more than white; the renderer uses it after the HUD (Platform/Gfx11/HdrOutput.h).
// Off or no HDR screen: hdrOutput().room is 0, and nothing here draws or makes anything.

struct HdrGainMap
{
    EngineTexture* texture = 0;
    unsigned int width = 0, height = 0;                 // of the picture it was made for
    bool drawn = false;                                 // in this frame

    // Ready to be the second target of the last draw of drawExposure, with HDRTOP set; else false, and the common draw is right.
    bool prepare(Effect* effect, const EngineTexture& picture)
    {
        const float room = ::bf2gfx11::hdrOutput().room.load(std::memory_order_relaxed);
        if (room <= 1.0f || rendererPostMultisampleActive() || !effectHasTechnique(effect, "OpenBF2ExposureApplyHdr"))
            return false;
        if (picture.width != width || picture.height != height)
        {
            if (texture) textureReleaseRef(texture);    // nulls the slot
            width = picture.width; height = picture.height;
            const int oldManaged = textureManagerSwapManaged(0);
            texture = static_cast<EngineTexture*>(textureManagerCreateEmpty(width, height, D3DFMT_A16B16G16R16F, 1, D3DUSAGE_RENDERTARGET, 0));
            textureManagerSwapManaged(oldManaged);
            ::renddx9abi::logf("[enhanced post] HDR gain map %ux%u %s, light up to %.2f times white", width, height, texture ? "created" : "FAILED, the picture stays the common one", room);
        }
        if (!texture)
            return false;
        const float top[4] = { std::pow(room, 1.0f / 2.2f), 0.0f, 0.0f, 0.0f };
        effectGetShaderParameterBorrowedTyped(effect, std::string("HDRTOP"))->setValue(top, 0);
        return true;
    }

    // The state manager of the game has room for target 0 only: another number would write over its other fields. So the device gets this one itself, as for FSR.
    bool select()
    {
        flushRenderTargetsSeam();
        IDirect3DSurface9* surface = 0;
        const bool selected = SUCCEEDED(static_cast<IDirect3DTexture9*>(texture->baseTexture)->GetSurfaceLevel(0, &surface))
            && SUCCEEDED(static_cast<IDirect3DDevice9*>(renderDevice())->SetRenderTarget(1, surface));
        if (surface)
            surface->Release();
        return selected;
    }

    void unselect()
    {
        static_cast<IDirect3DDevice9*>(renderDevice())->SetRenderTarget(1, 0);
        flushRenderTargetsSeam();
    }

    // picture = what goes into the back buffer now, before the HUD
    void give(const PostProductionOwner& o, EngineTexture* picture)
    {
        // While the ears ring the picture is blurred after the exposure, and the sharp lights of the gain map would stand in it.
        if (!drawn || !picture || !texture || o.tinnitus.state == 1 || picture->width != width || picture->height != height)
            return;
        ::bf2gfx11::HdrOutput& out = ::bf2gfx11::hdrOutput();
        out.gainMap = texture->baseTexture;
        out.beforeHud = picture->baseTexture;
    }
} g_hdrGain;
