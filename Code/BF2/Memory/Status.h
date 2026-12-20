// Final-build status metadata, independent of the allocator and DLL boundary.
#ifndef BF2_MEMORY_STATUS_H
#define BF2_MEMORY_STATUS_H
namespace dice { namespace hfe { namespace memory {
// Memory.dll 0x10002170 loads 10007034, the Final build's constant text pointer.
// Sharing this pure part lets the client report retain its text without restoring
// the retired Memory.dll heap dependency (issue #7).
inline char* statusText()
{
    return const_cast<char*>("Memory.dll Ver:1.01 Date:2005/01/10 - Final");
}
} } }
#endif
