// Tracks multi-stream requests. Header path [INFERRED].
// Construction and the factory are [CHOSEN, not recovered]; the dedicated registry has no factory
// for its singleton row. Do not publish it as a recovered service.
// Neither destruction nor endMultiStream deletes the pointed-to streams.
// Preserve the three interface methods before the concrete virtual destructor.
// AsyncMultiStream retains its stream and each operation's completion token.

#ifndef IO_STREAM_ASYNCMULTISTREAMER_H          // [INFERRED] guard style, per Core/IBase.h
#define IO_STREAM_ASYNCMULTISTREAMER_H

#include <list>
#include <vector>

#include "../../Core/IBase.h"
#include "../../Core/SmartPtr.h"
#include "MemStream.h"

namespace dice {
namespace hfe {
namespace io {

// ELF vtable 0x088DE108: IAsyncResult's six slots precede the batch operations.
class IAsyncMultiStream : public IAsyncResult
{
public:
    virtual bool start() = 0;
    virtual int addRead(void*, unsigned int offset, unsigned int size) = 0;
    virtual int addWrite(const void*, unsigned int offset, unsigned int size) = 0;
    virtual int getNumOps() = 0;
    virtual bool isOpCompleted(int) = 0;
    virtual unsigned int getBytesTransferred(int) = 0;
protected:
    ~IAsyncMultiStream() {}
};

// Serializes operations, starting the next operation immediately when one completes.
class AsyncMultiStream : public IAsyncMultiStream
{
public:
    explicit AsyncMultiStream(IAsyncStream* stream);
    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual bool isCompleted();
    virtual bool wait(int);
    virtual bool start();
    virtual int addRead(void*, unsigned int offset, unsigned int size);
    virtual int addWrite(const void*, unsigned int offset, unsigned int size);
    virtual int getNumOps();
    virtual bool isOpCompleted(int);
    virtual unsigned int getBytesTransferred(int);
    virtual ~AsyncMultiStream();
    void update();

private:
    struct Entry
    {
        Entry();
        SmartPtr<IAsyncResult> result;  // ELF +0x00
        void* buffer;                  // ELF +0x04
        unsigned int offset;           // ELF +0x08
        unsigned int size;             // ELF +0x0C
        unsigned int bytesTransferred; // ELF +0x10
        bool read;                     // ELF +0x14, uninitialized by Entry()
    };                                 // ELF size 0x18
    bool start(int index);

    int m_refCount;                     // ELF +0x04
    std::vector<Entry> m_entries;       // ELF +0x08
    SmartPtr<IAsyncStream> m_stream;    // ELF +0x14
    bool m_started;                     // ELF +0x18
    int m_current;                      // ELF +0x1C; ELF object size 0x20
};

// Multi-stream pump interface. [CHOSEN, not recovered] Interface/concrete boundary.
// The destructor follows the three stream operations.
class IAsyncMultiStreamer : public IBase
{
public:
    virtual IAsyncMultiStream* beginMultiStream(IAsyncStream* stream)      = 0;   // +0x10
    virtual bool               endMultiStream(IAsyncMultiStream* stream)   = 0;   // +0x14
    virtual void               update()                                    = 0;   // +0x18

    virtual ~IAsyncMultiStreamer() {}                                             // +0x1C / +0x20
};

// Tracks multi-streams and updates each one. Removing a stream or destroying the list does not delete its objects.
class AsyncMultiStreamer : public IAsyncMultiStreamer
{
public:
    // [CHOSEN, not recovered] Initializes an empty manager with one reference.
    AsyncMultiStreamer();                                       // [CHOSEN, not recovered]

    // IBase quartet, +0x00..+0x0C
    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;       // 0x847F5D0  - _ZNK..., const

    // IAsyncMultiStreamer, +0x10..+0x18
    virtual IAsyncMultiStream* beginMultiStream(IAsyncStream* stream);
    virtual bool               endMultiStream(IAsyncMultiStream* stream);
    virtual void               update();

    // +0x1C / +0x20
    virtual ~AsyncMultiStreamer();

    // [CHOSEN, not recovered] Factory matching the registry signature; no original registration is established.
    static IBase* create(unsigned int iid, IBase* outer);       // [CHOSEN, not recovered]

private:
    /* 0x04 */ int                            m_refCount;
    /* 0x08 */ std::list<AsyncMultiStream*>   m_streams;
};

} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_STREAM_ASYNCMULTISTREAMER_H
