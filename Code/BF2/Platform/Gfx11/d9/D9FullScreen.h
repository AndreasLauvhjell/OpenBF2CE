// [CHOSEN, not recovered] Alt+Tab out of a full screen game, DX11 and DX12.
//
// Direct3D 9 watches the window of a full screen device by itself: it minimises the window when another program comes in front and gives the
// screen back. The game relies on that, it only stops drawing (Window::wndProc, WM_ACTIVATEAPP). DXGI does nothing with DXGI_MWA_NO_WINDOW_CHANGES,
// so the last picture of the game stayed on top of everything.
//
// This class does the part of Direct3D 9. It stands in front of the window procedure of the game:
// - The game loses the focus: from now on nothing is shown (bf2rhi::Device::hideWindow), and the window is minimised.
// - A moment later, from a timer and never inside a message of DXGI: the swap chain leaves full screen, so the desktop gets its own resolution back.
// - The game is in front again and not minimised: a new swap chain in full screen.
// No texture, buffer or shader is lost, so the engine does not have to restore anything.
//
// All of it runs on the thread of the window, which is the game thread. BF2_DX_FULLSCREENFOCUS=0 turns it off.
#pragma once
#include <windows.h>
#include <cstdlib>
#include <functional>
#include <utility>

namespace bf2d9 {

class FullScreenFocus {
public:
    enum Turn { Leave, Enter };
    // hide: any time, must not wait. turn: false = not possible now, ask again.
    FullScreenFocus(std::function<void(bool)> hide, std::function<bool(Turn)> turn) : hide_(std::move(hide)), turn_(std::move(turn)) {}
    ~FullScreenFocus() { release(); }
    FullScreenFocus(const FullScreenFocus&) = delete;
    FullScreenFocus& operator=(const FullScreenFocus&) = delete;

    // True while another program is in front of the full screen game.
    bool away() const { return away_; }

    // Around the making of a swap chain. It can move the focus for a moment, which is not the player who leaves.
    void begin() { busy_ = true; }
    // Any thread: asks for a new swap chain in full screen (Turn::Enter), as after Alt+Tab. False: this class does not watch a window.
    bool again() { const HWND window = window_; return window && PostMessageA(window, WM_TIMER, AgainId, 0); }
    void end(HWND window, bool fullscreen)
    {
        busy_ = false;
        const bool left = leftWhileBusy_;
        leftWhileBusy_ = false;
        const char* const wish = std::getenv("BF2_DX_FULLSCREENFOCUS");
        if (!fullscreen || !IsWindow(window) || (wish && wish[0] == '0')) { release(); return; }
        if (window != window_) {
            release();
            if (watched() || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return;
            window_ = window;
            watched() = this;
            before_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&FullScreenFocus::procedure)));
        }
        const HWND front = GetForegroundWindow();
        arrive();
        if (left && front && GetWindowThreadProcessId(front, nullptr) != GetCurrentThreadId()) leave();      // the player did leave in the meantime
    }

private:
    static const UINT_PTR TimerId = 0xBF2D, AgainId = 0xBF2E;
    static FullScreenFocus*& watched() { static FullScreenFocus* one = nullptr; return one; }

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l)
    {
        FullScreenFocus* const self = watched();
        if (!self || self->window_ != window) return DefWindowProcA(window, message, w, l);
        const WNDPROC before = self->before_;
        if (message == WM_ACTIVATEAPP && self->busy_) {
            self->leftWhileBusy_ = !w;
        } else if (message == WM_ACTIVATEAPP && !self->closing_) {
            if (!w) self->leave();
            else { self->away_ = false; self->ask(Enter); }
        } else if (message == WM_TIMER && w == TimerId) {
            self->tick();
            return 0;
        } else if (message == WM_TIMER && w == AgainId) {
            if (!self->away_ && !self->closing_) self->ask(Enter);      // away: the way back makes one
            return 0;
        } else if (message == WM_DESTROY) {
            self->closing_ = true;
        } else if (message == WM_NCDESTROY) {
            self->release();
        }
        return CallWindowProcA(before, window, message, w, l);
    }

    void leave()
    {
        if (away_) return;
        away_ = true;
        hide_(true);
        ShowWindow(window_, SW_SHOWMINNOACTIVE);
        ask(Leave);
    }
    void arrive()                                         // there is a new swap chain
    {
        away_ = false;
        hide_(false);
        KillTimer(window_, TimerId);
    }
    void ask(Turn turn)
    {
        wanted_ = turn;
        SetTimer(window_, TimerId, 20, nullptr);
    }
    void tick()
    {
        if (busy_ || closing_) return;
        if (wanted_ == Enter && (IsIconic(window_) || GetForegroundWindow() != window_)) return;      // not yet; the timer comes again
        if (turn_(wanted_) && window_) KillTimer(window_, TimerId);
    }
    void release()
    {
        if (!window_) return;
        const HWND window = window_;
        window_ = nullptr;
        watched() = nullptr;
        away_ = false;
        hide_(false);
        if (!IsWindow(window)) return;
        KillTimer(window, TimerId);
        if (reinterpret_cast<WNDPROC>(GetWindowLongPtrA(window, GWLP_WNDPROC)) == &FullScreenFocus::procedure)
            SetWindowLongPtrA(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(before_));
    }

    std::function<void(bool)> hide_;
    std::function<bool(Turn)> turn_;
    HWND window_ = nullptr;
    WNDPROC before_ = nullptr;
    Turn wanted_ = Enter;
    bool away_ = false, busy_ = false, leftWhileBusy_ = false, closing_ = false;
};

} // namespace bf2d9
