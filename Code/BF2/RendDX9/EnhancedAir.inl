// [CHOSEN, not recovered] dx12-enhanced: light that the air bends. Part of EnhancedDepthEffects.cpp, draw thread only.
//   openbf2.gfx.enhanced.bulletWake   the trail of your own bullets (Geom/BulletWakes.cpp)
//   openbf2.gfx.enhanced.groundHeat   the air over warm ground trembles
//   openbf2.gfx.enhanced.heatMirage   hot flat ground far away shows the sky
// One pass over the scene for all three (openbf2_air.fx), before the first person weapon. No pass while there is nothing to draw.
void enhancedDrawAir()
{
    static OptionalEffect file;
    static geom::BulletWakeGpu trails;
    const auto& on = ::bf2gfx11::enhanced::get();
    const float wake = on.bulletWake.load(std::memory_order_relaxed);
    const bool wanted = g_texture && bentWanted();
    geom::bulletWakesPump(wanted && wake > 0.0f);
    if (!wanted || !g_raShaderConstants)
        return;
    ViewValues view;
    FogValues fog;
    if (!readView(view) || !readFog(view, fog))
        return;
    float toSun[4], clear = 0.0f, extent = 0.0f;
    const float warmth = geom::enhancedGroundWarmth(toSun, clear);
    toSun[3] = clear > 0.0f ? 1.0f : 0.0f;                                   // no sun through clouds and none at night
    const float* const c = rendererGetRenderView()->getViewMatrixPtr()->m;  // camera to world: rows right, up, forward, place
    // The air of a map with clouds is damp. A dry one shows the bend and only a trace of drops.
    const int bullets = wake > 0.0f ? geom::bulletWakesConstants(c, view.params + 2, 1.0f - 0.9f * clear, trails) : 0;
    const bool heat = warmth > 0.01f && (on.groundHeat.load(std::memory_order_relaxed) > 0.0f || on.heatMirage.load(std::memory_order_relaxed) > 0.0f);
    EngineTexture* const ground = bullets > 0 || heat ? geom::enhancedGroundShade(extent) : 0;
    if (bullets <= 0 && !(heat && ground))
        return;
    Effect* const effect = file.get("shaders/openbf2_air.fx", "shaders/openbf2_air");
    if (!effect)
        return;

    const EnhancedTimed timed(PassHeatHaze);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    typedef std::chrono::steady_clock Clock;
    static const Clock::time_point start = Clock::now();
    const float seconds = static_cast<float>(std::fmod(std::chrono::duration<double>(Clock::now() - start).count(), 1000.0));
    const float values[4] = { view.m22, view.m32, view.params[2], view.params[3] };
    const float size[4] = { view.params[0], view.params[1], static_cast<float>(bullets), seconds };
    const float power[4] = { wake, on.groundHeat.load(std::memory_order_relaxed), on.heatMirage.load(std::memory_order_relaxed), heat ? warmth : 0.0f };
    const float camera[4] = { c[12], c[13], c[14], geom::enhancedSeaLevel() };
    EngineTexture* const mirage = heat && ground && on.heatMirage.load(std::memory_order_relaxed) > 0.0f ? geom::mapMirageGround(static_cast<int>(extent)) : 0;      // 0 = all ground
    const float place[4] = { ground ? 0.5f / extent : 0.0f, ground ? 1.0f : 0.0f, mirage ? 1.0f : 0.0f, 0.0f };
    float sun[4] = {}, shade[4] = {};
    geom::enhancedFoamLight(sun, shade);
    setValue(effect, "AIRVIEW", values);
    setValue(effect, "AIRSIZE", size);
    setValue(effect, "AIRSTRENGTH", power);
    setValue(effect, "AIRRIGHT", fog.right);
    setValue(effect, "AIRUP", fog.up);
    setValue(effect, "AIRFORWARD", fog.forward);
    setValue(effect, "AIRCAMERA", camera);
    setValue(effect, "AIRGROUND", place);
    setValue(effect, "AIRTOSUN", toSun);
    setValue(effect, "AIRSUN", sun);
    setValue(effect, "AIRSHADE", shade);
    setValue(effect, "AIRPOINT", trails.points);
    setValue(effect, "AIRPOWER", trails.air);
    setValue(effect, "AIRBOX", trails.boxes);
    setValue(effect, "TEXLAYER0", scene);
    setValue(effect, "TEXLAYER1", g_texture);
    setValue(effect, "TEXLAYER2", ground);
    setValue(effect, "TEXLAYER3", mirage);
    drawPass(effect, "OpenBF2Air");
    postProductionPassDone();
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3" })
        setValue(effect, texture, 0);
}
