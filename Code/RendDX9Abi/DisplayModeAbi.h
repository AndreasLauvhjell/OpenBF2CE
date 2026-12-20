// [CHOSEN, not recovered] Native STL representation shared by rebuilt BF2.exe and RendDX9.dll
// under issue #7. Both images use one toolset for the host carrier and renderer's mode list.
// Operations with retail citations below preserve the original behavior.

#ifndef RENDDX9ABI_DISPLAYMODEABI_H
#define RENDDX9ABI_DISPLAYMODEABI_H

#include "PluginAbi.h"

#include <new>
#include <vector>

namespace renddx9abi {

struct DisplayModeMultiSample
{
    unsigned int type;
    unsigned int quality;
};

static_assert(sizeof(DisplayModeMultiSample) == 8,
              "the display-mode multisample record is two dwords");

// One enumerated display mode: the record Renderer +0x3C returns a std::vector of (retail: the
// 40-byte record sub_1000CEE0 builds; sub_100091E0 copies it and sub_10009510 frees it). The
// scalars are copied by BF2.exe's 0x4547F0, which skips the pad byte.
struct DisplayModeRecord
{
    /* +0x00 */ unsigned short width;
    /* +0x02 */ unsigned short height;
    /* +0x04 */ unsigned short refresh;
    /* +0x06 */ unsigned char  bpp;
    /* +0x07 */ unsigned char  pad;
    /* +0x08 */ std::vector<unsigned int>           depthFormats;  // CheckDeviceFormat results
    /* +0x18 */ std::vector<DisplayModeMultiSample> multiSample;   // CheckDeviceMultiSampleType

    DisplayModeRecord() : width(0), height(0), refresh(0), bpp(0), pad(0) {}

    // Vector copies construct every member, independently of the padding-skipping assignment.
    DisplayModeRecord(const DisplayModeRecord&) = default;

    // BF2.exe 0x004547F0. Copies the mode and assigns both ranges, leaving padding alone.
    DisplayModeRecord& operator=(const DisplayModeRecord& other)
    {
        width = other.width;
        height = other.height;
        refresh = other.refresh;
        bpp = other.bpp;
        depthFormats.assign(other.depthFormats.begin(), other.depthFormats.end());
        multiSample.assign(other.multiSample.begin(), other.multiSample.end());
        return *this;
    }
};


// The host's display-mode carrier (hWndBf2TempSlt). Both images compile this definition with /MD and
// _ITERATOR_DEBUG_LEVEL=0, as enforced by PluginAbi.h, so its std::vectors cross directly.
struct HostDisplayMode
{
    unsigned char fullscreen;
    unsigned char pad01[3];
    DisplayModeRecord mode;
    unsigned char vsync;
    unsigned char pad25[3];
    std::vector<void*> windows;

    HostDisplayMode()
        : fullscreen(0), vsync(0)
    {
        pad01[0] = pad01[1] = pad01[2] = 0;
        pad25[0] = pad25[1] = pad25[2] = 0;
    }
};



inline const unsigned int* hostDepthFirst(const HostDisplayMode& mode)
{
    return mode.mode.depthFormats.empty() ? 0 : &mode.mode.depthFormats[0];
}

inline const unsigned int* hostDepthLast(const HostDisplayMode& mode)
{
    return mode.mode.depthFormats.empty() ? 0 : (&mode.mode.depthFormats[0] + mode.mode.depthFormats.size());
}

inline const DisplayModeMultiSample* hostMultiSampleFirst(const HostDisplayMode& mode)
{
    return mode.mode.multiSample.empty() ? 0 : &mode.mode.multiSample[0];
}

inline const DisplayModeMultiSample* hostMultiSampleLast(const HostDisplayMode& mode)
{
    return mode.mode.multiSample.empty() ? 0 : (&mode.mode.multiSample[0] + mode.mode.multiSample.size());
}

inline void* const* hostWindowFirst(const HostDisplayMode& mode)
{
    return mode.windows.empty() ? 0 : &mode.windows[0];
}

inline void* const* hostWindowLast(const HostDisplayMode& mode)
{
    return mode.windows.empty() ? 0 : (&mode.windows[0] + mode.windows.size());
}

} // namespace renddx9abi

#endif // RENDDX9ABI_DISPLAYMODEABI_H
