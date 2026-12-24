// [TEMP] BF2_DX_SAMPLER=1: a sampling profiler for the draw thread (the thread that runs drawStage), the same in every renderer, so D3D9, DX11 and DX12 can be compared.
// RETIRE-WHEN: the gap to D3D9 is explained.
//
// About 1000 times per second the draw thread is stopped, its registers and its stack are copied, and it runs on. Everything else (unwinding, names, counting) happens afterwards on the
// sampler's own thread: the stopped thread may hold the heap or loader lock. Every 20 seconds three tables go to stderr as "[TEMP sampler]" lines, with function names when the pdb files
// lie next to the modules: the time in each function itself, the time with everything it calls, and the call tree. BF2_DX_SAMPLER=2 also follows the game thread and the threads that draw lists and the layer
// threads (every thread whose name starts with "bf2" or "ctx"), each with tables of its own.
#ifdef BF2_IMAGE_RENDDX9

namespace dice { namespace hfe { namespace dx9rend { void drawSamplerStart(unsigned long threadId); } } }

#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <dbghelp.h>
#if defined(_MSC_VER)
#pragma comment(lib, "dbghelp.lib")
#endif

#include "../Core/Mt/JobPool.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

const unsigned int kDepth = 48;                 // frames kept of one sample
const std::size_t  kStackBytes = 64 * 1024;     // of the stack that is copied
const double       kTreeShare = 0.7;            // percent: smaller branches are left out of the call tree

struct Target
{
    HANDLE             thread = 0;
    unsigned long      id = 0;
    unsigned long long stackTop = 0;            // the end of the stack, asked once
    std::string        name;
    std::vector<unsigned long long> frames;     // samples one after the other: count, then the addresses from the inside out
    unsigned int       samples = 0, failed = 0;
};
std::vector<Target*> g_targets;                 // the sampler thread only

struct Copy { CONTEXT context; unsigned long long low = 0; std::size_t size = 0; bool valid = false; };
alignas(16) unsigned char g_stack[kStackBytes];

// Only kernel calls and fixed memory between SuspendThread and ResumeThread.
void takeCopy(Target& t, Copy& copy)
{
    copy.valid = false;
    copy.context.ContextFlags = CONTEXT_FULL;
    if (SuspendThread(t.thread) == static_cast<DWORD>(-1))
        return;
    if (GetThreadContext(t.thread, &copy.context))
    {
        copy.low = copy.context.Rsp;
        copy.size = 0;
        if (t.stackTop > copy.low && t.stackTop - copy.low < 0x4000000ull)
        {
            copy.size = static_cast<std::size_t>(t.stackTop - copy.low);
            if (copy.size > kStackBytes)
                copy.size = kStackBytes;
            std::memcpy(g_stack, reinterpret_cast<const void*>(copy.low), copy.size);
        }
        copy.valid = true;
    }
    ResumeThread(t.thread);
    if (copy.valid && !t.stackTop)
    {
        MEMORY_BASIC_INFORMATION info;
        if (VirtualQuery(reinterpret_cast<const void*>(copy.low), &info, sizeof(info)))
            t.stackTop = reinterpret_cast<unsigned long long>(info.BaseAddress) + info.RegionSize;
        copy.valid = false;                     // the next sample has the stack too
    }
}

// The return addresses, with the unwind tables of the modules, from the copied stack.
void unwind(Target& t, Copy& copy)
{
    CONTEXT& c = copy.context;
    const unsigned long long to = reinterpret_cast<unsigned long long>(g_stack), end = to + copy.size;
    const unsigned long long move = to - copy.low;
    const auto relocate = [&](DWORD64& value) { if (value >= copy.low && value < copy.low + copy.size) value += move; };
    relocate(c.Rsp); relocate(c.Rbp); relocate(c.Rbx); relocate(c.Rsi); relocate(c.Rdi);
    relocate(c.R12); relocate(c.R13); relocate(c.R14); relocate(c.R15);
    const std::size_t head = t.frames.size();
    t.frames.push_back(0);
    unsigned int depth = 0;
    while (depth < kDepth && c.Rip)
    {
        t.frames.push_back(c.Rip);
        ++depth;
        if (c.Rsp < to || c.Rsp + 64 > end)
            break;
        DWORD64 base = 0;
        const PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(c.Rip, &base, 0);
        if (!function)
        {
            if (depth > 1)
                break;
            c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp);   // a leaf function
            c.Rsp += 8;
            continue;
        }
        void* handler = 0;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, function, &c, &handler, &frame, 0);
        relocate(c.Rbp); relocate(c.Rbx); relocate(c.Rsi); relocate(c.Rdi); relocate(c.R12); relocate(c.R13); relocate(c.R14); relocate(c.R15);
    }
    t.frames[head] = depth;
    ++t.samples;
}

// The function an address lies in; `inner` addresses are return addresses, so the call itself is one byte before.
const std::string& nameOf(unsigned long long address)
{
    static std::map<unsigned long long, std::string> names;
    const auto found = names.find(address);
    if (found != names.end())
        return found->second;
    static const bool symbols = [] { SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS); return SymInitialize(GetCurrentProcess(), 0, TRUE) != FALSE; }();
    std::string name;
    HMODULE module = 0;
    char path[MAX_PATH] = "";
    const char* file = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(address), &module) && GetModuleFileNameA(module, path, sizeof(path)))
    {
        file = std::strrchr(path, '\\');
        file = file ? file + 1 : path;
    }
    alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO) + 512] = {};
    SYMBOL_INFO* const symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 offset = 0;
    if (symbols && SymFromAddr(GetCurrentProcess(), address, &offset, symbol))
    {
        name = symbol->Name;
        const char* const drop[] = { "dice::hfe::dx9rend::", "dice::hfe::", "`anonymous namespace'::" };
        for (const char* part : drop)
            for (std::size_t at; (at = name.find(part)) != std::string::npos; )
                name.erase(at, std::strlen(part));
        if (name.size() > 110)
            name.resize(110);
        if (_stricmp(file, "RendDX9.dll") != 0)
            name = std::string(file) + "!" + name;
    }
    else
    {
        char text[64];
        std::snprintf(text, sizeof(text), "+0x%llx", module ? (address - reinterpret_cast<unsigned long long>(module)) & ~255ull : address);
        name = std::string(file) + text;        // no symbols: pieces of 256 bytes
    }
    return names.emplace(address, name).first->second;
}

struct Node { unsigned int samples = 0; std::map<std::string, Node> calls; };

void printTree(const std::string& thread, const Node& node, unsigned int all, unsigned int depth)
{
    std::vector<std::pair<unsigned int, const std::string*>> order;
    for (const auto& call : node.calls)
        if (100.0 * call.second.samples / all >= kTreeShare)
            order.push_back(std::make_pair(call.second.samples, &call.first));
    std::sort(order.begin(), order.end(), [](const std::pair<unsigned int, const std::string*>& a, const std::pair<unsigned int, const std::string*>& b) { return a.first > b.first; });
    for (const auto& entry : order)
    {
        std::fprintf(stderr, "[TEMP sampler] %s tree %5.1f %*s%s\n", thread.c_str(), 100.0 * entry.first / all, static_cast<int>(depth), "", entry.second->c_str());
        printTree(thread, node.calls.at(*entry.second), all, depth + 1);
    }
}

void report(Target& t)
{
    if (!t.samples)
        return;
    std::map<std::string, unsigned int> self, inclusive;
    Node root;
    root.samples = t.samples;
    for (std::size_t at = 0; at < t.frames.size(); )
    {
        const std::size_t depth = static_cast<std::size_t>(t.frames[at++]);
        std::set<std::string> seen;
        std::vector<const std::string*> names;
        for (std::size_t i = 0; i < depth; ++i)
        {
            const std::string& name = nameOf(t.frames[at + i] - (i ? 1u : 0u));
            if (!i)
                ++self[name];
            if (seen.insert(name).second)
                ++inclusive[name];
            names.push_back(&name);
        }
        Node* node = &root;
        for (std::size_t i = depth; i-- > 0; )
        {
            node = &node->calls[*names[i]];
            ++node->samples;
        }
        at += depth;
    }
    std::fprintf(stderr, "[TEMP sampler] %s: %u samples (%u without a stack)\n", t.name.c_str(), t.samples, t.failed);
    const auto table = [&](const char* title, const std::map<std::string, unsigned int>& of, std::size_t most)
    {
        std::vector<std::pair<unsigned int, const std::string*>> order;
        for (const auto& entry : of)
            order.push_back(std::make_pair(entry.second, &entry.first));
        std::sort(order.begin(), order.end(), [](const std::pair<unsigned int, const std::string*>& a, const std::pair<unsigned int, const std::string*>& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < order.size() && i < most; ++i)
            std::fprintf(stderr, "[TEMP sampler] %s %s %5.2f  %s\n", t.name.c_str(), title, 100.0 * order[i].first / t.samples, order[i].second->c_str());
    };
    table("self", self, 70);
    table("with calls", inclusive, 110);
    printTree(t.name, root, t.samples, 0);
    std::fflush(stderr);
    t.frames.clear();
    t.samples = t.failed = 0;
}

std::string threadName(HANDLE thread)
{
    typedef HRESULT (WINAPI* Get)(HANDLE, PWSTR*);
    static const Get get = reinterpret_cast<Get>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetThreadDescription"));
    PWSTR text = 0;
    std::string name;
    if (get && SUCCEEDED(get(thread, &text)) && text)
    {
        for (const wchar_t* c = text; *c; ++c)
            name.push_back(*c < 128 ? static_cast<char>(*c) : '?');
        LocalFree(text);
    }
    return name;
}

bool known(unsigned long id)
{
    for (const Target* t : g_targets)
        if (t->id == id)
            return true;
    return id == GetCurrentThreadId();
}

void addTarget(unsigned long id, const char* name)
{
    if (known(id))
        return;
    const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
    if (!thread)
        return;
    Target* const t = new Target;
    t->thread = thread;
    t->id = id;
    t->name = name ? name : threadName(thread);
    if (!name && t->name.compare(0, 3, "bf2") != 0 && t->name.compare(0, 3, "ctx") != 0)
    {
        CloseHandle(thread);
        delete t;
        return;
    }
    g_targets.push_back(t);
}

void addNamedThreads()
{
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return;
    THREADENTRY32 e = { sizeof(e) };
    for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e))
        if (e.th32OwnerProcessID == GetCurrentProcessId())
            addTarget(e.th32ThreadID, 0);
    CloseHandle(snap);
}

DWORD WINAPI samplerMain(LPVOID parameter)
{
    const bool all = std::atoi(std::getenv("BF2_DX_SAMPLER")) >= 2;
    addTarget(static_cast<unsigned long>(reinterpret_cast<std::size_t>(parameter)), "draw");
    if (all && ::dice::hfe::mt::table().gameThread)
        addTarget(static_cast<unsigned long>(::dice::hfe::mt::table().gameThread), "game");
    LARGE_INTEGER hz, now, next, lastReport, lastScan;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&now);
    next = lastReport = lastScan = now;
    static Copy copy;
    for (;;)
    {
        // Sleep(1) rounds to the timer tick: the last part of the wait is awake.
        next.QuadPart += hz.QuadPart / 1000;
        do
        {
            QueryPerformanceCounter(&now);
            if (next.QuadPart - now.QuadPart > hz.QuadPart / 500)
                Sleep(1);
            else
                YieldProcessor();
        } while (now.QuadPart < next.QuadPart);
        if (now.QuadPart - next.QuadPart > hz.QuadPart / 100)
            next = now;                         // after a report: no burst
        for (Target* const t : g_targets)
        {
            takeCopy(*t, copy);
            if (copy.valid && copy.size)
                unwind(*t, copy);
            else
                ++t->failed;
        }
        if (all && now.QuadPart - lastScan.QuadPart > 5 * hz.QuadPart)
        {
            addNamedThreads();
            lastScan = now;
        }
        if (now.QuadPart - lastReport.QuadPart > 20 * hz.QuadPart)
        {
            for (Target* const t : g_targets)
                report(*t);
            QueryPerformanceCounter(&lastReport);
        }
    }
}

} // anonymous namespace

/// Draw thread, once per frame: starts the sampler on the first call when BF2_DX_SAMPLER is set.
void drawSamplerStart(unsigned long threadId)
{
    static const bool started = [threadId]
    {
        const char* const text = std::getenv("BF2_DX_SAMPLER");
        if (!text || !std::atoi(text))
            return false;
        const HANDLE thread = CreateThread(0, 0, &samplerMain, reinterpret_cast<LPVOID>(static_cast<std::size_t>(threadId)), 0, 0);
        if (thread)
        {
            SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);
            CloseHandle(thread);
        }
        return true;
    }();
    (void)started;
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#else

namespace dice { namespace hfe { namespace dx9rend { void drawSamplerStart(unsigned long) {} } } }

#endif

#endif // BF2_IMAGE_RENDDX9
