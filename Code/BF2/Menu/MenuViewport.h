#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
// The two kernel32 calls, declared here so this widely included header does not pull in
// windows.h and its macros. When windows.h is already included these redeclarations match it.
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
#endif

namespace dice { namespace hfe { namespace ui {

// [CHOSEN, not recovered] The Flash menus occupy a centered 4:3 rectangle (#45).
// Coordinates and dimensions are in drawable pixels. The right and bottom edges are exclusive.
//
// [CHOSEN, not recovered] Per-mod opt-in (openbf2.menuFitMovie 1 in the mod's Init.con): the
// rectangle takes the active movie's own aspect instead of 4:3, so a mod that ships a 16:9
// mainMenu.swf / endOfRound.swf fills a 16:9 window while a retail 1024x768 movie still gets the
// centered 4:3 rectangle. The menu logics in BF2.exe publish the active movie's size; RendDX9 and
// SwiffPlayer are separate images, so the size travels through the process environment
// (OPENBF2_MENU_MOVIE_ASPECT = "<width>x<height>", empty = 4:3).
struct MenuViewport
{
    unsigned x, y, width, height;

    // Publishes the active movie's size, or clears it (0 x 0) for the 4:3 default.
    static void setMovieAspect(unsigned movieWidth, unsigned movieHeight)
    {
        char value[32] = "";
        if (movieWidth && movieHeight)
            std::snprintf(value, sizeof(value), "%ux%u", movieWidth, movieHeight);
#if defined(_WIN32)
        ::SetEnvironmentVariableA("OPENBF2_MENU_MOVIE_ASPECT", value[0] ? value : NULL);
#else
        if (value[0]) ::setenv("OPENBF2_MENU_MOVIE_ASPECT", value, 1);
        else          ::unsetenv("OPENBF2_MENU_MOVIE_ASPECT");
#endif
    }

    // The published movie size; false (4:3) when none is set.
    static bool movieAspect(unsigned& movieWidth, unsigned& movieHeight)
    {
        char value[32] = "";
#if defined(_WIN32)
        const unsigned long n = ::GetEnvironmentVariableA("OPENBF2_MENU_MOVIE_ASPECT", value, sizeof(value));
        if (n == 0 || n >= sizeof(value))
            return false;
#else
        const char* env = std::getenv("OPENBF2_MENU_MOVIE_ASPECT");
        if (!env)
            return false;
        std::snprintf(value, sizeof(value), "%s", env);
#endif
        return std::sscanf(value, "%ux%u", &movieWidth, &movieHeight) == 2 && movieWidth && movieHeight;
    }

    static MenuViewport fit(unsigned outputWidth, unsigned outputHeight)
    {
        std::uint64_t aw = 4, ah = 3;
        unsigned mw = 0, mh = 0;
        if (movieAspect(mw, mh))
        {
            aw = mw;
            ah = mh;
        }
        unsigned w = outputWidth;
        unsigned h = outputHeight;
        if (std::uint64_t(w) * ah > std::uint64_t(h) * aw)
            w = static_cast<unsigned>(std::uint64_t(h) * aw / ah);
        else
            h = static_cast<unsigned>(std::uint64_t(w) * ah / aw);
        return {(outputWidth - w) / 2, (outputHeight - h) / 2, w, h};
    }

    // [CHOSEN, not recovered] The whole-number factor for the menu's .ani cursors on
    // high-resolution outputs (the console has its own scale, Renderer::slot_0x58): the
    // fitted viewport's height over the 600 lines the HUD and menus are authored for, rounded down,
    // at least 1 (1 below 1200 lines, 2 at 1200-1799, 3 at 1800-2399). Rounding down keeps them
    // no larger against the UI than in the 800x600 menu (owner check 2026-11-20); whole numbers
    // keep each bitmap pixel a uniform block.
    static unsigned bitmapScale(unsigned outputWidth, unsigned outputHeight)
    {
        const unsigned k = fit(outputWidth, outputHeight).height / 600;
        return k ? k : 1;
    }
};

// [CHOSEN, not recovered] openbf2.menuFitMovie: the per-mod switch above. BF2.exe only
// (Menu/MenuViewportConsole.cpp); off by default, which keeps the 4:3 rectangle.
bool menuFitMovie();

// [CHOSEN, not recovered] BF2.exe only (Menu/MainMenuLogic.cpp): publishes the active movie's
// size when openbf2.menuFitMovie is on (else clears it). Menu fonts already loaded refit their
// projection and scale on their next draw (SwiffFont.cpp, DifFont::refitToMenu).
void publishMenuMovie(int movieWidth, int movieHeight, unsigned outputWidth, unsigned outputHeight);

} } }
