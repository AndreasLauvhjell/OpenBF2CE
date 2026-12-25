// [CHOSEN, not recovered] See OvergrowthShadowReceiver.h. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
#ifdef BF2_IMAGE_RENDDX9
#include "OvergrowthShadowReceiver.h"
#include "../XpLightManager.h"
#include "../../RendDX9/Ra/RaShader.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../Platform/Gfx11/EnhancedSwitches.h"
#include "../../../RendDX9Abi/Frontier.h"
#include <atomic>
#include <cstring>
#include <string>
#include <vector>

namespace dice { namespace hfe { namespace dx9rend { extern void* g_renderQueues; } } }   // RenderQueues.cpp, the Ra shader table

namespace dice { namespace hfe { namespace geom {

extern LightManager* g_LightManager;

namespace {

// The shader, or null when the stock shader has to stay: getShader never says "not found", it gives the default shader, and distant trees drawn with that one are empty (zip "2005", 2026-12-25).
// The same for a shader that is there but does not compile.
dx9rend::Ra::RaShader* usableShader(dx9rend::Ra::RaShaderTable* table, const char* name)
{
    dx9rend::Ra::RaShader* const shader = dx9rend::Ra::getShader(table, std::string(name), false);
    const bool found = shader && shader != table->defaultShader;
    bool built = false;
    if (found)
    {
        const dx9rend::Ra::RaShaderTableLock lock;          // one build at a time, as in RaShader::begin
        built = (shader->m_built != 0 || shader->slot04()) && shader->m_effect != 0;
    }
    if (built)
        return shader;
    static std::atomic<bool> s_told{false};
    if (!s_told.exchange(true))
        ::renddx9abi::logf("[enhanced shaders] shadowOvergrowth: %s %s, distant trees keep the stock shader", name, found ? "does not build" : "is not in the shader files");
    return 0;
}

} // namespace

bool overgrowthApplyShadow(dx9rend::Ra::RaObjectParameters& op, const Mat4& world, bool trunk, dx9rend::Ra::RaShader*& shader)
{
    if (!::bf2gfx11::enhanced::get().shadowOvergrowth.load(std::memory_order_relaxed) || !g_LightManager)
        return false;
    if (!g_LightManager->getDynamicShadowsEnabled())            // the same gate as retail's terrain draw (FUN_100dbad0, vslot +0xF0)
        return false;
    const std::vector<LightShadowRecord>& records = lightManagerShadowRecords(g_LightManager);   // +0x79C, as FUN_100dbad0
    if (records.empty())
        return false;

    // The shadowed shaders of the zips of 2015 and later. Without them the stock shader stays.
    const char* const name = trunk ? "TrunkOGShadowed" : "LeafOGShadowed";
    // One lookup by name per kind and frame, not per cell. The frame number is the lifetime: no shader is freed while a frame is built.
    struct Found { void* table; unsigned int frame; dx9rend::Ra::RaShader* shader; };
    static thread_local Found s_found[2] = { { 0, 0, 0 }, { 0, 0, 0 } };
    Found& found = s_found[trunk ? 1 : 0];
    const unsigned int frame = dx9rend::rendererFrameOrdinal();
    if (found.table != dx9rend::g_renderQueues || found.frame != frame)
    {
        found.table = dx9rend::g_renderQueues;
        found.frame = frame;
        found.shader = usableShader(static_cast<dx9rend::Ra::RaShaderTable*>(dx9rend::g_renderQueues), name);
    }
    dx9rend::Ra::RaShader* const shadowed = found.shader;
    if (!shadowed)
        return false;

    const LightShadowRecord& caster = records[0]; // first record, as retail's terrain draw (begin pointer of the +0x79C vector)
    Mat4 projection = Mat4::getIdentity();
    projection.fullMult(world, caster.matrices[4]);   // +0x2F8; object * record, the order of retail's FUN_10077a30 call in FUN_100fbcb0
    std::memcpy(op.shadowProjMat.value, projection.m, sizeof(op.shadowProjMat.value));
    Mat4 trapezoid = Mat4::getIdentity();
    trapezoid.fullMult(world, caster.matrices[7]);    // +0x3B8
    std::memcpy(op.shadowTrapMat.value, trapezoid.m, sizeof(op.shadowTrapMat.value));
    shader = shadowed;
    return true;
}

} } } // namespace dice::hfe::geom
#endif
