// [CHOSEN, not recovered] Own feature, no part of the original game: the glass of red dot sights and of scopes that magnify (openbf2.gfx.enhanced.redDotGlass and scopeGlass, openbf2_sightglass.fx).
// Part of EnhancedDepthEffects.cpp: it uses the helpers, the depth and the scene copy there. How it finds the glass stands in the shader.
//
// It fits together with
//   sightBlur        that one makes the weapon soft first, this one works on the finished picture after it
//   picture in picture scopes: their lens draws its own glass, so nothing is drawn here while a lens is shown (enhancedLensDisc)

void enhancedDrawSightGlass(bool afterGlass)
{
    static OptionalEffect file;
    static std::chrono::steady_clock::time_point last, noted;
    static unsigned int lastTick = 0, keptStage = 0;
    static bool fresh = true;                  // the player has just begun to aim: nothing older counts
    static float follow = 1.0f;
    if (!g_texture || !glassWanted() || g_lens.now || discShown())           // a picture in picture scope has a glass of its own
        return;
    const unsigned int stage = g_stage.load(std::memory_order_relaxed);
    if (afterGlass && keptStage != stage)
        return;
    if (!afterGlass)
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - last).count();
        last = now;
        const unsigned int tick = enhancedfx::sightTick();     // the game counts on while the player aims
        if (tick != lastTick)
            noted = now;
        lastTick = tick;
        if (!(std::chrono::duration<float>(now - noted).count() < 0.1f))
        {
            fresh = true;
            return;
        }
        follow = fresh || seconds > 0.5f ? 1.0f : (std::min)(1.0f - std::exp(-seconds / 0.06f), 0.99f);
    }
    if (g_glassFailed)
        return;
    ViewValues view;
    Effect* const effect = file.get("shaders/openbf2_sightglass.fx", "shaders/openbf2_sightglass");
    if (!effect || !readView(view))
        return;
    const auto& on = ::bf2gfx11::enhanced::get();
    const bool flat = enhancedfx::sightFlat(), narrow = flat && view.params[3] < 0.376f;       // [CHOSEN] less than 41 degrees: all scopes, and iron sights too, so the shader looks for the round tube
    const float dot = glassStrength(on.redDotGlass), scope = narrow ? glassStrength(on.scopeGlass) : 0.0f;
    if (!(dot > 0.0f) && !(scope > 0.0f))
        return;

    const EnhancedTimed timed(PassDepthOfField);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionEnhancedSceneCopy();             // leaves the scene target selected
    if (!isFullSize(scene, view))
        return;
    if (g_glassWorld && (g_glassWorld->width != view.width || g_glassWorld->height != view.height))
        releaseGlass();
    if (!g_glassWorld)
    {
        g_glassWorld = createTarget(view.width, view.height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        for (EngineTexture*& t : g_glassEdge) t = createTarget(64, 1, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        for (EngineTexture*& t : g_glassFound) t = createTarget(1, 1, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        const bool made = g_glassWorld && g_glassEdge[0] && g_glassEdge[1] && g_glassFound[0] && g_glassFound[1];
        ::renddx9abi::logf("[enhanced depth] glass of the sight %ux%u %s", view.width, view.height, made ? "created" : "FAILED");
        if (!made)
        {
            releaseGlass();
            g_glassFailed = true;
            return;
        }
        fresh = true;
        follow = 1.0f;
        if (afterGlass)
            return;
    }
    IDirect3DSurface9* const target = stateManagerGetRenderTarget(0);
    target->AddRef();
    stateManagerSetDepthStencilSurface(0);
    const float values[4] = { flat ? 1.0f : 0.0f, dot, scope, follow };
    const float size[4] = { view.params[0], view.params[1], static_cast<float>(view.width) / static_cast<float>(view.height), 0.0f };
    setValue(effect, "GLASSVIEW", values);
    setValue(effect, "GLASSSIZE", size);
    if (!afterGlass)
    {
        setValue(effect, "TEXLAYER0", scene);
        setValue(effect, "TEXLAYER1", g_texture);
        geom::lightManagerSetRenderTargetTexture(0, g_glassWorld);
        drawPass(effect, "OpenBF2GlassKeep");
        keptStage = stage;
        stateManagerSetRenderTarget(0, target);
    }
    else
    {
        setValue(effect, "TEXLAYER0", g_glassWorld);
        setValue(effect, "TEXLAYER1", scene);
        setValue(effect, "TEXLAYER3", g_glassFound[0]);
        geom::lightManagerSetRenderTargetTexture(0, g_glassEdge[0]);
        drawPass(effect, "OpenBF2GlassEdge");
        setValue(effect, "TEXLAYER2", g_glassEdge[0]);
        geom::lightManagerSetRenderTargetTexture(0, g_glassEdge[1]);
        drawPass(effect, "OpenBF2GlassClose");
        geom::lightManagerSetRenderTargetTexture(0, g_glassFound[1]);
        drawPass(effect, "OpenBF2GlassFind");
        std::swap(g_glassFound[0], g_glassFound[1]);
        fresh = false;
        setValue(effect, "TEXLAYER2", g_glassEdge[1]);
        setValue(effect, "TEXLAYER3", g_glassFound[0]);
        stateManagerSetRenderTarget(0, target);
        drawPass(effect, "OpenBF2GlassApply");
    }
    target->Release();
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3" })
        setValue(effect, texture, 0);
}
