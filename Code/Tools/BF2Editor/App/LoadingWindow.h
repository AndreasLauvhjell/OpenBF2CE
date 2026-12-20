// [CHOSEN, not recovered] The small window that shows while the editor starts and opens a level. It has its own thread, so
// it moves and counts while the main thread loads. It draws with GDI only, never with the Direct3D device.
// BF2_EDITOR_MT splash=0 leaves it out. Editor-only code (D3).
#ifndef BF2EDITOR_APP_LOADINGWINDOW_H
#define BF2EDITOR_APP_LOADINGWINDOW_H

#include "Framework/EditorConfig.h"

#include <windows.h>

#include <mutex>
#include <string>
#include <thread>

namespace bf2editor
{

class LoadingWindow
{
public:
    LoadingWindow();
    ~LoadingWindow() { close(); }

    // Opens over the middle of `over`.
    void open(HWND over, const std::string& title);
    void setStep(const std::string& step);
    void close();

private:
    LoadingWindow(const LoadingWindow&);
    LoadingWindow& operator=(const LoadingWindow&);

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    void run(RECT over);
    void paint(HWND hwnd);

    std::thread   m_thread;
    HANDLE        m_stop;
    unsigned long m_started;
    std::mutex    m_mutex;      // the texts
    std::string   m_title;
    std::string   m_step;
};

} // namespace bf2editor

#endif // BF2EDITOR_APP_LOADINGWINDOW_H
