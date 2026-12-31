// [CHOSEN, not recovered] See ShaderLater.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ShaderLater.h"
#include "Sm5Compiler.h"
#include "../rhi/RhiSixTwin.h"
#include <windows.h>
#include <process.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>

namespace bf2gfx11 {
namespace {

const char kSuffix[] = ".todo";
const char kMagic[] = "BF2TODO1";
const unsigned kStackBytes = 8u * 1024u * 1024u;       // the HLSL compiler recurses deeply on long expressions

struct Later {
    std::mutex mutex;                   // guards noted, waiting, searched, running
    std::set<std::string> noted;        // paths of this process: noted, or found in the store
    std::deque<std::string> waiting;
    bool searched = false;
    unsigned running = 0;
    unsigned generation = 0;            // moves with every stop, so that an old thread does not go on after a new start
    std::atomic<unsigned> done{ 0 }, failed{ 0 };
    std::mutex tellMutex;               // guards told; held while it runs, so nobody is told after setShaderBetter(nullptr)
    std::function<void(const uint64_t*, const uint64_t*)> told;
};
Later& later() { static Later& l = *new Later; return l; }   // never destroyed: a thread may still compile while the process ends

unsigned laterThreads()
{
    static const unsigned n = [] {
        const char* const v = std::getenv("BF2_SHADER_LATER");
        return v && *v ? static_cast<unsigned>((std::min)((std::max)(std::atoi(v), 0), 4)) : 2u;
    }();
    return n;
}

// The checksum in a DXBC container; zeros when it is none.
void checksum(const std::vector<uint8_t>& bytecode, uint64_t out[2])
{
    out[0] = out[1] = 0;
    if (bytecode.size() >= 32 && !std::memcmp(bytecode.data(), "DXBC", 4)) std::memcpy(out, bytecode.data() + 4, 16);
}

// `quick` stays zero for a note of an older version.
bool readNote(const std::string& path, std::string& entry, uint32_t& stage, std::string& text, uint64_t quick[2])
{
    std::ifstream file(path + kSuffix, std::ios::binary);
    std::string magic;
    size_t size = 0;
    if (!(file >> magic >> stage >> entry >> size) || magic != kMagic || size > 64u * 1024u * 1024u) return false;
    file.get();                         // the line end
    text.resize(size);
    if (!size || !file.read(&text[0], static_cast<std::streamsize>(size))) return false;
    uint64_t sum[2];
    if (file.read(reinterpret_cast<char*>(sum), sizeof sum)) std::memcpy(quick, sum, sizeof sum);
    return true;
}

void work(unsigned generation)
{
    Later& l = later();
    for (;;) {
        std::string path;
        {
            std::lock_guard<std::mutex> lock(l.mutex);
            if (l.waiting.empty() || l.generation != generation) {
                if (l.generation == generation && --l.running == 0) {
                    std::fprintf(stderr, "[shader later] all done: %u optimised, %u failed\n", l.done.load(), l.failed.load());
                    std::fflush(stderr);
                }
                return;
            }
            path = l.waiting.front();
            l.waiting.pop_front();
        }
        std::string entry, text, error;
        uint32_t stage = 0;
        uint64_t quick[2] = {}, full[2];
        std::vector<uint8_t> bytecode;
        bool ok = false;
        if (readNote(path, entry, stage, text, quick)) {
            try { ok = compileForStore(path, text, entry, stage, bytecode, error); }      // reads it when it was made in the meantime
            catch (...) {}
        }
        checksum(bytecode, full);
        if (ok && (quick[0] | quick[1]) && (full[0] | full[1])) {
            std::lock_guard<std::mutex> lock(l.tellMutex);
            if (l.told) l.told(quick, full);
        }
        if (!ok) ok = GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (ok) ++l.done; else ++l.failed;
        DeleteFileA((path + kSuffix).c_str());      // also after a failure: the quick form stays in use, and the next quick answer notes the shader again
    }
}

unsigned __stdcall threadMain(void* argument)
{
    work(static_cast<unsigned>(reinterpret_cast<uintptr_t>(argument)));
    return 0;
}

} // namespace

void shaderLaterAdd(const std::string& path, const std::string& entry, uint32_t stage, const std::string& text, const std::vector<uint8_t>& quick)
{
    Later& l = later();
    {
        std::lock_guard<std::mutex> lock(l.mutex);
        if (!l.noted.insert(path).second) return;
    }
    const std::string note = path + kSuffix;
    if (GetFileAttributesA(note.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const std::string temporary = note + "." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(GetCurrentThreadId());
        {
            std::ofstream file(temporary, std::ios::binary);
            file << kMagic << ' ' << stage << ' ' << entry << ' ' << text.size() << '\n';
            file.write(text.data(), static_cast<std::streamsize>(text.size()));
            uint64_t sum[2];
            checksum(quick, sum);
            file.write(reinterpret_cast<const char*>(sum), sizeof sum);
            if (!file) { file.close(); DeleteFileA(temporary.c_str()); return; }
        }
        if (!MoveFileExA(temporary.c_str(), note.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(temporary.c_str()); return; }
    }
    std::lock_guard<std::mutex> lock(l.mutex);
    l.waiting.push_back(path);
}

void setShaderBetter(std::function<void(const uint64_t[2], const uint64_t[2])> told)
{
    Later& l = later();
    std::lock_guard<std::mutex> lock(l.tellMutex);
    l.told = std::move(told);
}

void shaderLaterStart()
{
    if (!hasShaderCache() || !laterThreads()) return;
    Later& l = later();
    std::lock_guard<std::mutex> lock(l.mutex);
    if (!l.searched) {
        l.searched = true;
        WIN32_FIND_DATAA found;
        const HANDLE search = FindFirstFileA((shaderCacheFolder() + "\\*.dxbc" + kSuffix).c_str(), &found);
        if (search != INVALID_HANDLE_VALUE) {
            do {
                const std::string name = found.cFileName;
                if (name.size() <= sizeof(kSuffix) - 1 || name.compare(name.size() - (sizeof(kSuffix) - 1), std::string::npos, kSuffix) != 0) continue;    // a half-written one
                const std::string path = shaderCacheFolder() + "\\" + name.substr(0, name.size() - (sizeof(kSuffix) - 1));
                if (l.noted.insert(path).second) l.waiting.push_back(path);
            } while (FindNextFileA(search, &found));
            FindClose(search);
        }
    }
    if (l.waiting.empty() || l.running) return;
    // Shader model 6 draws: these forms are only read for their constants and textures, and the quick ones say the same. The notes stay in the store for a level load with model 5.
    if (bf2rhi::sixWanted() && !bf2rhi::sixCounts().failed.load()) {
        std::fprintf(stderr, "[shader later] %u shaders of model 5 are not optimised, because shader model 6 draws\n", static_cast<unsigned>(l.waiting.size()));
        std::fflush(stderr);
        return;
    }
    HMODULE self = nullptr;             // the code of this library stays loaded as long as a thread can run in it
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCSTR>(&shaderLaterStop), &self);
    for (unsigned i = 0; i < laterThreads(); ++i) {
        const uintptr_t handle = _beginthreadex(nullptr, kStackBytes, &threadMain, reinterpret_cast<void*>(static_cast<uintptr_t>(l.generation)),
                                                CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (!handle) break;
        const HANDLE thread = reinterpret_cast<HANDLE>(handle);
        SetThreadPriority(thread, THREAD_PRIORITY_IDLE);
        ++l.running;
        ResumeThread(thread);
        CloseHandle(thread);
    }
    std::fprintf(stderr, "[shader later] %u shaders wait for the optimiser, %u threads of idle priority (BF2_SHADER_LATER)\n", static_cast<unsigned>(l.waiting.size()), l.running);
    std::fflush(stderr);
}

void shaderLaterStop()
{
    Later& l = later();
    std::lock_guard<std::mutex> lock(l.mutex);
    ++l.generation;
    l.running = 0;
}

} // namespace bf2gfx11
