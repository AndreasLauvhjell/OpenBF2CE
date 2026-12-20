// [TEMP] [CHOSEN, not recovered] Import observers for the production Windows callback.
// BF2.exe 454C70/454F29/454F38 and dedicated 438B60/438E21/438E30 supply
// the severity filter, exact message, flags and unconditional post-dialog breakpoint.
#include "Core/Debug.h"
#include "Core/Hash.h"
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>

// Only this included production body sees the simulated Windows platform.
#ifdef __debugbreak
#undef __debugbreak
#endif
#define _WIN32 1
#include "../BF2/Core/Debug.cpp"
#undef _WIN32

namespace {
int dialogs, breaks, answer;
bool observingTail, callbackSeen;
int expectedType;
std::string message;
std::string observedModule, observedFile;
void require(bool condition)
{
    if (!condition) {
        std::fprintf(stderr, "debug callback check failed\n");
        std::abort();
    }
}
void observePath(dice::hfe::DebugType, const std::string& module, const std::string& file,
                 int, const std::string&, const std::string&, const std::string&, void*)
{
    observedModule = module;
    observedFile = file;
}
void observeTail(dice::hfe::DebugType type, const std::string& module, const std::string& file,
                 int line, const std::string& expression, const std::string& text,
                 const std::string& fullPath, void* data)
{
    require(type == expectedType && module == "Module" && file == "file.cpp");
    require(line == 19 && expression == "condition" && text == "message");
    require(fullPath == "root\\Module\\file.cpp" && data == &callbackSeen);
    callbackSeen = true;
}
}

int MessageBoxA(void* owner, const char* text, const char* caption, unsigned int flags)
{
    require(!owner && std::string(caption) == "BF2 Error" && flags == 0x16);
    require(dialogs == breaks);
    ++dialogs;
    message = text;
    return answer;
}
void debugCallbackTestBreak()
{
    if (observingTail) {
        require(callbackSeen);
        _exit(55); // [TEMP] Stop at the real destructor's trap, before any fault.
    }
    require(dialogs == breaks + 1);
    ++breaks;
}
namespace dice { namespace hfe {
// [TEMP] Empty exception lists need no key distribution in the path-splitting check.
unsigned int calcStringHashValueNoCase(const std::string&)
{
    return 0;
}
}}

int main()
{
    using namespace dice::hfe;
    const int answers[] = {0, 1, 2, 3, 4, 5, 10, 11};
    for (int type = 0; type <= 9; ++type) {
        for (int reply : answers) {
            answer = reply;
            const int before = dialogs;
            internal_debugCallback(static_cast<DebugType>(type), "Module", "unused", 42,
                                   "expression", "detail", "path/file.cpp", nullptr);
            const bool fatal = type == DebugTypeAssert || type == DebugTypeError;
            require(dialogs == before + fatal && breaks == dialogs);
            if (fatal)
                require(message == "Debug assertion failed!\n\nModule: Module\n"
                    "File: path/file.cpp\nLine: 42\n\nExpression: expression\nText: detail\n\n");
        }
    }
    internal_debugCallback(DebugTypeError, "M", "unused", 0, "", "", "F", nullptr);
    require(message == "Debug assertion failed!\n\nModule: M\nFile: F\nLine: 0\n\n\n");
    require(dialogs == breaks && dialogs == 17);
    // PE ~Debug 0x455040 and ELF 0x83BFFFA/0x83C0048 select basename and
    // parent directory. The port accepts both spellings, including mixed paths.
    setDebugCallback(DebugTypeInfo, observePath, nullptr);
    for (const char* path : {"root/Module/file.cpp", "root\\Module\\file.cpp", "root/Module\\file.cpp"}) {
        Debug(DebugTypeInfo, path, 1, "");
        require(observedModule == "Module" && observedFile == "file.cpp");
    }
    Debug(DebugTypeInfo, "file.cpp", 1, "");
    require(observedModule == "file.cpp" && observedFile == "file.cpp");
    setDebugCallback(DebugTypeInfo, nullptr, nullptr);
    // PE 45500A..45518C / dedicated 438EB2..439034: alias folding, the two
    // filter modes, callback arguments, and only emitted non-Info/Log reaching INT3.
    for (int type = 0; type != DebugTypeCount; ++type) {
        for (int mode = 0; mode != 4; ++mode) {
            const pid_t child = fork();
            require(child >= 0);
            if (child == 0) {
                expectedType = type == DebugTypeAssert2 ? DebugTypeAssert :
                    type == DebugTypeError2 ? DebugTypeError : type;
                observingTail = true;
                callbackSeen = false;
                debugOn[expectedType] = mode < 2;
                debugModules[expectedType].clear();
                if (mode & 1)
                    debugModules[expectedType].insert("Module", "");
                setDebugCallback(static_cast<DebugType>(expectedType), observeTail, &callbackSeen);
                { Debug message(static_cast<DebugType>(type), "root\\Module\\file.cpp", 19, "condition");
                  message << "message"; }
                const bool emitted = mode == 0 || mode == 3;
                require(callbackSeen == emitted);
                _exit(0);
            }
            int status = 0;
            require(waitpid(child, &status, 0) == child && WIFEXITED(status));
            const bool emitted = mode == 0 || mode == 3;
            const bool fatal = type != DebugTypeInfo && type != DebugTypeLog;
            require(WEXITSTATUS(status) == (emitted && fatal ? 55 : 0));
        }
    }
    std::puts("debug callback: 81 calls; severity, formatting, flags and breakpoint checks passed");
    std::puts("debug destructor: 36 severity/filter cases passed without executing a trap");
}
