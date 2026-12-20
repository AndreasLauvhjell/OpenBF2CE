// [CHOSEN, not recovered] Long editor commands (lightmaps, packing, saving) that keep the window alive: it answers, shows
// how far the command is and can cancel it. Editor-only code (D3).
//
// One command runs at a time, after the frame that asked for it. Two ways keep the window going meanwhile:
//   - aside(): work that needs no Direct3D device (reading, packing, encoding and writing files) runs on one extra thread,
//     "bf2-editor-task", while the main thread pumps messages and draws;
//   - yield(): work on the device stays on the main thread, and a picture is drawn between two batches. The device
//     so never changes threads.
// A picture is the window as it was when the command started, with a progress box. The level, the session and the panels
// are not touched by it, so the command writes the same files as without a window.
// Measured (Strike_at_Karkand, RX 7900 XTX): a lightmap trace takes a fifth longer under a window that is visible and
// answers Windows than under a hidden one or one that has stopped answering, with one picture a second or a hundred.
// BF2_EDITOR_MT: task=0 runs every command as before (the window stands still); taskScripts=1 takes script lines here too.
#ifndef BF2EDITOR_APP_LONGTASK_H
#define BF2EDITOR_APP_LONGTASK_H

#include "Framework/EditorConfig.h"

#include "Framework/EditorConsole.h"

#include <functional>
#include <mutex>
#include <string>

namespace bf2editor
{

class LongTask
{
public:
    typedef std::function<void(const ConsoleLineResult&)> Done;
    typedef std::function<void()> Picture;          // pumps the messages and draws

    struct Progress
    {
        std::string title;
        std::string status;
        float       percent;        // below 0: unknown
        double      seconds;        // since the command started
        bool        cancellable;
        bool        cancelling;
    };

    static LongTask& instance();

    // The frame loop, main thread. It announces that it serves commands (and that it no longer does).
    void setServed(bool served);
    // True when `line` is a long command and can be queued now.
    bool takes(const std::string& line) const;
    // Queues the console line; `done` gets its answer.
    void queue(const std::string& line, const Done& done);
    bool queued() const { return m_queued; }        // waits for its frame, or runs
    // Runs the queued command to its end, with about 30 pictures a second.
    void run(const Picture& picture);
    Progress progress() const;
    void requestCancel();
    // The answer of the last command failed (read once).
    bool takeFailed();

    // For the commands. Outside a served command they change nothing: yield() is true, aside() calls `work` here.
    bool running() const { return m_running; }
    void describe(const std::string& status, float percent, bool cancellable);
    // Main thread. Reports the progress and draws when a picture is due. False: the user cancelled.
    bool yield(const std::string& status, float percent);
    bool cancelled() const;
    // Main thread. Runs `work` on the task thread and draws until it ends. It may use the job pool, not the device.
    void aside(const std::function<void()>& work);

private:
    LongTask();
    LongTask(const LongTask&);
    LongTask& operator=(const LongTask&);
    void drawWhenDue();

    mutable std::mutex    m_mutex;          // m_progress and m_cancel
    bool                  m_served;
    bool                  m_queued;
    bool                  m_running;
    bool                  m_aside;          // work runs on the task thread
    bool                  m_cancel;
    bool                  m_failed;
    unsigned long         m_mainThread;
    std::string           m_line;
    Done                  m_done;
    Picture               m_picture;
    Progress              m_progress;
    long long             m_started;        // performance counter
    long long             m_lastPicture;
    int                   m_pictures;       // [TEMP] for the log line at the end
    double                m_longestWait;
};

inline LongTask& longTask() { return LongTask::instance(); }

// Runs the console line: as a long command when it is one and the frame loop serves them, else here and now.
void runLongLine(const std::string& line, const LongTask::Done& done);

} // namespace bf2editor

#endif // BF2EDITOR_APP_LONGTASK_H
