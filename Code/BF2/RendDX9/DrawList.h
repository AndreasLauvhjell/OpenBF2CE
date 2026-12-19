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

class DrawList
{
public:
    typedef void (*Run)(const void* arguments);

    DrawList() : m_used(0), m_calls(0) {}

    void clear()             { m_used = 0; m_calls = 0; }
    bool empty() const       { return m_calls == 0; }
    unsigned int calls() const { return m_calls; }
    std::size_t  bytes() const { return m_used; }

    /// Room for one call; the returned memory is valid until the next add.
    void* add(Run run, std::size_t size)
    {
        const std::size_t whole = (sizeof(Head) + size + 7u) & ~static_cast<std::size_t>(7u);
        if (m_used + whole > m_data.size() * sizeof(double))
            m_data.resize((m_used + whole) / sizeof(double) * 2u + 4096u);
        Head* const head = reinterpret_cast<Head*>(reinterpret_cast<char*>(m_data.data()) + m_used);
        head->run = run;
        head->size = whole;
        m_used += whole;
        ++m_calls;
        return head + 1;
    }

    void play() const
    {
        const char* at = reinterpret_cast<const char*>(m_data.data());
        const char* const end = at + m_used;
        while (at != end)
        {
            const Head* const head = reinterpret_cast<const Head*>(at);
            head->run(head + 1);
            at += head->size;
        }
    }

private:
    struct Head
    {
        Run         run;
        std::size_t size;
    };
    std::vector<double> m_data;     // aligned storage, kept for reuse
    std::size_t         m_used;
    unsigned int        m_calls;
};

/// Number of threads that record now. Nearly always zero: then the wrappers cost one load.
extern volatile long g_drawListRecorders;
extern thread_local DrawList* t_drawList;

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
