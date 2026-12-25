// [CHOSEN, not recovered] One switch for the set of DX12 speed switches that was measured at the level of D3D9 (Karkand and Dragon Valley, 24.12.2026).
//
// BF2_DX12_SPEED=1, or +dx12 2 on the command line. Off by default. The same for DX11 with +dx11 2: nearly all of the set works above the backend, and
// the D3D11 backend does not read the BF2_DX12 names (it has no shared upload memory and no frame tickets, so CBDIRECT, LOCKPLACE and FRAMEFENCE say so in the log and stay off). Every switch of the set can still be chosen by itself: a variable that is
// already set, and an openbf2.mt value that is named in BF2_MT, stay as they are. All switches: docs/bf2ce/dx11-dx12-renderer.md.
#ifndef GAME_MAIN_DX12SPEEDSET_H
#define GAME_MAIN_DX12SPEEDSET_H

#if defined(_WIN32) && !DEDICATED

#include "../../Core/Mt/JobPool.h"
#include "../../Core/Mt/MtSwitches.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {

/// Client start, after the command line is read and before the renderer is made: sets what the set needs and nobody has chosen yet.
inline void applyDx12SpeedSet()
{
    const char* const wanted = std::getenv("BF2_DX12_SPEED");
    if (!wanted || std::atoi(wanted) <= 0)
        return;
    static const char* const always[][2] = {
        // frames, pieces and calls of the draw thread
        { "BF2_DX_FAST", "1" }, { "BF2_DX_FRAMES", "2" }, { "BF2_DX_CHUNK", "60" }, { "BF2_DX_CAPFAST", "1" }, { "BF2_DX_CHANGELOG", "1" }, { "BF2_DX_RADIRECT", "1" },
        { "BF2_DX_PIPELAST", "1" }, { "BF2_DX_CONSTREF", "1" }, { "BF2_DX_PACKREF", "1" }, { "BF2_DX_PACKSTATE", "1" }, { "BF2_DX_NOSTATELOCK", "1" }, { "BF2_DX_TERRFAST", "1" },
        { "BF2_DX_SMALLPACKET", "1" }, { "BF2_DX_PASSREOPEN", "1" }, { "BF2_DX_QUADRUN", "1" }, { "BF2_DX_SAMEVALUE", "1" }, { "BF2_DX_STRUCTPLAN", "1" }, { "BF2_DX_DYNSTATE", "1" },
        { "BF2_DX_DRAWRUN", "1" }, { "BF2_DX_CBDIRECT", "1" }, { "BF2_DX_HANDOFF", "300" }, { "BF2_DX_FRAMEFENCE", "1" }, { "BF2_DX_PACEMS", "4" }, { "BF2_DX_LOCKPLACE", "1" },
        // the backend
        { "BF2_DX12_EXECUTE", "1" }, { "BF2_DX12_BARRIERBATCH", "1" }, { "BF2_DX12_VIEWCACHE", "1" }, { "BF2_DX12_FASTBIND", "1" }, { "BF2_DX12_VIEWKEEP", "1" }, { "BF2_DX12_EXECLAZY", "1" },
        { "BF2_DX12_FRAMESLOTS", "4" }, { "BF2_DX12_PASSKEEP", "1" }, { "BF2_DX12_QUEUETHREAD", "1" }, { "BF2_DX12_SENDFEW", "2" },
        { "BF2_MT_POOLFAST", "1" },
    };
    // Lists that other threads record: only where there are cores for them.
    static const char* const withContexts[][2] = {
        { "BF2_DX_CTXEFFECT", "1" }, { "BF2_DX_CTXLIVE", "1" }, { "BF2_DX_CTXEXPAND", "1" }, { "BF2_DX_CTXHUDLATE", "1" }, { "BF2_DX_CTXSTEAL", "1" }, { "BF2_DX_CTXFRAMELATE", "9ffc" },
        { "BF2_DX_CTXLISTS", "1c1f" }, { "BF2_DX_CTXOPENFAST", "2" }, { "BF2_DX_CTXPACK", "1" }, { "BF2_DX_CTXPOOL", "1" }, { "BF2_DX_CTXQUEUES", "3" }, { "BF2_DX_CTXQUEUESALL", "1" },
        { "BF2_DX_CTXTERRPAR", "2" }, { "BF2_DX_LISTSPLIT", "3" }, { "BF2_DX_CTXSPLIT", "1" }, { "BF2_DX12_CTXRECORD", "1" }, { "BF2_DX12_RECWORKERS", "2" }, { "BF2_DX12_EXECMERGE", "1" },
    };
    const auto choose = [](const char* name, const char* value) { if (!std::getenv(name)) _putenv_s(name, value); };
    for (const auto& s : always)
        choose(s[0], s[1]);
    // BF2_DX12_SPEEDCORES=<n>: from how many processor cores the drawing contexts are part of the set. 8 unless set; With 6 (i5-8400, one map) the game was slower: 314 against 372 FPS.
    const char* const cores = std::getenv("BF2_DX12_SPEEDCORES");
    const int needed = cores && std::atoi(cores) > 0 ? std::atoi(cores) : 8;
    const bool contexts = static_cast<int>(mt::JobPool::physicalCores()) >= needed;
    if (contexts)
    {
        for (const auto& s : withContexts)
            choose(s[0], s[1]);
        const char* const own = std::getenv("BF2_MT");
        const auto named = [own](const char* item) { return own && std::strstr(own, item) != 0; };
        if (!named("drawContexts="))
            mt::set<mt::DrawContexts>(3);
        if (!named("workers="))
            mt::set<mt::Workers>(2);
        if (!named("domain="))
            mt::set<mt::Domain>(4);
    }
    std::fprintf(stderr, "bf2dx12: BF2_DX12_SPEED: the speed set is on, %s (%d cores)\n", contexts ? "with drawing contexts" : "without drawing contexts: too few cores (BF2_DX12_SPEEDCORES)",
                 static_cast<int>(mt::JobPool::physicalCores()));
}

} // namespace hfe
} // namespace dice

#endif // _WIN32 && !DEDICATED
#endif // GAME_MAIN_DX12SPEEDSET_H
