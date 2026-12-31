// [CHOSEN, not recovered] OPENBF2_CONTENT_SKIPERRORS=1: an Error does not end the program.
//
// Some mods (Forgotten Hope 2, for example) come with their own BF2.exe, and their files name things that only that program has. The
// engine reports such a line with Debug(DebugTypeError, ...), and an Error ends the game. With the switch on, an Error is one line on
// stderr, and the code after it runs. In most places that is the way out that the original has for a failed line ("return 0").
//   - Only Error. "Error2" (Python did not start, ranked server without PunkBuster), Assert and every frontier stop as before.
//   - It is for trying a mod. A place that needs the missing thing can still end the game some lines later.
// Off by default: then nothing here does anything. It is an environment variable, because errors come before any settings file is read.
// The renderer and the engine have a Debug class each; both ask this file.
// To take it out: delete the include and the if (...) in Core/Debug.cpp, GeomMisc/Debug.cpp and TriggerManager.cpp, and in HudUnknownValues.h.
#ifndef CORE_CONTENTERRORSGOON_H
#define CORE_CONTENTERRORSGOON_H

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace content_errors {

inline bool goOn()
{
    static const bool on = [] {
        const char* const text = std::getenv("OPENBF2_CONTENT_SKIPERRORS");
        return text && *text && *text != '0';
    }();
    return on;
}

// One line on stderr. The same text is written once; after 2000 different ones the rest is left out (an Error in every frame).
inline void report(const std::string& file, int line, const std::string& text)
{
    std::ostringstream out;
    out << "[SKIPPED ERROR] " << file << '(' << line << "): " << text << '\n';
    const std::string entry = out.str();
    static std::mutex mutex;
    static std::set<std::string> known;
    const std::lock_guard<std::mutex> lock(mutex);
    if (known.size() >= 2000 || !known.insert(entry).second)
        return;
    std::fputs(entry.c_str(), stderr);
    if (known.size() == 2000)
        std::fputs("[SKIPPED ERROR] 2000 different errors, the rest is not written\n", stderr);
    std::fflush(stderr);
}

} // namespace content_errors
} // namespace hfe
} // namespace dice

#endif // CORE_CONTENTERRORSGOON_H
