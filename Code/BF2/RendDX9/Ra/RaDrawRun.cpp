// [CHOSEN, not recovered] See RaDrawRun.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/ThunkAbi.h"
#include "RaDrawRun.h"
#include "RaDirect.h"

#include <cstring>

#if defined(BF2_GFX_DX11)
#include "../RendDX9Base.h"
#include "../../Platform/Gfx11/DrawRunApi.h"
#include "../../Platform/Gfx11/FastParams.h"
#endif

namespace dice {
namespace hfe {
namespace dx9rend {

void* stateManagerCurrent();                                        // StateManager.cpp
#if defined(BF2_GFX_DX11)
bool stateManagerRunChanges(bf2drawrun::Draw& changes);             // StateManager.cpp
IDirect3DBaseTexture9* stateManagerDeviceTexture(unsigned int stage);
#endif
void* shaderManagerOnlyRaEffect();                                  // ShaderManager.cpp
extern void* g_rendererBase;

namespace Ra {

#if !defined(BF2_GFX_DX11)

bool raRunRecording() { return false; }
void raRunFloats(RaDirectBinding*, RaRunLayout, const float*, unsigned int) {}
void raRunUnchanged(RaDirectBinding*, const void*, unsigned int) {}
void raRunTexture(unsigned int, IDirect3DBaseTexture9*) {}
void raRunEffectTexture(RaDirectBinding*, IDirect3DBaseTexture9*) {}
bool raDrawRunOpen(RaTechniqueBindings*, unsigned int) { return false; }
void raDrawRunBegin() {}
DrawRunAnswer raDrawRunEnd(unsigned int, unsigned int, int, unsigned int) { return DrawRunNormal; }
bool raDrawRunCompare() { return true; }
void raDrawRunClose() {}
void raDrawRunNewPass() {}

#else

namespace {

thread_local bool t_recording = false;      // one entry is being applied

class MeshRun
{
public:
    bool open(RaTechniqueBindings* bindings, unsigned int entries)
    {
        if (m_barren >= kBarren)
            return false;
        drawRunCount(DrawRunMeshes, 1, 0, 0);
        if (!bindings->api || bindings->registers || shaderManagerOnlyRaEffect() != bindings->effect)
            return refuse(DrawRunNoEffect, kBarren);
        m_api = bindings->api;
        if (!m_api->runLayout(m_layout))
            return refuse(DrawRunPass, kBarren);
        m_recorder = ::bf2gfx11::drawRunRecorder(static_cast<RendDX9Base*>(g_rendererBase)->device);
        unsigned int size[2] = { 0, 0 };
        if (!m_recorder || !m_recorder->runOpen(entries, drawRunMode(DrawRunMeshes) == 2, m_layout.shader, m_block, size)
            || (m_layout.bytes[0] && size[0] != m_layout.bytes[0]) || (m_layout.bytes[1] && size[1] != m_layout.bytes[1]))
            return refuse(DrawRunPacket, m_barren + 1);
        if (!++m_serial)
            ++m_serial;             // 0 is a binding no run has written
        m_next = bf2drawrun::Draw();
        m_own[0] = m_own[1] = 0;
        m_stages = m_streams = 0;
        m_indices = 0;
        m_taken = 0;
        return true;
    }

    void begin()
    {
        m_refused = false;
        t_recording = true;
    }

    DrawRunAnswer end(unsigned int primitives, unsigned int type, int baseVertex, unsigned int startIndex)
    {
        t_recording = false;
        const bool check = drawRunMode(DrawRunMeshes) == 2;
        if (m_refused)
            return stop(DrawRunParameter);
        bf2drawrun::Draw changes;
        if (!stateManagerRunChanges(changes))
            return stop(DrawRunState);
        if (!addBuffers(changes))
            return stop(DrawRunLayer);
        m_drawn = primitives != 0;
        if (m_drawn)
        {
            m_next.indexed = true;
            m_next.block[0] = m_own[0];
            m_next.block[1] = m_own[1];
            m_next.type = type;
            m_next.primitives = primitives;
            m_next.start = startIndex;
            m_next.base = baseVertex;
            if (!m_recorder->runDraw(m_next))
                return stop(DrawRunLayer);
            m_next.textures = m_next.streams = 0;
            m_next.indices = 0;
            m_own[0] = m_own[1] = 0;
            ++m_taken;
        }
        drawRunCount(DrawRunMeshes, 0, m_drawn ? 1 : 0, m_drawn ? 1 : 0);
        return check ? DrawRunCheck : DrawRunDone;
    }

    bool compare() { return !m_drawn || m_recorder->runCompare(); }

    // The texture stages as the last entry left them. The buffers wait in the state manager already.
    void close()
    {
        for (unsigned int i = 0; i < m_stages; ++i)
            if (!m_ofEffect[m_stage[i]])        // the effect holds the texture of the first entry, and so does the state manager
                static_cast<ID3DXEffectStateManager*>(stateManagerCurrent())->SetTexture(m_stage[i], m_texture[m_stage[i]]);
        m_stages = 0;
        m_barren = m_taken ? 0 : m_barren + 1;
    }

    // A pass where run after run took nothing, or that takes no runs at all, is not asked again until the next one opens.
    void newPass() { m_barren = 0; }

    void floats(RaDirectBinding* b, RaRunLayout layout, const float* values, unsigned int count)
    {
        if (m_refused || b->kind == RaDirectBinding::Unused)
            return;
        RaRunTarget& t = b->run;
        if (t.written != m_serial && holds(b, values, count * 4u))
            return;                 // as in the draw the run started with
        if (layout == RaRunMisfit || b->kind != RaDirectBinding::Effect)
        {
            drawRunDetail(layout == RaRunMisfit ? "mesh: size of the value of " : "mesh: registers of ", b->desc.Name);
            m_refused = true;
            return;
        }
        const bool rows = layout == RaRunRows;
        if (t.pass != m_layout.pass || t.rows != rows)
            place(b, rows);
        if (!t.usable)
        {
            drawRunDetail("mesh: no direct place for ", b->desc.Name);
            m_refused = true;
            return;
        }
        const size_t ranges = t.ranges.size();
        for (size_t i = 0; i < ranges; ++i)
        {
            const RaRunTarget::Range& r = t.ranges[i];
            if (r.straight)
            {
                if (r.first < count)
                    put(r.pixel, r.byteOffset, values + r.first, count - r.first < r.count ? count - r.first : r.count);
                continue;
            }
            const unsigned short* const from = &t.from[r.first];
            float made[64];
            for (unsigned int done = 0; done < r.count; )
            {
                const unsigned int most = r.count - done < 64u ? r.count - done : 64u;
                unsigned int n = 0;
                for (; n < most && from[done + n] < count; ++n)
                    made[n] = values[from[done + n]];
                if (n)
                    put(r.pixel, r.byteOffset + done * 4u, made, n);
                done += n < most ? n + 1u : n;      // a word the caller does not bring keeps what it holds, as in the effect
            }
        }
        t.written = m_serial;
    }

    void unchanged(RaDirectBinding* b, const void* data, unsigned int bytes)
    {
        if (!m_refused && b->kind != RaDirectBinding::Unused && !holds(b, data, bytes))
        {
            drawRunDetail(b->desc.Type == D3DXPT_TEXTURE || b->desc.Type == D3DXPT_TEXTURE2D ? "mesh: texture without a stage: " : "mesh: another value of ", b->desc.Name);
            m_refused = true;
        }
    }

    void effectTexture(RaDirectBinding* b, IDirect3DBaseTexture9* value)
    {
        if (m_refused || b->kind == RaDirectBinding::Unused)
            return;
        RaRunTarget& t = b->run;
        if (t.stagePass != m_layout.pass)
        {
            t.stagePass = m_layout.pass;
            t.stageCount = 0;
            bf2fastparams::RunParameter where;
            t.stagesKnown = m_api->runParameter(b->handle, where) && where.texture;
            if (t.stagesKnown)
                for (; t.stageCount < where.stages; ++t.stageCount)
                    t.stage[t.stageCount] = where.stage[t.stageCount];
        }
        if (!value || !t.stagesKnown)       // the effect leaves the stage alone for no texture
        {
            unchanged(b, &value, sizeof(value));
            return;
        }
        for (unsigned int i = 0; i < t.stageCount; ++i)
            texture(t.stage[i], value, true);
    }

    void texture(unsigned int stage, IDirect3DBaseTexture9* texture, bool ofEffect)
    {
        if (m_refused)
            return;
        if (stage >= kStages)
        {
            m_refused = true;
            return;
        }
        unsigned int known = 0;
        while (known < m_stages && m_stage[known] != stage)
            ++known;
        if (known == m_stages)
        {
            m_stage[m_stages++] = stage;
            m_ofEffect[stage] = ofEffect;
            m_texture[stage] = stateManagerDeviceTexture(stage);        // what the first entry drew with
        }
        if (m_texture[stage] == texture)
            return;
        m_texture[stage] = texture;
        unsigned int slot = 0;
        while (slot < m_next.textures && m_next.texture[slot].stage != stage)
            ++slot;
        if (slot == bf2drawrun::kMaxTextures)
        {
            m_refused = true;
            return;
        }
        m_next.texture[slot].stage = stage;
        m_next.texture[slot].texture = texture;
        if (slot == m_next.textures)
            ++m_next.textures;
    }

private:
    bool refuse(DrawRunWhy why, unsigned int barren)
    {
        drawRunNote(DrawRunMeshes, why);
        m_barren = barren;
        return false;
    }
    DrawRunAnswer stop(DrawRunWhy why)
    {
        drawRunNote(DrawRunMeshes, why);
        close();
        return DrawRunNormal;
    }

    static bool holds(const RaDirectBinding* b, const void* data, unsigned int bytes)
    {
        return b->lastValid && b->last.size() == bytes && (!bytes || std::memcmp(&b->last[0], data, bytes) == 0);
    }

    void place(RaDirectBinding* b, bool rows)
    {
        static thread_local std::vector<bf2fastparams::RunWord> s_words(4096);
        RaRunTarget& t = b->run;
        t.pass = m_layout.pass;
        t.rows = rows;
        t.ranges.clear();
        t.from.clear();
        const int count = m_api->runWords(b->handle, rows, &s_words[0], static_cast<unsigned int>(s_words.size()));
        t.usable = count >= 0;
        for (int i = 0; i < count; ++i)
        {
            const bf2fastparams::RunWord& w = s_words[static_cast<size_t>(i)];
            const bool joins = !t.ranges.empty() && t.ranges.back().pixel == w.pixel && t.ranges.back().byteOffset + t.ranges.back().count * 4u == w.byteOffset;
            if (!joins)
            {
                const RaRunTarget::Range fresh = { w.pixel, w.byteOffset, 0, static_cast<unsigned int>(t.from.size()), true };
                t.ranges.push_back(fresh);
            }
            RaRunTarget::Range& r = t.ranges.back();
            if (r.count && w.from != t.from.back() + 1)
                r.straight = false;
            t.from.push_back(w.from);
            ++r.count;
        }
        for (size_t i = 0; i < t.ranges.size(); ++i)
            if (t.ranges[i].straight)
                t.ranges[i].first = t.from[t.ranges[i].first];      // the first float itself: `from` is not read for it
    }

    void put(unsigned int pixel, unsigned int byteOffset, const float* values, unsigned int count)
    {
        if (!std::memcmp(m_block[pixel] + byteOffset, values, count * 4u))
            return;
        if (!m_own[pixel])          // the block of the draw before stays as it is
        {
            m_own[pixel] = m_recorder->runMemory(m_layout.bytes[pixel], !pixel);
            std::memcpy(m_own[pixel], m_block[pixel], m_layout.bytes[pixel]);
            m_block[pixel] = m_own[pixel];
        }
        std::memcpy(m_own[pixel] + byteOffset, values, count * 4u);
    }

    // The state manager answers with everything that waits since the first entry: only what differs from the record before goes into this one.
    bool addBuffers(const bf2drawrun::Draw& changes)
    {
        for (unsigned int i = 0; i < changes.streams; ++i)
        {
            const bf2drawrun::Draw::Stream& s = changes.stream[i];
            unsigned int known = 0;
            while (known < m_streams && m_stream[known].stream != s.stream)
                ++known;
            if (known == bf2drawrun::kMaxStreams)
                return false;
            if (known == m_streams)
                ++m_streams;
            else if (m_stream[known].buffer == s.buffer && m_stream[known].offset == s.offset && m_stream[known].stride == s.stride)
                continue;
            m_stream[known] = s;
            unsigned int slot = 0;
            while (slot < m_next.streams && m_next.stream[slot].stream != s.stream)
                ++slot;
            if (slot == bf2drawrun::kMaxStreams)
                return false;
            m_next.stream[slot] = s;
            if (slot == m_next.streams)
                ++m_next.streams;
        }
        if (changes.indices && changes.indices != m_indices)
            m_next.indices = m_indices = changes.indices;
        return true;
    }

    static const unsigned int kStages = 16;
    static const unsigned int kBarren = 4;
    bf2fastparams::Api*         m_api = 0;
    bf2fastparams::RunLayout    m_layout;
    bf2drawrun::Recorder*       m_recorder = 0;
    unsigned int                m_serial = 0;
    bool                        m_refused = false;
    bool                        m_drawn = false;
    unsigned int                m_taken = 0;            // draws of this run
    unsigned int                m_barren = 0;           // runs of this pass, one after the other, that took none
    const unsigned char*        m_block[2] = { 0, 0 };  // the constants as the next draw has them
    unsigned char*              m_own[2] = { 0, 0 };    // the same when this draw changed them
    unsigned int                m_stages = 0;
    unsigned int                m_stage[kStages] = {};
    IDirect3DBaseTexture9*      m_texture[kStages] = {};
    bool                        m_ofEffect[kStages] = {};
    unsigned int                m_streams = 0;
    bf2drawrun::Draw::Stream    m_stream[bf2drawrun::kMaxStreams] = {};
    IDirect3DIndexBuffer9*      m_indices = 0;
    bf2drawrun::Draw            m_next;
};
MeshRun& meshRun() { static thread_local MeshRun run; return run; }

} // anonymous namespace

bool raRunRecording() { return t_recording; }
void raRunFloats(RaDirectBinding* binding, RaRunLayout layout, const float* values, unsigned int count) { meshRun().floats(binding, layout, values, count); }
void raRunUnchanged(RaDirectBinding* binding, const void* data, unsigned int bytes) { meshRun().unchanged(binding, data, bytes); }
void raRunTexture(unsigned int stage, IDirect3DBaseTexture9* texture) { meshRun().texture(stage, texture, false); }
void raRunEffectTexture(RaDirectBinding* binding, IDirect3DBaseTexture9* texture) { meshRun().effectTexture(binding, texture); }

bool raDrawRunOpen(RaTechniqueBindings* bindings, unsigned int entries)
{
    drawRunCount(DrawRunMeshes, 0, 1, 0);
    if (entries)
        return meshRun().open(bindings, entries);
    drawRunNote(DrawRunMeshes, DrawRunShort);
    return false;
}
void raDrawRunBegin() { meshRun().begin(); }
DrawRunAnswer raDrawRunEnd(unsigned int primitives, unsigned int type, int baseVertex, unsigned int startIndex) { return meshRun().end(primitives, type, baseVertex, startIndex); }
bool raDrawRunCompare() { return meshRun().compare(); }
void raDrawRunClose() { meshRun().close(); }
void raDrawRunNewPass() { meshRun().newPass(); }

#endif // BF2_GFX_DX11

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
