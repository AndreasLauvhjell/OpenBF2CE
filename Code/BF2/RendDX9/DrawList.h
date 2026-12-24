// [CHOSEN, not recovered] A list of renderer calls with their values (openbf2.mt.shadowList).
//
// While a thread records, the renderer wrappers (states, targets, effects, shader parameters, buffers, draws) do not touch the
// device: they put the call and a copy of its data on the list. The draw thread plays the list later, in the same order. So code
// that asks live game objects can run where those objects belong, and only finished values cross to the draw. The same list is
// what a DX11 deferred context would take.
//
// A wrapper declares a plain struct with the arguments and a static run(const void*), and calls drawListAdd.
// Buffers, textures and effects are kept as pointers: what frees them waits for the draw first.
#ifndef BF2_RENDDX9_DRAWLIST_H
#define BF2_RENDDX9_DRAWLIST_H

#include <cstddef>
#include <cstring>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

// [TEMP] DX11/DX12 layer probe (Platform/Gfx11/d9): how many draws run while a DrawList plays. One counter per thread.
inline int& drawListPlayDepth() { static thread_local int depth = 0; return depth; }

class DrawList
{
public:
    typedef void (*Run)(const void* arguments);

    DrawList() : m_chunk(0), m_calls(0), m_open(0), m_clears(0) {}

    void clear()
    {
        for (Chunk& chunk : m_chunks)
            chunk.used = 0;
        m_chunk = 0;
        m_calls = 0;
        m_open = 0;
        ++m_clears;
    }
    unsigned int clears() const { return m_clears; }
    bool empty() const       { return m_calls == 0; }
    unsigned int calls() const { return m_calls; }
    std::size_t  bytes() const
    {
        std::size_t sum = 0;
        for (const Chunk& chunk : m_chunks)
            sum += chunk.used;
        return sum;
    }

    /// Room for one call. The memory stays where it is until clear(), so a recorded buffer lock may be filled after later calls.
    void* add(Run run, std::size_t size)
    {
        m_open = 0;
        const std::size_t whole = (sizeof(Head) + size + 7u) & ~static_cast<std::size_t>(7u);
        while (m_chunk < m_chunks.size() && m_chunks[m_chunk].used + whole > m_chunks[m_chunk].data.size() * sizeof(double))
            ++m_chunk;
        if (m_chunk == m_chunks.size())
        {
            m_chunks.push_back(Chunk());
            m_chunks.back().data.resize((whole > kChunkBytes ? whole : kChunkBytes) / sizeof(double));
        }
        Chunk& chunk = m_chunks[m_chunk];
        Head* const head = reinterpret_cast<Head*>(reinterpret_cast<char*>(chunk.data.data()) + chunk.used);
        head->run = run;
        head->size = whole;
        chunk.used += whole;
        ++m_calls;
        return head + 1;
    }

    /// Gives back memory of the last call: it needs only `size` bytes. Nothing happens when another call follows it.
    void shrink(void* call, std::size_t size)
    {
        Head* const head = static_cast<Head*>(call) - 1;
        Chunk& chunk = m_chunks[m_chunk];
        const std::size_t whole = (sizeof(Head) + size + 7u) & ~static_cast<std::size_t>(7u);
        if (whole >= head->size || reinterpret_cast<char*>(head) + head->size != reinterpret_cast<char*>(chunk.data.data()) + chunk.used)
            return;
        chunk.used -= head->size - whole;
        head->size = whole;
        m_open = 0;
    }

    /// Room for `size` bytes (a multiple of 8) behind the last call when that call was opened by addOpen and nothing was added since; else null. `opened` gets what addOpen returned.
    /// DrawRun.cpp keeps the calls that differ only in a few values in one such call.
    void* extend(std::size_t size, void*& opened)
    {
        if (!m_open || m_chunks[m_chunk].used + size > m_chunks[m_chunk].data.size() * sizeof(double))
            return 0;
        Chunk& chunk = m_chunks[m_chunk];
        void* const room = reinterpret_cast<char*>(chunk.data.data()) + chunk.used;
        chunk.used += size;
        m_open->size += size;
        ++m_calls;
        opened = m_open + 1;
        return room;
    }
    /// add() for a call that may grow (extend) until the next call is added.
    void* addOpen(Run run, std::size_t size)
    {
        void* const memory = add(run, size);
        m_open = static_cast<Head*>(memory) - 1;
        return memory;
    }

    void play() const
    {
        struct Depth { Depth() { ++drawListPlayDepth(); } ~Depth() { --drawListPlayDepth(); } } depth;
        for (const Chunk& chunk : m_chunks)
        {
            const char* at = reinterpret_cast<const char*>(chunk.data.data());
            const char* const end = at + chunk.used;
            while (at != end)
            {
                const Head* const head = reinterpret_cast<const Head*>(at);
                head->run(head + 1);
                at += head->size;
            }
        }
    }

private:
    static const std::size_t kChunkBytes = 256 * 1024;
    struct Head
    {
        Run         run;
        std::size_t size;
    };
    struct Chunk
    {
        Chunk() : used(0) {}
        std::vector<double> data;       // aligned storage, kept for reuse; a move keeps its address
        std::size_t         used;
    };
    std::vector<Chunk> m_chunks;
    std::size_t        m_chunk;         // filled now
    unsigned int       m_calls;
    Head*              m_open;          // the last call while it may still grow
    unsigned int       m_clears;        // names one filling of the list: a pointer into it is good for as long as this is the same
};

/// Number of threads that record now. Nearly always zero: then the wrappers cost one load.
extern volatile long g_drawListRecorders;
extern thread_local DrawList* t_drawList;

/// While it lives, raShaderConstantsAt on this thread names a private copy of the shader constant block, so a pass that computes
/// constants can be recorded beside a running draw. What the draw needs from the copy is recorded with recordValue.
class RaConstantsImage                          // RenderQueues.cpp
{
public:
    RaConstantsImage();
    ~RaConstantsImage();
    /// An image that starts from `source` (a snapshot()), for a list that plays on a worker thread beside the draw thread.
    explicit RaConstantsImage(const void* source);
    /// Draw thread: a copy of the live block as it is now.
    static void snapshot(std::vector<double>& out);
    /// The four bytes at a retail offset of the copy; playing the list writes them to the real block.
    static void recordValue(DrawList& list, unsigned int retailByteOffset);
    /// Game thread, while no draw runs: takes the block the next image starts from, for an image made beside a draw.
    static void capture();
private:
    RaConstantsImage(const RaConstantsImage&);
    RaConstantsImage& operator=(const RaConstantsImage&);
    void* m_previous;
};

/// Before a change of the particle instance lists: waits while the draw, or the thread that builds its lists, walks them.
void waitForDrawParticles();                    // BF2Render.cpp

/// The list the calling thread records into, null when its calls go to the device.
inline DrawList* drawListRecording() { return g_drawListRecorders ? t_drawList : 0; }

/// Records the calls of this thread for as long as it lives.
class DrawListRecorder
{
public:
    explicit DrawListRecorder(DrawList& list);
    ~DrawListRecorder();
private:
    DrawListRecorder(const DrawListRecorder&);
    DrawListRecorder& operator=(const DrawListRecorder&);
};

/// Adds the call `arguments` (a plain struct with static run).
template <class Call> inline void drawListAdd(DrawList& list, const Call& arguments)
{
    std::memcpy(list.add(&Call::run, sizeof(Call)), &arguments, sizeof(Call));
}
/// The same, followed by a copy of `bytes` bytes of data. Read it with drawListData.
template <class Call> inline void drawListAdd(DrawList& list, const Call& arguments, const void* data, std::size_t bytes)
{
    const std::size_t offset = (sizeof(Call) + 7u) & ~static_cast<std::size_t>(7u);
    char* const target = static_cast<char*>(list.add(&Call::run, offset + bytes));
    std::memcpy(target, &arguments, sizeof(Call));
    if (bytes)
        std::memcpy(target + offset, data, bytes);
}
template <class Call> inline const void* drawListData(const void* arguments)
{
    return static_cast<const char*>(arguments) + ((sizeof(Call) + 7u) & ~static_cast<std::size_t>(7u));
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_DRAWLIST_H
