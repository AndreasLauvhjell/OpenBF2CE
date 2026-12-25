// [CHOSEN, not recovered] Draw runs, see DrawRun.h.
#ifdef BF2_IMAGE_RENDDX9

#include "DrawRun.h"
#include "DrawList.h"
#include "ShaderParameter.h"
#include "Texture.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

#if defined(BF2_GFX_DX11)
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include "RendDX9Base.h"
#include "../Platform/Gfx11/DrawRunApi.h"
#include "../Platform/Gfx11/FastParams.h"
#include "../Platform/Gfx11/Switch.h"
#endif

namespace dice {
namespace hfe {
namespace dx9rend {

void vertexBufferBindStream(void* wrapper, unsigned int stream);   // BufferManager.cpp
void indexBufferBind(void* wrapper);
IDirect3DVertexBuffer9* vertexBufferD3D(void* wrapper);
unsigned int vertexBufferStride(void* wrapper);
IDirect3DIndexBuffer9* indexBufferD3D(void* wrapper);
void rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);   // StateManager.cpp
void rendererCountIndexedDraw(unsigned int primCount);
void rendererCountDraw(unsigned int primCount);
void* shaderParameterTarget(void* parameter);                      // Effect.cpp
void* shaderManagerOnlyCurrentEffect();                            // ShaderManager.cpp
void parameterEffectAndHandle(const void* parameter, void*& effect, const void*& handle);   // FXParameter.cpp
extern void* g_rendererBase;

#if !defined(BF2_GFX_DX11)

int drawRunMode(DrawRunPart) { return 0; }
void drawRunNote(DrawRunPart, DrawRunWhy) {}
void drawRunDetail(const char*, const char*) {}
void drawRunCount(DrawRunPart, unsigned int, unsigned int, unsigned int) {}
bool drawRunFloats(DrawList&, void*, const void*, std::size_t, unsigned int, unsigned int, unsigned int) { return false; }
bool drawRunFloat(DrawList&, void*, float) { return false; }
bool drawRunTexture(DrawList&, void*, const void*, unsigned int) { return false; }
bool drawRunStream(DrawList&, void*, unsigned int) { return false; }
bool drawRunIndices(DrawList&, void*) { return false; }
bool drawRunDraw(DrawList&, unsigned int, unsigned int, int, unsigned int, unsigned int, unsigned int) { return false; }
bool drawRunOpen(unsigned int) { return false; }
DrawRunAnswer drawRunPlain(void* const*, const void* const*, unsigned int, unsigned int, unsigned int, unsigned int) { return DrawRunNormal; }
void drawRunCompare() {}
void drawRunClose() {}

#else

int drawRunMode(DrawRunPart part)
{
    static const int mode = []
    {
        const char* const text = std::getenv("BF2_DX_DRAWRUN");
        return text && ::bf2gfx11::active() ? std::atoi(text) : 0;
    }();
    static const int parts = []
    {
        const char* const text = std::getenv("BF2_DX_DRAWRUNPARTS");
        return text ? std::atoi(text) : 3;
    }();
    return (parts >> part) & 1 ? mode : 0;
}

namespace {

struct Statistics { std::atomic<unsigned long long> sequences{ 0 }, draws{ 0 }, changes{ 0 }, why[DrawRunWhyCount]; };
Statistics& statistics(int part) { static Statistics s[DrawRunParts]; return s[part]; }
// Which value, or which length of a sequence, stood behind a reason. Only filled while the log is on.
struct Details { std::mutex mutex; std::map<std::string, unsigned long long> count; };
Details& details() { static Details* const d = new Details; return *d; }
bool statisticsOn()
{
    static const bool on = []
    {
        const char* const text = std::getenv("BF2_DX_DRAWRUNLOG");
        if (!text || !std::atoi(text))
            return false;
        std::thread([]
        {
            static const char* const kPart[DrawRunParts] = { "lists and HUD", "meshes" };
            static const char* const kWhy[DrawRunWhyCount] = { "too few draws", "other effect kind", "pass", "packet", "parameter", "state or declaration", "layer refused a draw" };
            for (;;)
            {
                std::this_thread::sleep_for(std::chrono::seconds(10));
                for (int part = 0; part < DrawRunParts; ++part)
                {
                    Statistics& s = statistics(part);
                    std::fprintf(stderr, "[DRAWRUN] %s: sequences %llu, draws %llu, as changes %llu; ended or not started:", kPart[part],
                                 s.sequences.exchange(0), s.draws.exchange(0), s.changes.exchange(0));
                    for (int i = 0; i < DrawRunWhyCount; ++i)
                        std::fprintf(stderr, "%s %s %llu", i ? "," : "", kWhy[i], s.why[i].exchange(0));
                    std::fprintf(stderr, "\n");
                }
                std::map<std::string, unsigned long long> count;
                { std::lock_guard<std::mutex> lock(details().mutex); count.swap(details().count); }
                for (const auto& entry : count)
                    std::fprintf(stderr, "[DRAWRUN]   %s: %llu\n", entry.first.c_str(), entry.second);
            }
        }).detach();
        return true;
    }();
    return on;
}

} // anonymous namespace

void drawRunNote(DrawRunPart part, DrawRunWhy why)
{
    if (statisticsOn())
        statistics(part).why[why].fetch_add(1, std::memory_order_relaxed);
}

void drawRunCount(DrawRunPart part, unsigned int sequences, unsigned int draws, unsigned int changes)
{
    if (!statisticsOn())
        return;
    statistics(part).sequences.fetch_add(sequences, std::memory_order_relaxed);
    statistics(part).draws.fetch_add(draws, std::memory_order_relaxed);
    statistics(part).changes.fetch_add(changes, std::memory_order_relaxed);
}

namespace {

// One recorded call; its data follow.
struct Op
{
    enum Kind { Floats, Float, Texture, Stream, Indices, Draw };
    unsigned short kind;
    unsigned short size;        // with the data, in units of 8 bytes
    unsigned int   floats;      // Floats, Float: values the effect takes
    unsigned int   argument;    // Floats, Texture: the count argument of setValue; Stream: the stream
    unsigned int   columns;     // Floats: the value has rows of four floats and the effect takes the first `columns` of each; 0: one float after the other
    void*          object;      // the parameter or the buffer wrapper
};
struct DrawArguments { unsigned int primCount, type; int baseVertex; unsigned int minIndex, numVertices, startIndex; };
struct Head { unsigned int draws, bytes; };     // of the ops that follow

const std::size_t kOpBytes = (sizeof(Op) + 7u) & ~static_cast<std::size_t>(7u);
const void* opData(const Op& op) { return reinterpret_cast<const char*>(&op) + kOpBytes; }

void note(DrawRunWhy why) { drawRunNote(DrawRunLists, why); }
void noteDetail(const std::string& what)
{
    std::lock_guard<std::mutex> lock(details().mutex);
    ++details().count[what];
}
// The recorded value that ended a sequence.
void noteValue(const Op& op)
{
    if (!statisticsOn())
        return;
    static const char* const kKind[] = { "values", "value", "texture", "stream", "index buffer", "draw" };
    std::string what = std::string("ended by ") + kKind[op.kind];
    if (op.kind <= Op::Texture)
    {
        void* effect = 0;
        const void* handle = 0;
        parameterEffectAndHandle(op.object, effect, handle);
        D3DXPARAMETER_DESC desc = {};
        if (effect && handle && SUCCEEDED(static_cast<ID3DXEffect*>(effect)->GetParameterDesc(reinterpret_cast<D3DXHANDLE>(const_cast<void*>(handle)), &desc)) && desc.Name)
            what += std::string(" of ") + desc.Name;
        if (op.kind == Op::Texture)
        {
            const void* texture;
            std::memcpy(&texture, opData(op), sizeof(texture));
            if (!texture || !static_cast<const EngineTexture*>(texture)->baseTexture)
                what += " (none)";
        }
    }
    noteDetail(what);
}

} // anonymous namespace
void drawRunDetail(const char* what, const char* name)
{
    if (statisticsOn())
        noteDetail(std::string(what) + (name ? name : "?"));
}
namespace {

// The recorded call the way it always was.
void playNormal(const Op& op)
{
    switch (op.kind)
    {
    case Op::Floats:  static_cast<ParameterOwner*>(op.object)->setValue(opData(op), op.argument); break;
    case Op::Float:   { float value; std::memcpy(&value, opData(op), sizeof(value)); static_cast<ParameterOwner*>(op.object)->setFloat(value); break; }
    case Op::Texture: { const void* texture; std::memcpy(&texture, opData(op), sizeof(texture)); static_cast<ParameterOwner*>(op.object)->setValue(texture, op.argument); break; }
    case Op::Stream:  vertexBufferBindStream(op.object, op.argument); break;
    case Op::Indices: indexBufferBind(op.object); break;
    case Op::Draw:
    {
        const DrawArguments& d = *static_cast<const DrawArguments*>(opData(op));
        rendererDrawIndexedPrimitive(d.primCount, d.type, d.baseVertex, d.minIndex, d.numVertices, d.startIndex);
        break;
    }
    }
}

// Where a parameter goes in one pass, asked once per thread and pass plan.
struct KnownParameter
{
    const void* parameter = 0;
    unsigned long long pass = 0;
    bool usable = false;
    bf2fastparams::RunParameter where;
};

class Player
{
public:
    // The recorded calls behind a Head.
    void run(const Head& head)
    {
        const char* at = reinterpret_cast<const char*>(&head) + sizeof(Head);
        const char* const end = at + head.bytes;
        unsigned int left = head.draws;
        const bool enough = left >= 3;
        drawRunCount(DrawRunLists, 1, left, 0);
        if (!enough)
            note(DrawRunShort);
        if (statisticsOn())
            noteDetail("sequence of " + std::string(left < 3 ? "1-2" : left < 10 ? "3-9" : left < 30 ? "10-29" : "30 or more") + " draws");
        bool open = false;
        bool refused = !enough;         // this effect or pass takes no runs: not asked again for this sequence
        for (; at != end; at += static_cast<const Op*>(static_cast<const void*>(at))->size * 8u)
        {
            const Op& op = *static_cast<const Op*>(static_cast<const void*>(at));
            if (op.kind != Op::Draw)
            {
                if (!open)
                    playNormal(op);
                else if (!change(op))
                {
                    note(DrawRunParameter);
                    noteValue(op);
                    close();
                    open = false;
                    playNormal(op);
                }
                continue;
            }
            --left;
            if (open && left && draw(*static_cast<const DrawArguments*>(opData(op)), true))
            {
                if (drawRunMode() == 2)
                {
                    flushValues();
                    playNormal(op);
                    m_recorder->runCompare();
                }
                continue;
            }
            if (open)
            {
                if (left)
                    note(DrawRunLayer);
                close();
                open = false;
            }
            playNormal(op);
            open = !refused && left >= 2 && begin(left, refused);
        }
    }

    // The same for draws that are not recorded (drawRunOpen ... drawRunClose).
    bool open(unsigned int draws)
    {
        drawRunCount(DrawRunLists, 1, draws + 1, 0);
        bool refused = false;
        return begin(draws, refused);
    }
    DrawRunAnswer plain(void* const* parameters, const void* const* textures, unsigned int count, const DrawArguments& d)
    {
        bool taken = count <= kDirect;
        for (unsigned int i = 0; taken && i < count; ++i)
        {
            void* const target = shaderParameterTarget(parameters[i]);
            Op& op = *static_cast<Op*>(static_cast<void*>(m_direct[i]));
            if (m_values > i && m_value[i] == &op && op.object != target)
                taken = false;          // another parameter in this place: its last value is not in the effect yet
            else
            {
                op = Op();
                op.kind = Op::Texture;
                op.object = target;
                std::memcpy(m_direct[i] + kOpBytes, &textures[i], sizeof(textures[i]));
                taken = target && change(op);
            }
        }
        if (!taken || !draw(d, false))
        {
            note(taken ? DrawRunLayer : DrawRunParameter);
            close();
            return DrawRunNormal;
        }
        return drawRunMode() == 2 ? DrawRunCheck : DrawRunDone;
    }
    void compare() { m_recorder->runCompare(); }
    void close() { flushValues(); }

private:
    // After a normal draw: can the next ones be changes to it?
    bool begin(unsigned int left, bool& refused)
    {
        ID3DXEffect* const effect = static_cast<ID3DXEffect*>(shaderManagerOnlyCurrentEffect());
        void* api = 0;
        if (!effect || FAILED(effect->QueryInterface(*reinterpret_cast<const IID*>(bf2fastparams::kIid), &api)) || !api)
        {
            refused = true;
            note(DrawRunNoEffect);
            return false;
        }
        effect->Release();              // the same object: the pass that is open keeps it alive
        m_effect = effect;
        m_api = static_cast<bf2fastparams::Api*>(api);
        if (!m_api->runLayout(m_layout))
        {
            refused = true;
            note(DrawRunPass);
            return false;
        }
        m_recorder = ::bf2gfx11::drawRunRecorder(static_cast<RendDX9Base*>(g_rendererBase)->device);
        unsigned int size[2] = { 0, 0 };
        if (!m_recorder || !m_recorder->runOpen(left, drawRunMode() == 2, m_layout.shader, m_block, size) || (m_layout.bytes[0] && size[0] != m_layout.bytes[0]) || (m_layout.bytes[1] && size[1] != m_layout.bytes[1]))
        {
            refused = true;
            note(DrawRunPacket);
            return false;
        }
        m_values = 0;
        m_next = bf2drawrun::Draw();
        m_own[0] = m_own[1] = 0;
        std::memset(m_texture, 0, sizeof(m_texture));
        return true;
    }

    const KnownParameter& known(void* parameter)
    {
        static thread_local KnownParameter table[128];
        KnownParameter& k = table[((reinterpret_cast<std::uintptr_t>(parameter) >> 4) ^ (m_layout.pass * 37u)) & 127u];
        if (k.parameter != parameter || k.pass != m_layout.pass)
        {
            void* effect = 0;
            const void* handle = 0;
            parameterEffectAndHandle(parameter, effect, handle);
            k.parameter = parameter;
            k.pass = m_layout.pass;
            k.usable = effect == m_effect && handle && m_api->runParameter(handle, k.where);
        }
        return k;
    }

    // Puts a parameter, stream or index buffer into the next record. False: it has to go the normal way.
    bool change(const Op& op)
    {
        switch (op.kind)
        {
        case Op::Floats:
        case Op::Float:
        {
            const KnownParameter& k = known(op.object);
            if (!k.usable || k.where.texture || !remember(op))
                return false;
            const unsigned char* values = static_cast<const unsigned char*>(opData(op));
            float packed[16];
            if (op.columns)
            {
                const float* const rows = static_cast<const float*>(opData(op));
                for (unsigned int i = 0; i < op.floats; ++i)
                    packed[i] = rows[i / op.columns * 4u + i % op.columns];
                values = reinterpret_cast<const unsigned char*>(packed);
            }
            for (unsigned int i = 0; i < k.where.places; ++i)
            {
                const bf2fastparams::RunParameter::Place& p = k.where.place[i];
                if (p.from >= op.floats)
                    continue;
                const unsigned int floats = op.floats - p.from < p.floats ? op.floats - p.from : p.floats;
                if (!std::memcmp(m_block[p.pixel] + p.byteOffset, values + p.from * 4u, floats * 4u))
                    continue;
                if (!m_own[p.pixel])    // the block of the draw before stays as it is
                {
                    m_own[p.pixel] = m_recorder->runMemory(m_layout.bytes[p.pixel], !p.pixel);
                    std::memcpy(m_own[p.pixel], m_block[p.pixel], m_layout.bytes[p.pixel]);
                    m_block[p.pixel] = m_own[p.pixel];
                }
                std::memcpy(m_own[p.pixel] + p.byteOffset, values + p.from * 4u, floats * 4u);
            }
            return true;
        }
        case Op::Texture:
        {
            const KnownParameter& k = known(op.object);
            const void* wrapper;
            std::memcpy(&wrapper, opData(op), sizeof(wrapper));
            IDirect3DBaseTexture9* const texture = wrapper ? static_cast<const EngineTexture*>(wrapper)->baseTexture : 0;
            // No texture: the effect leaves the stage alone, or clears it (BF2_DX_OLDNULLTEX): the normal path knows.
            if (!k.usable || !k.where.texture || !texture || !remember(op))
                return false;
            for (unsigned int i = 0; i < k.where.stages; ++i)
            {
                const unsigned int stage = k.where.stage[i];
                if (m_texture[stage] == texture)
                    continue;
                m_texture[stage] = texture;
                unsigned int slot = 0;
                while (slot < m_next.textures && m_next.texture[slot].stage != stage)
                    ++slot;
                if (slot == bf2drawrun::kMaxTextures)
                    return false;
                m_next.texture[slot].stage = stage;
                m_next.texture[slot].texture = texture;
                if (slot == m_next.textures)
                    ++m_next.textures;
            }
            return true;
        }
        case Op::Stream:
        {
            if (!remember(op))
                return false;
            unsigned int slot = 0;
            while (slot < m_next.streams && m_next.stream[slot].stream != op.argument)
                ++slot;
            if (slot == bf2drawrun::kMaxStreams)
                return false;
            m_next.stream[slot].stream = op.argument;
            m_next.stream[slot].buffer = vertexBufferD3D(op.object);
            m_next.stream[slot].offset = 0;
            m_next.stream[slot].stride = vertexBufferStride(op.object);
            if (slot == m_next.streams)
                ++m_next.streams;
            return true;
        }
        case Op::Indices:
            if (!remember(op))
                return false;
            m_next.indices = indexBufferD3D(op.object);
            return m_next.indices != 0;
        }
        return false;
    }

    bool draw(const DrawArguments& d, bool indexed)
    {
        m_next.indexed = indexed;
        m_next.block[0] = m_own[0];
        m_next.block[1] = m_own[1];
        m_next.type = d.type;
        m_next.primitives = d.primCount;
        m_next.start = d.startIndex;
        m_next.base = d.baseVertex;
        if (!m_recorder->runDraw(m_next))
            return false;
        m_next.textures = m_next.streams = 0;
        m_next.indices = 0;
        m_own[0] = m_own[1] = 0;
        if (drawRunMode() != 2)
        {
            if (indexed)
                rendererCountIndexedDraw(d.primCount);
            else
                rendererCountDraw(d.primCount);
            drawRunCount(DrawRunLists, 0, 0, 1);
        }
        return true;
    }

    // The last call for each parameter, stream and the index buffer: the effect and the StateManager have not seen them yet.
    bool remember(const Op& op)
    {
        for (unsigned int i = 0; i < m_values; ++i)
        {
            const Op& known = *m_value[i];
            if (known.kind == Op::Stream ? op.kind == Op::Stream && known.argument == op.argument
                : known.kind == Op::Indices ? op.kind == Op::Indices
                : op.kind != Op::Stream && op.kind != Op::Indices && known.object == op.object)
            {
                m_value[i] = &op;
                return true;
            }
        }
        if (m_values == kMostValues)
            return false;
        m_value[m_values++] = &op;
        return true;
    }
    void flushValues()
    {
        for (unsigned int i = 0; i < m_values; ++i)
            playNormal(*m_value[i]);
        m_values = 0;
    }

    static const unsigned int kMostValues = 32;
    static const unsigned int kDirect = 2;
    ID3DXEffect*               m_effect = 0;
    bf2fastparams::Api*        m_api = 0;
    bf2fastparams::RunLayout   m_layout;
    bf2drawrun::Recorder*      m_recorder = 0;
    const unsigned char*       m_block[2] = { 0, 0 };    // the constants as the next draw has them
    unsigned char*             m_own[2] = { 0, 0 };      // the same when this draw changed them
    IDirect3DBaseTexture9*     m_texture[16] = {};       // the last texture a record put on a stage
    bf2drawrun::Draw           m_next;
    const Op*                  m_value[kMostValues];
    unsigned int               m_values = 0;
    alignas(8) unsigned char   m_direct[kDirect][kOpBytes + sizeof(void*)];   // the values of drawRunPlain
};
Player& directPlayer() { static thread_local Player player; return player; }

void play(const void* arguments) { Player().run(*static_cast<const Head*>(arguments)); }

// Room for an op at the end of the list: behind the last one when nothing else was recorded since, else in a new call.
Op* record(DrawList& list, Op::Kind kind, void* object, std::size_t dataBytes)
{
    const std::size_t size = kOpBytes + ((dataBytes + 7u) & ~static_cast<std::size_t>(7u));
    void* opened = 0;
    void* room = list.extend(size, opened);
    if (!room)
    {
        opened = list.addOpen(&play, sizeof(Head) + size);
        Head* const head = static_cast<Head*>(opened);
        head->draws = 0;
        head->bytes = 0;
        room = head + 1;
    }
    Head* const head = static_cast<Head*>(opened);
    head->bytes += static_cast<unsigned int>(size);
    if (kind == Op::Draw)
        ++head->draws;
    Op* const op = static_cast<Op*>(room);
    op->kind = static_cast<unsigned short>(kind);
    op->size = static_cast<unsigned short>(size / 8u);
    op->floats = op->argument = op->columns = 0;
    op->object = object;
    return op;
}
void* recordData(Op* op) { return reinterpret_cast<char*>(op) + kOpBytes; }

} // anonymous namespace

bool drawRunFloats(DrawList& list, void* parameter, const void* data, std::size_t bytes, unsigned int floats, unsigned int count, unsigned int columns)
{
    if (!drawRunMode())
        return false;
    Op* const op = record(list, Op::Floats, parameter, bytes);
    op->floats = floats;
    op->argument = count;
    op->columns = columns;
    std::memcpy(recordData(op), data, bytes);
    return true;
}

bool drawRunFloat(DrawList& list, void* parameter, float value)
{
    if (!drawRunMode())
        return false;
    Op* const op = record(list, Op::Float, parameter, sizeof(value));
    op->floats = 1;
    std::memcpy(recordData(op), &value, sizeof(value));
    return true;
}

bool drawRunTexture(DrawList& list, void* parameter, const void* texture, unsigned int count)
{
    if (!drawRunMode())
        return false;
    Op* const op = record(list, Op::Texture, parameter, sizeof(texture));
    op->argument = count;
    std::memcpy(recordData(op), &texture, sizeof(texture));
    return true;
}

bool drawRunStream(DrawList& list, void* vertexBuffer, unsigned int stream)
{
    if (!drawRunMode())
        return false;
    record(list, Op::Stream, vertexBuffer, 0)->argument = stream;
    return true;
}

bool drawRunIndices(DrawList& list, void* indexBuffer)
{
    if (!drawRunMode())
        return false;
    record(list, Op::Indices, indexBuffer, 0);
    return true;
}

bool drawRunDraw(DrawList& list, unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex)
{
    if (!drawRunMode())
        return false;
    const DrawArguments d = { primCount, type, baseVertex, minIndex, numVertices, startIndex };
    std::memcpy(recordData(record(list, Op::Draw, 0, sizeof(d))), &d, sizeof(d));
    return true;
}

bool drawRunOpen(unsigned int draws) { return drawRunMode() && draws && directPlayer().open(draws); }
DrawRunAnswer drawRunPlain(void* const* parameters, const void* const* textures, unsigned int count, unsigned int primCount, unsigned int type, unsigned int startVertex)
{
    const DrawArguments d = { primCount, type, 0, 0, 0, startVertex };
    return directPlayer().plain(parameters, textures, count, d);
}
void drawRunCompare() { directPlayer().compare(); }
void drawRunClose() { directPlayer().close(); }

#endif // BF2_GFX_DX11

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
