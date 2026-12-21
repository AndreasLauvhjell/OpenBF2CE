// [CHOSEN, not recovered] Win32 console backend modeled on the POSIX status display.
// Replace it when the Windows implementation is established. Preserve StatusMonitor's screen layout.
// This backend temporarily widens narrow consoles and paints relative to the visible window;
// the POSIX backend adopts the existing terminal size.

#include "StatusMonitorImpl.h"

#if defined(_WIN32)

#include <windows.h>
#include <conio.h>
#include <algorithm>
#include <cstdio>
#include <vector>

#include "StatusWindowSettings.h"      // [CHOSEN, not recovered] openbf2.sv.statusWindow.*
#include "../../IO/Console/Console.h"    // OldConsole::updateAsciiKey, and the mainConsole singleton

namespace dice {
namespace hfe {

namespace {

// Matches the posix backend's use of System::getWallClockTime (vptr+0x1C). Using the performance
// counter directly rather than routing through the System singleton keeps this file linkable on its
// own, which is what lets the status screen be exercised before the engine stands up.
double wallClockSeconds()
{
    static LARGE_INTEGER freq = { { 0, 0 } };
    if (freq.QuadPart == 0)
        QueryPerformanceFrequency(&freq);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)freq.QuadPart;
}

} // anonymous namespace

class StatusMonitorImpl_win32 : public StatusMonitorImpl
{
public:
    StatusMonitorImpl_win32();
    virtual ~StatusMonitorImpl_win32();

    virtual bool shouldUpdate(bool duringLoad);
    virtual void clearScreen();
    virtual void getDimensions(int& width, int& height);
    virtual void outputString(int x, int y, const std::string& text);
    virtual void flushToScreen();

private:
    void setPreferredSize(int width, int height);
    void readDimensions();

    HANDLE            m_out;
    int               m_originY;        // the visible window's TOP row in buffer coordinates
    int               m_refreshCount;
    double            m_lastUpdateTime;
    int               m_width;
    int               m_height;
    std::vector<char> m_cells;          // the back buffer: m_width * m_height characters
    std::vector<char> m_shown;          // what the screen holds now, to write only changed rows
    bool              m_repaintAll;     // the window moved or resized: clear and write every row
    void              fitBufferToWindow();
    void              applySwitches();
    unsigned          m_generation;     // status_window::generation() last applied
    bool              m_fitted;         // the buffer was shrunk to the window
    CONSOLE_SCREEN_BUFFER_INFO m_saved;
    bool              m_restoreSize;
};

// BF2VoipServer.exe 0x00403D00; identity only, this voice copy differs from the current implementation
StatusMonitorImpl_win32::StatusMonitorImpl_win32()
    : m_out(INVALID_HANDLE_VALUE)
    , m_originY(0)
    , m_refreshCount(0)
    , m_lastUpdateTime(-1000.0)     // same sentinel as posix - forces the first paint through
    , m_width(-1)
    , m_height(-1)
    , m_restoreSize(false)
    , m_repaintAll(true)
    , m_generation(status_window::generation())
    , m_fitted(false)
{
    m_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (m_out == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(m_out, &m_saved))
    {
        m_out = INVALID_HANDLE_VALUE;   // no console -> every method below no-ops, as posix does
        return;
    }

    // [CHOSEN, not recovered] Room for the expanded status screen (StatusMonitor.cpp): player tables,
    // kill feed and chat need at least 120 x 30; ask for 160 x 48, capped to what fits on the screen.
    {
        // [TEMP] [CHOSEN, not recovered] What Windows did with the size request, on stderr, so a terminal that
        // refuses it (Windows Terminal ignores resizes from programs) shows up in the log.
        // [RETIRE-WHEN: status-window-size-verified]
        CONSOLE_SCREEN_BUFFER_INFO before;
        GetConsoleScreenBufferInfo(m_out, &before);
        setPreferredSize(160, 48);
        CONSOLE_SCREEN_BUFFER_INFO after;
        GetConsoleScreenBufferInfo(m_out, &after);
        std::fprintf(stderr, "[TEMP statuswin] window %dx%d buffer %dx%d -> window %dx%d buffer %dx%d (asked 160x48)\n",
                     before.srWindow.Right - before.srWindow.Left + 1, before.srWindow.Bottom - before.srWindow.Top + 1,
                     before.dwSize.X, before.dwSize.Y,
                     after.srWindow.Right - after.srWindow.Left + 1, after.srWindow.Bottom - after.srWindow.Top + 1,
                     after.dwSize.X, after.dwSize.Y);
        std::fflush(stderr);
    }
    if (status_window::getFitBuffer())
        fitBufferToWindow();
    readDimensions();

    CONSOLE_CURSOR_INFO cursor;
    if (GetConsoleCursorInfo(m_out, &cursor))
    {
        cursor.bVisible = FALSE;        // ncurses hides the cursor for us; here it must be asked
        SetConsoleCursorInfo(m_out, &cursor);
    }
}

// BF2VoipServer.exe 0x00403F10; identity only, this voice copy differs from the current implementation
StatusMonitorImpl_win32::~StatusMonitorImpl_win32()
{
    if (m_out == INVALID_HANDLE_VALUE)
        return;

    CONSOLE_CURSOR_INFO cursor;
    if (GetConsoleCursorInfo(m_out, &cursor))
    {
        cursor.bVisible = TRUE;
        SetConsoleCursorInfo(m_out, &cursor);
    }

    if (m_restoreSize)
    {
        // Shrinking: window first, then buffer. The reverse order fails when the window would be
        // larger than the buffer.
        SMALL_RECT window = m_saved.srWindow;
        SetConsoleWindowInfo(m_out, TRUE, &window);
        SetConsoleScreenBufferSize(m_out, m_saved.dwSize);
    }
}

// [CHOSEN, not recovered] Makes the console buffer exactly as large as its window. A taller buffer
// keeps a scrollback: any line written to the console (a log line, a loading message) scrolls the
// buffer, and the status screen painted just before stays behind in it as an old picture.
void StatusMonitorImpl_win32::fitBufferToWindow()
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(m_out, &info))
        return;
    const SHORT w = (SHORT)(info.srWindow.Right - info.srWindow.Left + 1);
    const SHORT h = (SHORT)(info.srWindow.Bottom - info.srWindow.Top + 1);
    if (info.dwSize.X == w && info.dwSize.Y == h)
    {
        m_fitted = true;
        return;
    }
    SMALL_RECT window;
    window.Left = 0;
    window.Top = 0;
    window.Right = (SHORT)(w - 1);
    window.Bottom = (SHORT)(h - 1);
    // The window can only move to the buffer's top when it fits inside the current buffer, which
    // it does: it is no larger than the buffer already.
    SetConsoleWindowInfo(m_out, TRUE, &window);
    COORD size;
    size.X = w;
    size.Y = h;
    if (SetConsoleScreenBufferSize(m_out, size))
    {
        m_restoreSize = true;
        m_fitted = true;
    }
    else
    {
        std::fprintf(stderr, "[TEMP statuswin] SetConsoleScreenBufferSize %dx%d refused, error %lu\n",
                     (int)w, (int)h, (unsigned long)GetLastError());
        std::fflush(stderr);
    }
    m_repaintAll = true;
}

// [CHOSEN, not recovered] Follows a change of the openbf2.sv.statusWindow.* switches: the buffer is
// fitted to the window or given back its saved height, and the next flush clears and paints every row.
void StatusMonitorImpl_win32::applySwitches()
{
    m_generation = status_window::generation();
    if (status_window::getFitBuffer())
    {
        fitBufferToWindow();
    }
    else if (m_fitted)
    {
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (GetConsoleScreenBufferInfo(m_out, &info))
        {
            COORD size;
            size.X = info.dwSize.X;
            size.Y = m_saved.dwSize.Y > info.dwSize.Y ? m_saved.dwSize.Y : info.dwSize.Y;
            SetConsoleScreenBufferSize(m_out, size);
        }
        m_fitted = false;
    }
    readDimensions();
    m_repaintAll = true;
}

// [CHOSEN]. No posix counterpart - see the header block.
void StatusMonitorImpl_win32::setPreferredSize(int width, int height)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(m_out, &info))
        return;

    const int haveW = info.srWindow.Right - info.srWindow.Left + 1;
    const int haveH = info.srWindow.Bottom - info.srWindow.Top + 1;
    if (haveW >= width && haveH >= height)
        return;                         // already big enough; leave the user's console alone

    // [CHOSEN, not recovered] Never ask for a window larger than the screen can show; Windows then
    // refuses the whole resize.
    const COORD largest = GetLargestConsoleWindowSize(m_out);
    if (largest.X > 0 && width > largest.X)
        width = largest.X;
    if (largest.Y > 0 && height > largest.Y)
        height = largest.Y;
    if (haveW >= width && haveH >= height)
        return;

    const SHORT wantW = (SHORT)(haveW > width  ? haveW : width);
    const SHORT wantH = (SHORT)(haveH > height ? haveH : height);

    // Growing: buffer first, then window - the window may never exceed the buffer.
    COORD size;
    size.X = wantW;
    size.Y = info.dwSize.Y > wantH ? info.dwSize.Y : wantH;
    if (!SetConsoleScreenBufferSize(m_out, size))
        return;

    SMALL_RECT window;
    window.Left   = 0;
    window.Top    = info.srWindow.Top;
    window.Right  = (SHORT)(wantW - 1);
    window.Bottom = (SHORT)(info.srWindow.Top + wantH - 1);
    if (SetConsoleWindowInfo(m_out, TRUE, &window))
        m_restoreSize = true;
}

void StatusMonitorImpl_win32::readDimensions()
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(m_out, &info))
        return;

    const int width  = info.srWindow.Right  - info.srWindow.Left + 1;
    const int height = info.srWindow.Bottom - info.srWindow.Top  + 1;
    if (width != m_width || height != m_height || info.srWindow.Top != m_originY)
        m_repaintAll = true;            // old pictures stay in the buffer at the old size/position
    m_width  = width;
    m_height = height;
    m_originY = info.srWindow.Top;      // see flushToScreen - this is what makes (0,0) mean the
                                        // top-left of the visible window rather than of the buffer

    const size_t cells = (size_t)m_width * (size_t)m_height;
    if (m_cells.size() != cells)
        m_cells.assign(cells, ' ');
    if (m_shown.size() != cells)
        m_shown.assign(cells, '\0');   // nothing known to be on screen
}

// Mirrors StatusMonitorImpl_posix::shouldUpdate exactly, including the inverted-looking parameter
// and the fact that a keystroke both forwards AND forces a repaint. The key table is the console
// equivalent of the ncurses one: Windows delivers 0x00/0xE0 followed by a scan code for the keys
// ncurses reports as KEY_*.
// BF2VoipServer.exe 0x00404120; identity only, this voice copy differs from the current implementation
bool StatusMonitorImpl_win32::shouldUpdate(bool duringLoad)
{
    if (m_out == INVALID_HANDLE_VALUE)
        return false;

    const double now = wallClockSeconds();

    if (!duringLoad)
    {
        if (_kbhit())
        {
            // [CHOSEN, not recovered] Read the key as UTF-16 and hand the console its Windows-1252
            // (Latin-1) byte, the encoding the engine's text uses, so æøå/ÆØÅ/ü/ä typed in the server
            // window reach the console as they would from the game. _getch would give the console
            // window's OEM code page byte instead.
            const wint_t wide = _getwch();
            int c = (int)wide;
            // 0xE0 is both the extended-key prefix and U+00E0 (à); only the prefix has its scan
            // code already queued behind it.
            const bool extended = wide == 0x00 || (wide == 0xE0 && _kbhit());
            if (extended)
                c = 0xE0;
            else if (wide >= 0x80)
            {
                const wchar_t ch = (wchar_t)wide;
                char narrow = '?';
                BOOL lossy = FALSE;
                if (WideCharToMultiByte(1252, 0, &ch, 1, &narrow, 1, 0, &lossy) != 1 || lossy)
                    narrow = '?';
                c = (unsigned char)narrow;
            }
            int key = c;

            if (extended)                           // extended key: a second code follows
            {
                switch (_getwch())
                {
                case 72: key = 16; break;           // Up       -> ^P
                case 80: key = 14; break;           // Down     -> ^N
                case 73: key =  2; break;           // PageUp   -> ^B
                case 81: key =  6; break;           // PageDown -> ^F
                default: key =  0; break;
                }
            }
            else if (c == 8 || c == 127)
            {
                key = 8;
            }
            else if (c == 10 || c == 13)
            {
                key = 13;
            }

            // [CHOSEN] Allow standalone status-display tests before the console exists.
            // The POSIX implementation retains its original unconditional console access.
            if (key && io::mainConsole)
                io::mainConsole->updateAsciiKey((char)key);

            m_lastUpdateTime = now;
            return true;
        }
    }

    if (now - m_lastUpdateTime <= 0.5)              // the same 0.5 s floor as the ELF
        return false;

    m_lastUpdateTime = now;
    return true;
}

// BF2VoipServer.exe 0x00403AB0; identity only, this voice copy differs from the current implementation
void StatusMonitorImpl_win32::clearScreen()
{
    if (m_out == INVALID_HANDLE_VALUE)
        return;
    readDimensions();                               // a resized console must be picked up
    m_cells.assign(m_cells.size(), ' ');
}

// BF2VoipServer.exe 0x00403AD0; identity only, this voice copy differs from the current implementation
void StatusMonitorImpl_win32::getDimensions(int& width, int& height)
{
    width  = m_out == INVALID_HANDLE_VALUE ? -1 : m_width;
    height = m_out == INVALID_HANDLE_VALUE ? -1 : m_height;
}

// BF2VoipServer.exe 0x00403C00; identity only, this voice copy differs from the current implementation
void StatusMonitorImpl_win32::outputString(int x, int y, const std::string& text)
{
    if (m_out == INVALID_HANDLE_VALUE || m_cells.empty())
        return;
    // wmove returns ERR for an off-screen position and the posix backend then drops the write
    // entirely rather than clamping. Same here.
    if (x < 0 || y < 0 || x >= m_width || y >= m_height)
        return;

    const size_t row = (size_t)y * (size_t)m_width;
    size_t at = row + (size_t)x;
    const size_t rowEnd = row + (size_t)m_width;

    for (size_t i = 0; i < text.size() && at < rowEnd; ++i, ++at)
    {
        const char ch = text[i];
        m_cells[at] = (ch == '\t' || ch == '\n' || ch == '\r') ? ' ' : ch;
    }
}

// BF2VoipServer.exe 0x00403B90; identity only, this voice copy differs from the current implementation
void StatusMonitorImpl_win32::flushToScreen()
{
    if (m_out == INVALID_HANDLE_VALUE || m_cells.empty())
        return;

    if (m_generation != status_window::generation())
        applySwitches();

    // The posix backend does nine cheap refreshes then one that repaints everything. Win32 has no
    // damage tracking to skip, so every flush writes every cell; the counter is kept so the two
    // backends stay behaviourally identical if damage tracking is ever added.
    if (++m_refreshCount > 9)
        m_refreshCount = 0;

    // Address the visible window's origin within the console buffer so drawing
    // continues to target the screen after the buffer scrolls.
    // [CHOSEN, not recovered] The engine's text is Windows-1252 (Latin-1): player and bot names, chat
    // and flag names can hold æøå/ÆØÅ/ü/ä. Convert each row to UTF-16 and write it with the wide API,
    // so the console shows those letters whatever its OEM code page is.
    std::vector<wchar_t> wideRow((size_t)m_width);
    COORD at;
    at.X = 0;
    if (m_repaintAll)
    {
        // [CHOSEN, not recovered] A resized or moved window leaves old pictures in other widths
        // and positions in the buffer. Clear the whole buffer once, then write every row.
        CONSOLE_SCREEN_BUFFER_INFO info;
        if (GetConsoleScreenBufferInfo(m_out, &info))
        {
            COORD origin;
            origin.X = 0;
            origin.Y = 0;
            DWORD cleared = 0;
            FillConsoleOutputCharacterW(m_out, L' ', (DWORD)info.dwSize.X * (DWORD)info.dwSize.Y,
                                        origin, &cleared);
        }
        m_shown.assign(m_cells.size(), '\0');
        m_repaintAll = false;
    }
    for (int y = 0; y < m_height; ++y)
    {
        // [CHOSEN, not recovered] Only rows that differ from what is already on screen are written.
        const size_t rowStart = (size_t)y * (size_t)m_width;
        if (status_window::getChangedRowsOnly()
            && std::equal(m_cells.begin() + rowStart, m_cells.begin() + rowStart + (size_t)m_width,
                          m_shown.begin() + rowStart))
            continue;
        std::copy(m_cells.begin() + rowStart, m_cells.begin() + rowStart + (size_t)m_width,
                  m_shown.begin() + rowStart);
        at.Y = (SHORT)(m_originY + y);
        DWORD written = 0;
        const int converted = MultiByteToWideChar(1252, 0, &m_cells[(size_t)y * (size_t)m_width],
                                                  m_width, &wideRow[0], m_width);
        if (converted == m_width)
            WriteConsoleOutputCharacterW(m_out, &wideRow[0], (DWORD)m_width, at, &written);
        else
            WriteConsoleOutputCharacterA(m_out, &m_cells[(size_t)y * (size_t)m_width],
                                         (DWORD)m_width, at, &written);
    }
}

// BF2VoipServer.exe 0x00403660
StatusMonitorImpl* StatusMonitorImpl::createInstance()
{
    return new StatusMonitorImpl_win32();
}

} // namespace hfe
} // namespace dice

#endif // _WIN32
