// Multi-stream request tracking. [INFERRED] Source placement.
// Construction and factory behavior are [CHOSEN, not recovered].

#include "AsyncMultiStreamer.h"
#include "../../Core/Ids.h"                // [INFERRED] header name; the constants are attested

namespace dice {
namespace hfe {
namespace io {

// ELF 0x0847E9F0 / 0x0847EA40.
AsyncMultiStream::AsyncMultiStream(IAsyncStream* stream)
    : m_refCount(1), m_stream(stream), m_started(false), m_current(-1)
{
}

// ELF 0x0847EA90 / 0x0847EB20 / 0x0847EBB0: stream release precedes entry teardown.
// BF2.exe 0x006CF290; bf2_w32ded.exe 0x00682250; ELF 0x0847EB20.
AsyncMultiStream::~AsyncMultiStream() {}

// ELF 0x0847F070 / 0x0847F0A0. The operation discriminator is assigned by addRead/addWrite.
AsyncMultiStream::Entry::Entry()
    : buffer(0), offset(0), size(0), bytesTransferred(0)
{
}

// ELF 0x0847F5F0 / 0x0847F600 / 0x0847F610 / 0x0847F650.
void AsyncMultiStream::addRef() { ++m_refCount; }
int AsyncMultiStream::getRef() { return m_refCount; }
int AsyncMultiStream::release()
{
    const int count = --m_refCount;
    if (count == 0)
        delete this;
    return count;
}
void* AsyncMultiStream::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase || iid == IID_IAsyncResult || iid == IID_IAsyncMultiStream)
        return const_cast<AsyncMultiStream*>(this);
    return 0;
}

// ELF 0x0847EC50 / 0x0847EC70. wait always refuses, even for a completed batch.
bool AsyncMultiStream::isCompleted() { return m_started && m_current == -1; }
bool AsyncMultiStream::wait(int) { return false; }

// ELF 0x0847EC80. A nonempty batch returns true even when beginRead/beginWrite fails.
bool AsyncMultiStream::start()
{
    if (m_entries.empty())
        return false;
    start(0);
    m_started = true;
    return true;
}

// ELF 0x0847ECC0.
int AsyncMultiStream::addRead(void* buffer, unsigned int offset, unsigned int size)
{
    if (m_started)
        return -1;
    Entry entry;
    entry.read = true;
    entry.buffer = buffer;
    entry.offset = offset;
    entry.size = size;
    m_entries.push_back(entry);
    return static_cast<int>(m_entries.size()) - 1;
}

// ELF 0x0847EDA0.
int AsyncMultiStream::addWrite(const void* buffer, unsigned int offset, unsigned int size)
{
    if (m_started)
        return -1;
    Entry entry;
    entry.read = false;
    entry.buffer = const_cast<void*>(buffer);
    entry.offset = offset;
    entry.size = size;
    m_entries.push_back(entry);
    return static_cast<int>(m_entries.size()) - 1;
}

// ELF 0x0847EE80 / 0x0847EEA0 / 0x0847EED0. Indices and tokens are unchecked.
int AsyncMultiStream::getNumOps() { return static_cast<int>(m_entries.size()); }
bool AsyncMultiStream::isOpCompleted(int index) { return m_entries[index].result->isCompleted(); }
unsigned int AsyncMultiStream::getBytesTransferred(int index)
{
    return m_entries[index].bytesTransferred;
}

// ELF 0x0847EEF0.
void AsyncMultiStream::update()
{
    if (m_current != -1)
    {
        Entry& entry = m_entries[m_current];
        if (entry.result->isCompleted())
        {
            if (entry.read)
                entry.bytesTransferred = m_stream->endRead(entry.result);
            else
                entry.bytesTransferred = m_stream->endWrite(entry.result);
            ++m_current;
            if (m_current >= static_cast<int>(m_entries.size()))
                m_current = -1;
            else
                start(m_current);
        }
    }
}

// ELF 0x0847EFA0. The returned token reference is adopted without addRef.
bool AsyncMultiStream::start(int index)
{
    Entry& entry = m_entries[index];
    IAsyncResult* result;
    if (entry.read)
        result = m_stream->beginRead(entry.buffer, entry.offset, entry.size);
    else
        result = m_stream->beginWrite(entry.buffer, entry.offset, entry.size);
    entry.result.assignQueriedInterface(result, static_cast<IAsyncResult*>(0));
    if (!entry.result)
    {
        m_current = -1;
        return false;
    }
    m_current = index;
    update();
    return true;
}

// AsyncMultiStreamer

// [CHOSEN, not recovered] Initializes the streamer with one owned reference.
// BF2.exe 0x006AC0EC.
AsyncMultiStreamer::AsyncMultiStreamer()
    : m_refCount(1)             // [CHOSEN, not recovered] - the one-reference rule
{
}

// Destroys the list nodes without deleting the referenced streams. Remaining stream objects leak.
// BF2.exe 0x006CE910; ELF complete destructor 0x0847E810. The PE restores
// 911B9C and tail-calls the list destructor at 6AC0C2 on this+8.
AsyncMultiStreamer::~AsyncMultiStreamer()
{
    // The vptr restore at 0x847E7A2 and the list teardown are both the compiler's, not statements.
    // Deliberately not deleting the AsyncMultiStream objects - see above.
}

// IBase quartet

// Core/IBase.h declares addRef() void.
void AsyncMultiStreamer::addRef()
{
    ++m_refCount;
}


int AsyncMultiStreamer::getRef()
{
    return m_refCount;
}

// Releases a reference and dispatches the virtual destructor at zero.
int AsyncMultiStreamer::release()
{
    const int count = m_refCount - 1;
    const bool dead = (m_refCount == 1);
    m_refCount = count;

    if (dead)
        delete this;            // virtual, through slot +0x20

    return count;
}

// The uniform two-id shape.
void* AsyncMultiStreamer::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)
        return const_cast<AsyncMultiStreamer*>(this);
    if (iid == IID_IAsyncMultiStreamer)
        return const_cast<AsyncMultiStreamer*>(this);
    return 0;
}

// IAsyncMultiStreamer

// Creates a multi-stream wrapper and registers it for updates.
IAsyncMultiStream* AsyncMultiStreamer::beginMultiStream(IAsyncStream* stream)
{
    AsyncMultiStream* created = new AsyncMultiStream(stream);
    m_streams.push_back(created);                               // 0x847E8CE, insert before end()
    return created;
}

// Unregisters stream without deleting it. Always returns false, including when removal succeeds.
bool AsyncMultiStreamer::endMultiStream(IAsyncMultiStream* stream)
{
    for (std::list<AsyncMultiStream*>::iterator it = m_streams.begin(); it != m_streams.end(); ++it)
    {
        if (*it == stream)
        {
            m_streams.erase(it);        // the node only; the object is not deleted
            break;
        }
    }

    return false;                       // unconditional. See above.
}

// Updates every registered multi-stream in list order.
void AsyncMultiStreamer::update()
{
    for (std::list<AsyncMultiStream*>::iterator it = m_streams.begin(); it != m_streams.end(); ++it)
        (*it)->update();                // 0x847E9C0, direct call
}

// [CHOSEN, not recovered] Optional class-factory entry matching the registry contract.
// The original server image has no registration for this factory.
IBase* AsyncMultiStreamer::create(unsigned int iid, IBase* outer)   // [CHOSEN, not recovered]
{
    if (outer != 0)
        return 0;

    AsyncMultiStreamer* self = new AsyncMultiStreamer();
    void* itf = self->queryInterface(iid);
    if (itf == 0)
        self->release();
    return static_cast<IBase*>(itf);
}

} // namespace io
} // namespace hfe
} // namespace dice
