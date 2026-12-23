// [CHOSEN, not recovered] See EnhancedTiming.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedTiming.h"
#include "RendDX9Base.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"                  // logf
#include <chrono>
#include <cstdio>
#include <string>

namespace dice { namespace hfe { namespace dx9rend {

extern void* g_rendererBase;          // RendDX9Init.cpp

namespace {

typedef std::chrono::steady_clock Clock;
const char* const kNames[PassCount] = { "contact shadow", "depth without grass", "bounce light", "warm haze", "fog", "copy", "water source", "temporal", "depth of field", "heat haze", "shockwave", "exposure", "bloom", "polish", "sun map", "weapon depth", "ground for grass" };
constexpr int kFrames = 8;                      // the answers come one to three frames later
constexpr int kStamps = 2 + 2 * PassCount;      // 0 = start of the frame, 1 = its end, then start and end of each pass

struct Frame
{
    IDirect3DQuery9* query[kStamps] = {};
    bool             set[kStamps] = {};
    bool             waits = false;             // all stamps are sent, the answers are not read yet
    Clock::time_point begin, end;
};
Frame g_frames[kFrames];                        // all of this: draw thread only
int   g_now = 0;
bool  g_running = false;                        // between begin and end of a measured frame

struct Sums
{
    int      frames = 0, lost = 0;
    double   cpuDraw = 0.0;                     // milliseconds
    unsigned long long gpu = 0, pass[PassCount] = {};      // ticks of the card
    unsigned long long firstTick = 0, lastTick = 0;        // start of the first and of the last frame of this second, for the length of a tick
    Clock::time_point  firstTime, lastTime;
} g_sums;
Clock::time_point g_told;

// A picture that is drawn into a texture (mirrors, menu) goes through the same functions: it is not a frame.
bool drawsIntoTexture() { return static_cast<const RendDX9Base*>(g_rendererBase)->tempBackBuffer != 0; }

void stamp(int index)
{
    Frame& f = g_frames[g_now];
    if (!f.query[index])
    {
        IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
        if (!device || FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &f.query[index])))
        {
            f.query[index] = 0;
            return;
        }
    }
    f.set[index] = SUCCEEDED(f.query[index]->Issue(D3DISSUE_END));
}

// S_OK = there is an answer. No flush flag: these queries are of a frame that was shown already.
bool answer(const Frame& f, int index, unsigned long long& ticks)
{
    UINT64 value = 0;
    if (!f.set[index] || f.query[index]->GetData(&value, sizeof(value), 0) != S_OK)
        return false;
    ticks = value;
    return true;
}

void collect()
{
    for (int i = 1; i < kFrames; ++i)           // oldest first
    {
        Frame& f = g_frames[(g_now + i) % kFrames];
        if (!f.waits)
            continue;
        unsigned long long begin = 0, end = 0;
        if (!answer(f, 1, end) || !answer(f, 0, begin))
            return;                             // not ready, and the newer ones are not either
        f.waits = false;
        if (end < begin)
            continue;                           // the clock of the card was set back
        Sums& s = g_sums;
        if (s.frames++ == 0) { s.firstTick = begin; s.firstTime = f.begin; }
        s.lastTick = begin; s.lastTime = f.begin;
        s.gpu += end - begin;
        s.cpuDraw += std::chrono::duration<double, std::milli>(f.end - f.begin).count();
        for (int p = 0; p < PassCount; ++p)
        {
            unsigned long long a = 0, b = 0;
            if (answer(f, 2 + 2 * p, a) && answer(f, 3 + 2 * p, b) && b > a)
                s.pass[p] += b - a;
        }
    }
}

void tell()
{
    const Clock::time_point now = Clock::now();
    if (now - g_told < std::chrono::seconds(1))
        return;
    g_told = now;
    const Sums s = g_sums;
    g_sums = Sums();
    const double seconds = std::chrono::duration<double>(s.lastTime - s.firstTime).count();
    if (s.frames < 3 || seconds <= 0.0 || s.lastTick <= s.firstTick)
        return;
    // The layer does not hand on how long a tick is. Over a whole second the card and the processor show the same number of frames, so the starts of the frames give it.
    const double ms = seconds * 1000.0 / static_cast<double>(s.lastTick - s.firstTick);
    char text[96];
    std::snprintf(text, sizeof(text), "%d frames: cpu frame %.2f ms, cpu draw %.2f ms, gpu %.2f ms |", s.frames, seconds * 1000.0 / (s.frames - 1), s.cpuDraw / s.frames,
                  static_cast<double>(s.gpu) * ms / s.frames);
    std::string line = text;
    for (int p = 0; p < PassCount; ++p)
        if (s.pass[p])
        {
            std::snprintf(text, sizeof(text), " %s %.3f", kNames[p], static_cast<double>(s.pass[p]) * ms / s.frames);
            line += text;
        }
    if (s.lost)
        line += " (frames without an answer: " + std::to_string(s.lost) + ")";
    ::renddx9abi::logf("[enhanced timing] %s", line.c_str());
}

} // namespace

void enhancedTimingRelease()
{
    for (Frame& f : g_frames)
    {
        for (IDirect3DQuery9*& q : f.query)
            if (q) { q->Release(); q = 0; }
        f = Frame();
    }
    g_sums = Sums();
    g_running = false;
}

void enhancedTimingBeginFrame()
{
    static bool was = false;
    const bool on = ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().timing.load(std::memory_order_relaxed) != 0;
    if (!on)
    {
        if (was) enhancedTimingRelease();
        was = false;
        return;
    }
    if (drawsIntoTexture())
        return;
    if (!was) g_told = Clock::now();
    was = true;
    collect();
    tell();
    g_now = (g_now + 1) % kFrames;
    Frame& f = g_frames[g_now];
    if (f.waits) { ++g_sums.lost; f.waits = false; }
    for (bool& set : f.set) set = false;
    f.begin = Clock::now();
    g_running = true;
    stamp(0);
}

void enhancedTimingEndFrame()
{
    if (!g_running || drawsIntoTexture())
        return;
    stamp(1);
    Frame& f = g_frames[g_now];
    f.end = Clock::now();
    f.waits = f.set[0] && f.set[1];
    g_running = false;
}

EnhancedTimed::EnhancedTimed(EnhancedPass pass) : m_stamp(0)
{
    if (!g_running || g_frames[g_now].set[2 + 2 * pass])        // a pass that is drawn for a second view counts once
        return;
    stamp(2 + 2 * pass);
    m_stamp = 3 + 2 * pass;
}

EnhancedTimed::~EnhancedTimed()
{
    if (m_stamp && g_running)
        stamp(m_stamp);
}

} } }
#endif
