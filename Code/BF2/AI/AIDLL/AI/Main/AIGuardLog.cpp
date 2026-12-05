// [CHOSEN, not recovered] The guard report: a line in <mod>/Logs/plsfix.log with its caller stack
// (AIGuardLog.h). Kept out of the header so windows.h stays out of the AI translation units.

#include "AIGuardLog.h"

#include <cctype>
#include <ctime>
#include <mutex>
#include <sstream>

#include "../../../../Core/SettingsRepostitory.h"
#include "../../../../Math/Vec3.h"

#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#if defined(_MSC_VER)
#pragma comment(lib, "dbghelp.lib")
#endif
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

// Both functions below must keep their own stack frames: callers() skips them by count.
#if defined(_MSC_VER)
#define BF2_GUARD_NOINLINE __declspec(noinline)
#else
#define BF2_GUARD_NOINLINE
#endif

namespace dice {
namespace hfe {
namespace ai {
namespace guardlog {
namespace {

// Up to 8 return addresses above the guard function.
BF2_GUARD_NOINLINE std::string callers()
{
#if defined(_WIN32)
    static bool symbols = false;
    if (!symbols)
    {
        symbols = true;
        SymSetOptions(SymGetOptions() | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
        SymInitialize(GetCurrentProcess(), 0, TRUE);   // fails harmlessly when the crash handler did it
    }
    void* frames[8] = {};
    // Skips callers, report and the guard function. If the compiler inlined the guard function,
    // the first frame left out is its caller; the site name still identifies the guard.
    const USHORT n = CaptureStackBackTrace(3, 8, frames, 0);
    std::string out;
    char buffer[sizeof(SYMBOL_INFO) + 256];
    for (USHORT i = 0; i < n; ++i)
    {
        const DWORD64 address = reinterpret_cast<DWORD64>(frames[i]);
        SYMBOL_INFO* const symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
        std::memset(buffer, 0, sizeof(buffer));
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;
        DWORD64 displacement = 0;
        char line[320];
        if (SymFromAddr(GetCurrentProcess(), address, &displacement, symbol))
            std::snprintf(line, sizeof(line), "%s+0x%llx", symbol->Name, static_cast<unsigned long long>(displacement));
        else
        {
            HMODULE module = 0;
            char name[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(frames[i]), &module))
                GetModuleFileNameA(module, name, MAX_PATH);
            const char* const base = std::strrchr(name, '\\');
            std::snprintf(line, sizeof(line), "%s+0x%llx", base ? base + 1 : name,
                          static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
        }
        out += (out.empty() ? "" : " < ") + std::string(line);
    }
    return out;
#else
    return std::string();
#endif
}

#if !defined(_WIN32)
bool isDirectory(const std::string& path)
{
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}
#endif

// The Logs folder of the mod, created when missing. `mod` is the mod path relative to the game
// folder. A failure shows up when the file is opened.
std::string logDirectory(std::string mod)
{
#if defined(_WIN32)
    const std::string directory = mod + "/Logs";
    CreateDirectoryA(directory.c_str(), 0);
    return directory;
#else
    // The file system is case sensitive and the engine uses lowercase game paths: take the
    // spelling that exists, else the lowercase one.
    for (std::string::size_type i = 0; i < mod.size(); ++i)
        if (mod[i] == '\\')
            mod[i] = '/';
    if (!isDirectory(mod))
        for (std::string::size_type i = 0; i < mod.size(); ++i)
            mod[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(mod[i])));
    if (isDirectory(mod + "/Logs"))
        return mod + "/Logs";
    mkdir((mod + "/logs").c_str(), 0755);
    return mod + "/logs";
#endif
}

std::string timestamp()
{
    const std::time_t now = std::time(0);
    std::tm local = std::tm();
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[32] = "";
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &local);
    return text;
}

// Opens, appends and closes, so no handle stays open and a later crash loses nothing. The first
// line written after the library is loaded gets a header in front of it.
bool appendToLog(const std::string& path, const std::string& line)
{
    static bool headerWritten = false;
    std::FILE* const file = std::fopen(path.c_str(), "a");
    if (!file)
        return false;
    const std::string text = headerWritten ? line : "=== " + timestamp() + " AI library loaded\n" + line;
    bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    written = std::fclose(file) == 0 && written;
    headerWritten = headerWritten || written;
    return written;
}

} // namespace

BF2_GUARD_NOINLINE void report(const char* site, const char* what, Bot* bot, long long value,
                               unsigned int hits, const ::dice::hfe::Math::Vec3* position)
{
    static std::mutex mutex;
    const std::lock_guard<std::mutex> lock(mutex);

    const std::string from = callers();   // called directly from here: it skips frames by count
    const std::string mod = settings->stringGet("GSModDirectory", "mods/bf2");
    const std::string map = settings->stringGet("GSLoadLevel", "-");

    std::ostringstream line;
    line << timestamp() << " map=" << map << " site=" << site << " what=\"" << what << "\" value=" << value;
    if (bot)
        line << " bot=\"" << bot->getName() << "\" id=" << bot->getBotId();
    else
        line << " bot=-";
    if (position)
    {
        char where[96] = "";
        std::snprintf(where, sizeof(where), "%.2f/%.2f/%.2f", position->x, position->y, position->z);
        line << " pos=" << where;
    }
    else
        line << " pos=-";
    line << " hit=" << hits << " from=" << from << '\n';

    const std::string path = logDirectory(mod) + "/plsfix.log";
    if (!appendToLog(path, line.str()))
    {
        // No file (read-only installation, missing mod folder): the whole report goes to stderr.
        std::fprintf(stderr, "[guard] cannot write %s: %s", path.c_str(), line.str().c_str());
        std::fflush(stderr);
    }
    else if (hits == 1)
    {
        std::fprintf(stderr, "[guard] %s: %s (value %lld), details in %s\n", site, what, value, path.c_str());
        std::fflush(stderr);
    }
}

} // namespace guardlog
} // namespace ai
} // namespace hfe
} // namespace dice
