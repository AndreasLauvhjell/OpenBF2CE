// Code/Tools/BF2Editor/App/LongTask.cpp - see LongTask.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/LongTask.h"

#include "Core/Mt/EditorJobs.h"
#include "Framework/EditorLog.h"

#include <windows.h>

#include <cfloat>
#include <cstring>
#include <thread>

namespace bf2editor
{

namespace
{

const int kPicturesPerSecond = 30;          // BF2_EDITOR_MT taskFps=N: another number

long long counter()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

double secondsSince(long long start)
{
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    return static_cast<double>(counter() - start) / static_cast<double>(frequency.QuadPart);
}

struct LongCommand
{
    const char* name;
    const char* title;
};

const LongCommand kCommands[] = {
    { "EditorLighting.lightmaps", "Generating lightmaps" },
    { "EditorLevel.pack",         "Packing the level" },
    { "EditorLevel.save",         "Saving the level" },
    { "EditorLevel.resave",       "Saving the level" },
};

const LongCommand* longCommand(const std::string& line)
{
    const std::string name = line.substr(0, line.find(' '));
    for (size_t i = 0; i < sizeof(kCommands) / sizeof(kCommands[0]); ++i)
        if (_stricmp(name.c_str(), kCommands[i].name) == 0)
            return &kCommands[i];
    return 0;
}

} // namespace

LongTask& LongTask::instance()
{
    static LongTask task;
    return task;
}

LongTask::LongTask()
    : m_served(false), m_queued(false), m_running(false), m_aside(false), m_cancel(false), m_failed(false), m_mainThread(0),
      m_progress(), m_started(0), m_lastPicture(0), m_pictures(0), m_longestWait(0.0)
{
}

void LongTask::setServed(bool served)
{
    m_served = served && dice::hfe::mt::editorOption("task", 1) != 0;
    m_mainThread = GetCurrentThreadId();
}

bool LongTask::takes(const std::string& line) const
{
    return m_served && !m_queued && longCommand(line) != 0;
}

void LongTask::queue(const std::string& line, const Done& done)
{
    m_line = line;
    m_done = done;
    m_queued = true;
}

void LongTask::run(const Picture& picture)
{
    m_progress.title = longCommand(m_line)->title;
    m_progress.status.clear();
    m_progress.percent = -1.0f;
    m_progress.cancellable = false;
    m_cancel = false;
    m_picture = picture;
    m_pictures = 0;
    m_longestWait = 0.0;
    m_started = m_lastPicture = counter();
    m_running = true;
    const ConsoleLineResult result = runConsoleLine(m_line);
    m_running = false;
    const double last = secondsSince(m_lastPicture);
    logLine(LogLevel::Info, "long command: done in %.1f s, %d pictures, the longest wait for one was %.0f ms",
            secondsSince(m_started), m_pictures, (last > m_longestWait ? last : m_longestWait) * 1000.0);
    m_picture = Picture();
    m_queued = false;
    m_failed = result.failed;
    const Done done = m_done;
    m_done = Done();
    if (done)
        done(result);
}

LongTask::Progress LongTask::progress() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    Progress now = m_progress;
    now.seconds = secondsSince(m_started);
    now.cancelling = m_cancel;
    return now;
}

void LongTask::requestCancel()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_cancel = m_cancel || m_progress.cancellable;
}

bool LongTask::takeFailed()
{
    const bool failed = m_failed;
    m_failed = false;
    return failed;
}

void LongTask::describe(const std::string& status, float percent, bool cancellable)
{
    if (!m_running)
        return;
    std::lock_guard<std::mutex> lock(m_mutex);
    m_progress.status = status;
    m_progress.percent = percent;
    m_progress.cancellable = cancellable;
}

void LongTask::drawWhenDue()
{
    const double waited = secondsSince(m_lastPicture);
    static const double every = 1.0 / dice::hfe::mt::editorOption("taskFps", kPicturesPerSecond);
    if (waited < every)
        return;
    m_longestWait = waited > m_longestWait ? waited : m_longestWait;
    ++m_pictures;
    m_picture();
    m_lastPicture = counter();
}

bool LongTask::yield(const std::string& status, float percent)
{
    if (!m_running)
        return true;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_progress.status = status;
        m_progress.percent = percent;
    }
    if (GetCurrentThreadId() == m_mainThread)
        drawWhenDue();
    return !cancelled();
}

bool LongTask::cancelled() const
{
    if (!m_running)
        return false;
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_cancel;
}

void LongTask::aside(const std::function<void()>& work)
{
    if (!m_running || m_aside || GetCurrentThreadId() != m_mainThread || !dice::hfe::mt::editorOption("aside", 1))
    {
        work();
        return;
    }
    const HANDLE ended = CreateEventA(0, TRUE, FALSE, 0);
    if (!ended)
    {
        work();
        return;
    }
    m_aside = true;
    const unsigned floatControl = _controlfp(0, 0);
    std::thread thread([&work, ended, floatControl]() {
        dice::hfe::mt::enterEngineThread("bf2-editor-task");
#if defined(_M_X64)
        _controlfp(floatControl, _MCW_DN | _MCW_EM | _MCW_RC);
#else
        _controlfp(floatControl, _MCW_DN | _MCW_EM | _MCW_RC | _MCW_PC);
#endif
        dice::hfe::mt::editorJobOwner() = dice::hfe::mt::currentThreadId();     // the pool is this thread's meanwhile
        work();
        dice::hfe::mt::editorJobOwner() = 0;
        SetEvent(ended);
    });
    while (WaitForSingleObject(ended, 5) == WAIT_TIMEOUT)
        drawWhenDue();
    thread.join();
    CloseHandle(ended);
    m_aside = false;
}

void runLongLine(const std::string& line, const LongTask::Done& done)
{
    if (longTask().takes(line))
        longTask().queue(line, done);
    else
        done(runConsoleLine(line));
}

} // namespace bf2editor
