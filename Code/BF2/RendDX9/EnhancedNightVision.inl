// [CHOSEN, not recovered] Own feature, no part of the original game: night vision goggles as real ones are (openbf2.gfx.enhanced.nightVision, openbf2_nightvision.fx, both zips of 2026).
// Part of PostProductionFrameWork.cpp: it uses the helpers and the classes there. What the tube does and why stands in the shader.
//
// The original game draws three things for night vision: a glow of everything (drawDistortion), then the grey picture through a colour table (drawTV with the gradient of NightVisionPreset), then the rim of
// the goggles (the noise texture). The first two go away while this draws. The rim stays, and so do the light and the fog that the level sets for night vision, so nobody sees farther than before. The
// camera of a missile (TvPreset) uses drawTV too and stays as it is.

// The effect while this pass takes the place of the original one, else 0.
Effect* nightTubeEffect(PostProductionOwner* o)
{
    static Effect* effect = 0;
    static bool tried = false;
    if (!::bf2gfx11::active() || ::bf2gfx11::enhanced::get().nightVision.load(std::memory_order_relaxed) == 0 || !Bt<0x27>(o) || !g_renderTargetSystem || !o->preset
        || o->preset != static_cast<PostProductionModeSelector*>(g_renderTargetSystem)->nightVisionPreset)
        return 0;
    // The game lets a player put the goggles on only on a night level (Player::setNightVision). A mod can keep renderer.nightVisionEnabled on by day for the colours of its own table
    // (Forgotten Hope 2, Bardia): that is no tube, and the original pass draws it.
    if (!rendererIsNightMap())
    {
        static bool said = false;
        if (!said) ::renddx9abi::logf("[enhanced post] night vision is on in a level that is no night level: the colours of the mod, the original pass draws them");
        said = true;
        return 0;
    }
    if (!tried)
    {
        tried = true;
        if (effectSourceExists("shaders/openbf2_nightvision.fx"))    // a missing file would open the retail "not found" retry dialog
            effect = static_cast<Effect*>(shaderManagerGetEffect(g_shaderManager, "shaders/openbf2_nightvision"));
        ::renddx9abi::logf("[enhanced post] night vision: %s", effect ? "ready" : "no shader in this zip, the original one is drawn");
    }
    return effect;
}

struct NightTubeTargets
{
    EngineTexture* gain[2] = { 0, 0 };                  // the pixel of this frame and of the frame before
    EngineTexture* bright = 0;                          // 360 rows: what is brighter than the tube can show
    EngineTexture* halo = 0;
    int width = 0, height = 0;                          // of the picture they were made for

    bool prepare(const EngineTexture& picture)
    {
        const int w = static_cast<int>(picture.width), h = static_cast<int>(picture.height);
        if (w == width && h == height)
            return halo != 0;                           // after a failure not again before the size changes
        if (bright) textureReleaseRef(bright);          // nulls the slot
        if (halo) textureReleaseRef(halo);
        width = w; height = h;
        const int rows = (std::min)(360, h), columns = (std::max)(1, (w * rows + h / 2) / h);
        const auto target = [](int x, int y, D3DFORMAT format) { return static_cast<EngineTexture*>(textureManagerCreateEmpty(static_cast<unsigned int>(x), static_cast<unsigned int>(y), format, 1, D3DUSAGE_RENDERTARGET, 0)); };
        const int oldManaged = textureManagerSwapManaged(0);
        for (EngineTexture*& g : gain)
            if (!g) g = target(1, 1, D3DFMT_A32B32G32R32F);
        if (gain[0] && gain[1]) bright = target(columns, rows, D3DFMT_A16B16G16R16F);
        if (bright) halo = target(columns, rows, D3DFMT_A16B16G16R16F);
        textureManagerSwapManaged(oldManaged);
        ::renddx9abi::logf("[enhanced post] night vision for %dx%d %s", w, h, halo ? "ready" : "FAILED, the original one is drawn");
        return halo != 0;
    }
};

// Draws the picture of the tube as one more pass over the scene. False = nothing was drawn, the original pass has to.
bool drawNightTube(Effect* effect)
{
    static NightTubeTargets targets;
    static int newest = 0;
    static std::chrono::steady_clock::time_point last;
    const EnhancedTimed timed(PassExposure);                                            // the two never run together
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - last).count();
    last = now;
    IDirect3DSurface9* const saved = stateManagerGetRenderTarget(0);
    saved->AddRef();
    stateManagerPush();
    EngineTexture* const picture = postProductionPassSource();
    const bool ready = picture && targets.prepare(*picture);
    if (ready)
    {
        const auto parameter = [effect](const char* semantic) { return effectGetShaderParameterBorrowedTyped(effect, std::string(semantic)); };
        const auto draw = [effect](EngineTexture* to, const char* technique)
        {
            if (to) geom::lightManagerSetRenderTargetTexture(0, to);
            effectSetTechniqueByName(effect, std::string(technique));
            effectBegin(effect);
            effectBeginPass(effect, 0);
            geom::fsQuadDrawerDrawCurrentEffect(0u);
            effectEnd(effect);
        };
        // [CHOSEN] The circuit of the tube is quick when a lamp comes into view (0.1 s) and slower into the dark (0.7 s). After half a second without a picture (goggles just put on) it starts anew.
        const bool fresh = seconds > 0.5f;
        // 45 pictures of the noise in a second, one goes softly into the next. The number starts again after 1.5 minutes: a float has to hold it.
        const double pictures = std::fmod(std::chrono::duration<double>(now.time_since_epoch()).count() * 45.0, 4096.0);
        const float tube[4] = { fresh ? 1.0f : 1.0f - std::exp(-seconds / 0.7f), fresh ? 1.0f : 1.0f - std::exp(-seconds / 0.1f), static_cast<float>(std::floor(pictures)), static_cast<float>(pictures - std::floor(pictures)) };
        // Light of the phosphor, brightest channel 1: P43 (CIE x 0.333, y 0.556), and the pale blue-white of a P45 tube
        const float colours[2][4] = { { 0.233f, 1.0f, 0.031f, 0.0f }, { 0.48f, 0.84f, 1.0f, 0.0f } };
        const float width = static_cast<float>(picture->width), height = static_cast<float>(picture->height);
        const float haloSize[2] = { static_cast<float>(targets.halo->width), static_cast<float>(targets.halo->height) };
        const float high = 2.0f / (std::max)(rendererGetRenderView()->getProjectionMatrixPtr()->m[5], 0.1f);
        float shape[4] = { 1.0f / haloSize[0], 1.0f / haloSize[1], width / height, high };
        parameter("NIGHTTUBE")->setValue(tube, 0);
        parameter("NIGHTCOLOUR")->setValue(colours[::bf2gfx11::enhanced::get().nightVision.load(std::memory_order_relaxed) == 2 ? 1 : 0], 0);
        parameter("NIGHTSHAPE")->setValue(shape, 0);
        ShaderParameter* const scene = parameter("TEXLAYER0");
        ShaderParameter* const gain = parameter("TEXLAYER1");
        ShaderParameter* const halo = parameter("TEXLAYER2");
        stateManagerSetDepthStencilSurface(0);                                          // larger than the targets here
        scene->setValue(picture, 0);
        gain->setValue(targets.gain[newest], 0);
        newest ^= 1;
        draw(targets.gain[newest], "OpenBF2NightMeasure");
        gain->setValue(targets.gain[newest], 0);
        draw(targets.bright, "OpenBF2NightBright");
        scene->setValue(targets.bright, 0);
        draw(targets.halo, "OpenBF2NightHalo");
        scene->setValue(picture, 0);
        halo->setValue(targets.halo, 0);
        shape[0] = 1.0f / width;
        shape[1] = 1.0f / height;
        parameter("NIGHTSHAPE")->setValue(shape, 0);
        postProductionPassSelect();
        draw(0, "OpenBF2NightApply");
        gain->setValue(0, 0);
        halo->setValue(0, 0);
        enhancedPassDone(effect);
    }
    stateManagerPop();
    enhancedRestoreTarget(saved);
    return ready;
}
