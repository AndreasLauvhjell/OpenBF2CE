// Code/Tools/BF2Editor/App/LoadingWindow.cpp - see LoadingWindow.h. Editor-only code (D3).
#include "Framework/EditorConfig.h"
#include "App/LoadingWindow.h"

#include "Core/Mt/EditorJobs.h"

#include <cstdio>

namespace bf2editor
{

namespace
{
const char kClass[] = "BF2EditorLoading";
const int  kWidth = 460, kHeight = 120;
const DWORD kTickMs = 33;
}

LoadingWindow::LoadingWindow()
    : m_stop(0), m_started(0)
{
}

void LoadingWindow::open(HWND over, const std::string& title)
{
    if (m_stop || !dice::hfe::mt::editorOption("splash", 1))
        return;
    RECT area;
    if (!GetWindowRect(over, &area))
        return;
    m_stop = CreateEventA(0, TRUE, FALSE, 0);
    if (!m_stop)
        return;
    m_title = title;
    m_step = "Starting the engine";
    m_started = GetTickCount();
    m_thread = std::thread([this, area]() { run(area); });
}

void LoadingWindow::setStep(const std::string& step)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_step = step;
}

void LoadingWindow::close()
{
    if (!m_stop)
        return;
    SetEvent(m_stop);
    m_thread.join();
    CloseHandle(m_stop);
    m_stop = 0;
}

void LoadingWindow::run(RECT over)
{
    dice::hfe::mt::setThreadName("bf2-editor-loading");
    WNDCLASSA type = {};
    type.lpfnWndProc = &LoadingWindow::windowProc;
    type.hInstance = GetModuleHandleA(0);
    type.lpszClassName = kClass;
    type.hCursor = LoadCursor(0, IDC_APPSTARTING);
    RegisterClassA(&type);
    const int x = (over.left + over.right - kWidth) / 2, y = (over.top + over.bottom - kHeight) / 2;
    const HWND window = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kClass, "", WS_POPUP, x, y, kWidth, kHeight, 0,
                                        0, type.hInstance, this);
    if (!window)
        return;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    for (;;)
    {
        const DWORD woke = MsgWaitForMultipleObjects(1, &m_stop, FALSE, kTickMs, QS_ALLINPUT);
        if (woke == WAIT_OBJECT_0)
            break;
        MSG message;
        while (PeekMessageA(&message, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&message);
        if (woke == WAIT_TIMEOUT)
            InvalidateRect(window, 0, FALSE);
    }
    DestroyWindow(window);
}

LRESULT CALLBACK LoadingWindow::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
        SetWindowLongPtrA(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTA*>(lParam)->lpCreateParams));
    LoadingWindow* const self = reinterpret_cast<LoadingWindow*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self && message == WM_PAINT)
    {
        self->paint(hwnd);
        return 0;
    }
    if (message == WM_ERASEBKGND)
        return 1;
    return DefWindowProcA(hwnd, message, wParam, lParam);
}

void LoadingWindow::paint(HWND hwnd)
{
    std::string title, step;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        title = m_title;
        step = m_step;
    }
    const DWORD elapsed = GetTickCount() - m_started;
    char time[32];
    std::snprintf(time, sizeof(time), "%.1f s", elapsed / 1000.0);

    PAINTSTRUCT paint;
    const HDC screen = BeginPaint(hwnd, &paint);
    const HDC dc = CreateCompatibleDC(screen);              // drawn whole, then copied: no flicker
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, kWidth, kHeight);
    const HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    const HBRUSH back = CreateSolidBrush(RGB(38, 42, 50)), edge = CreateSolidBrush(RGB(90, 98, 112));
    const HBRUSH track = CreateSolidBrush(RGB(55, 60, 70)), bar = CreateSolidBrush(RGB(66, 150, 250));
    RECT all = { 0, 0, kWidth, kHeight };
    FillRect(dc, &all, back);
    FrameRect(dc, &all, edge);
    SetBkMode(dc, TRANSPARENT);
    const HGDIOBJ oldFont = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    RECT line = { 20, 18, kWidth - 20, 38 };
    SetTextColor(dc, RGB(235, 238, 242));
    DrawTextA(dc, title.c_str(), -1, &line, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    RECT under = { 20, 46, kWidth - 90, 66 }, right = { kWidth - 90, 46, kWidth - 20, 66 };
    SetTextColor(dc, RGB(165, 172, 184));
    DrawTextA(dc, step.c_str(), -1, &under, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    DrawTextA(dc, time, -1, &right, DT_RIGHT | DT_SINGLELINE);
    RECT whole = { 20, 84, kWidth - 20, 92 };
    FillRect(dc, &whole, track);
    const int length = 100, room = whole.right - whole.left - length;
    const int phase = static_cast<int>(elapsed / 3) % (2 * room);
    RECT moving = whole;
    moving.left += phase < room ? phase : 2 * room - phase;
    moving.right = moving.left + length;
    FillRect(dc, &moving, bar);
    BitBlt(screen, 0, 0, kWidth, kHeight, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBitmap);
    DeleteObject(bitmap);
    DeleteObject(back);
    DeleteObject(edge);
    DeleteObject(track);
    DeleteObject(bar);
    DeleteDC(dc);
    EndPaint(hwnd, &paint);
}

} // namespace bf2editor
