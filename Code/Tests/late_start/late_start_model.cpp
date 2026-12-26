// Test of Core/Mt/LateStart.h (openbf2.gfx.lowLatency) with a model of the frame queue: game thread, draw thread, submit thread, graphics card.
// Prints frame rate and delay (start of a frame to the end of its work on the card) without and with the late start. Fails when the
// late start costs more than 2 % of the frame rate or makes the delay longer. Build: g++ -std=c++14 -O2 -I../../BF2 late_start_model.cpp
#define DEDICATED 0
#include "Core/Mt/LateStart.h"

#include <algorithm>
#include <random>
#include <vector>

using namespace dice::hfe::latestart;

enum Kind { Even, Steps, DoubleFrames, LightAndHeavy };
struct Case { const char* name; double card, cardChange, game, draw, submit, change; Kind kind; };      // milliseconds, changes as a share
struct Answer { double framesPerSecond, delay; };

static Answer run(const Case& c, bool on)
{
    const int frames = 6000, first = 300;
    std::mt19937 source(1);
    std::normal_distribution<double> normal(0, 1);
    std::uniform_real_distribution<double> even(0, 1);
    const auto work = [&](double ms) { return std::max(0.02, ms * (1 + c.change * normal(source))) * 1e6; };

    Shared& s = shared();
    s.on = on;
    s.started = 0;
    s.results = 0;
    s.period = 0;
    Pilot pilot;
    const double zero = 1e9;
    std::vector<double> finished(frames, zero), sent(frames, zero), started(frames, zero);
    double gameFree = zero, drawFree = zero, submitFree = zero, delay = 0;
    int told = 0;
    for (int k = 1; k < frames; ++k)
    {
        double card = c.card;
        if (c.kind == Steps) card = (k / 200) % 2 ? 6 : 14;
        if (c.kind == LightAndHeavy) card = (k / 300) % 2 ? 0.4 : 9;
        if (c.kind == DoubleFrames && even(source) < 0.01) card *= 2;
        card = std::max(0.05, card * (1 + c.cardChange * normal(source))) * 1e6;

        double start = gameFree;
        if (on)
        {
            const double late = 5e4;                       // the watching thread wakes a little later than the card ends
            for (; told + 1 < k && finished[told + 1] + late <= start; ++told)
                pilot.finished(told + 1, static_cast<Time>(started[told + 1]), static_cast<Time>(sent[told + 1]), static_cast<Time>(finished[told + 1] + late));
            if (const Time wanted = nextStart(static_cast<Time>(start)))
                start = static_cast<double>(wanted) + 2e4 * std::abs(normal(source));
        }
        started[k] = start;
        frameStarts(static_cast<Time>(start), 0);
        gameFree = std::max(start + work(c.game), drawFree);          // one draw at a time
        const double drawn = gameFree + work(c.draw);
        sent[k] = submitFree = std::max(drawn, submitFree) + work(c.submit);
        finished[k] = std::max(sent[k], finished[k - 1]) + card;
        drawFree = std::max(drawn, finished[k - 1]);                  // the fence ring
        if (k > first) delay += (finished[k] - start) / 1e6;
    }
    return { (frames - 1 - first) / ((finished[frames - 1] - finished[first]) / 1e9), delay / (frames - 1 - first) };
}

int main()
{
    const Case cases[] = {
        { "card 27 ms", 27, .03, 2, 2.5, .5, .2, Even },
        { "card 11 ms", 11, .05, 1.2, 1.2, .3, .2, Even },
        { "card 4.7 ms", 4.7, .03, 1.2, 1.2, .3, .2, Even },
        { "card and processor equal", 2.6, .05, 1.2, 2.3, .3, .2, Even },
        { "light shaders", .3, .05, .3, .45, .1, .2, Even },
        { "slow processor", 3, .05, 5, 3, .5, .2, Even },
        { "uneven frames", 8, .2, 1.5, 1.5, .3, .4, Even },
        { "card 6 and 14 ms by turns", 0, .03, 1.5, 1.5, .3, .2, Steps },
        { "each 100th frame double", 8, .03, 1.5, 1.5, .3, .2, DoubleFrames },
        { "card 0.4 and 9 ms by turns", 0, 0, .5, .7, .1, .2, LightAndHeavy },
    };
    int bad = 0;
    for (const Case& c : cases)
    {
        const Answer off = run(c, false), on = run(c, true);
        const double change = 100 * (on.framesPerSecond / off.framesPerSecond - 1);
        const bool good = change > -2 && on.delay < off.delay * 1.02;
        bad += !good;
        std::printf("%-28s off %7.1f fps %5.1f ms   on %7.1f fps %5.1f ms   %+.2f %%  %s\n", c.name, off.framesPerSecond, off.delay, on.framesPerSecond, on.delay, change, good ? "ok" : "BAD");
    }
    return bad ? 1 : 0;
}
