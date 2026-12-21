// [TEMP] [CHOSEN, not recovered] Log of the bipod body and look limits (round 7), client and server.
//
// Lines: "bodyclamp" (the gun fit wanted a vertical body move the soldier-height limit cut, at most
// once a second), "window" (the hard pitch window cut a look), "deploycheck" (a deploy refused or
// passed by the gun height window), "crouchhold" (the client latch of a crouched deploy).
//
// Own file, apart from the bipod log: BF2_LOG_BIPODLIMIT (a path; "0" turns it off). Without it
// the name is derived from BF2_LOG_CAMERA (".../camera-<run>-client.log" -> ".../bipodlimit-...")
// and otherwise it is openbf2-bipodlimit-client.log (or -server) in the working directory.
// openbf2.debug.log 0 silences it where Core/TempLog.h exists. Stops at kMaxBytes.
//
// Included by DefaultBipodComp.cpp.
//
// [RETIRE-WHEN: bipod-deploy-verified] test tree only.

#ifndef GAME_TEMPBIPODLIMITLOG_H
#define GAME_TEMPBIPODLIMITLOG_H

#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define BF2_TEMPBIPODLIMIT_ENABLED() ::dice::hfe::templog::enabled()
#else
#define BF2_TEMPBIPODLIMIT_ENABLED() true
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace tempbipodlimit {

const long kMaxBytes = 5l * 1024l * 1024l;
#if DEDICATED
const char* const kDefaultName = "openbf2-bipodlimit-server.log";
#else
const char* const kDefaultName = "openbf2-bipodlimit-client.log";
#endif

inline std::string logPath()
{
    const char* const named = std::getenv("BF2_LOG_BIPODLIMIT");
    if (named && *named)
        return std::string(named) == "0" ? std::string() : std::string(named);
    const char* const camera = std::getenv("BF2_LOG_CAMERA");
    if (camera && *camera)
    {
        std::string path(camera);
        const std::string::size_type slash = path.find_last_of("\\/");
        const std::string::size_type nameAt = slash == std::string::npos ? 0 : slash + 1;
        if (path.compare(nameAt, 7, "camera-") == 0)
        {
            path.replace(nameAt, 7, "bipodlimit-");
            return path;
        }
    }
    return kDefaultName;
}

inline std::FILE* openFile()
{
    const std::string path = logPath();
    if (path.empty())
        return 0;
    std::FILE* const file = std::fopen(path.c_str(), "a");
    std::fprintf(stderr, file ? "[TEMP bipodlimit] logging to %s\n"
                              : "[TEMP bipodlimit] cannot open %s\n", path.c_str());
    if (file)
        std::fprintf(file, "# [TEMP bipodlimit] log\n");
    return file;
}

inline std::FILE* file()
{
    static std::FILE* const handle = openFile();
    if (!handle || !BF2_TEMPBIPODLIMIT_ENABLED() || std::ftell(handle) >= kMaxBytes)
        return 0;
    return handle;
}

// The gun fit wanted `wanted` metres of vertical body move; `cut` of it was not made.
inline void bodyClamp(int tick, float wanted, float cut)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d bodyclamp wanted=%.3f cut=%.3f\n", tick, wanted, cut);
        std::fflush(out);
    }
}

// The hard window stopped a look: pitch (positive down), gun height now and after, the window.
inline void window(int tick, float pitch, float pitchDelta, float fitNow, float fitNew,
                   float low, float high)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d window pitch=%.1f delta=%.2f fitNow=%.3f fitNew=%.3f low=%.3f "
                     "high=%.3f cut=1\n", tick, pitch, pitchDelta, fitNow, fitNew, low, high);
        std::fflush(out);
    }
}

// The deploy check: gun height at the deploy pitch against the window; `verdict` ok/high/low.
inline void deployCheck(int tick, int pose, float pitch, float snap, float fit, float low,
                        float high, const char* verdict)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d deploycheck pose=%d pitch=%.1f snap=%.3f fit=%.3f low=%.3f "
                     "high=%.3f verdict=%s\n", tick, pose, pitch, snap, fit, low, high, verdict);
        std::fflush(out);
    }
}

// The client crouch latch: `what` is on, off or duck.
inline void crouchHold(int tick, const char* what)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d crouchhold %s\n", tick, what);
        std::fflush(out);
    }
}

} // namespace tempbipodlimit
} // namespace hfe
} // namespace dice

#undef BF2_TEMPBIPODLIMIT_ENABLED

#endif // GAME_TEMPBIPODLIMITLOG_H
