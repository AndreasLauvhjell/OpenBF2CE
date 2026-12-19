// [TEMP] [CHOSEN, not recovered] File output of the 003 performance data log: lines go into memory and a thread of its
// own writes them in one block, so no game thread waits for the disk. [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef CORE_PERFDATA003WRITER_H
#define CORE_PERFDATA003WRITER_H

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>

namespace dice {
namespace hfe {
namespace perfdata003 {

class Writer
{
public:
    // File name: BF2_LOG_PERFDATA, else the value of `sibling` (another log variable of the start bats) with `part`
    // replaced by "perfdata", else `fallback` in the working directory.
    Writer(const char* sibling, const char* part, const char* fallback) : m_file(0)
    {
        std::string path;
        const char* const own = std::getenv("BF2_LOG_PERFDATA");
        const char* const other = std::getenv(sibling);
        if (own && *own)
            path = own;
        else if (other && *other)
        {
            path = other;
            const std::string::size_type at = path.rfind(part);
            if (at == std::string::npos)
                path += ".perfdata.log";
            else
                path.replace(at, std::string(part).size(), "perfdata");
        }
        else
            path = fallback;
        m_file = std::fopen(path.c_str(), "w");
        std::fprintf(stderr, "[perfdata] log %s: %s\n", m_file ? "open" : "FAILED to open", path.c_str());
        if (m_file)
            std::thread([this]() { run(); }).detach();      // the writer is never destroyed
    }

    bool ok() const { return m_file != 0; }

    void write(const std::string& text)
    {
        if (!m_file)
            return;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_text += text;
        }
        m_wake.notify_one();
    }

private:
    void run()
    {
        for (;;)
        {
            std::string text;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_wake.wait(lock, [this]() { return !m_text.empty(); });
                text.swap(m_text);
            }
            std::fwrite(text.data(), 1, text.size(), m_file);
            std::fflush(m_file);
        }
    }

    std::FILE*              m_file;
    std::mutex              m_mutex;
    std::condition_variable m_wake;
    std::string             m_text;
};

// Local time as HH:MM:SS.
inline std::string clockText()
{
    char out[16] = "";
    const std::time_t t = std::time(0);
    const std::tm* const local = std::localtime(&t);
    if (local)
        std::strftime(out, sizeof(out), "%H:%M:%S", local);
    return out;
}

} } }

#endif
