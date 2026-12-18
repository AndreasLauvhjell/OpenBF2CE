// [TEMP] Scaffolding for the retained culling-delay helper. No device is opened.
#include <list>
#include <map>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#define private public
#include "../BF2/Sound/SoundEngine/BfSoundEngine.h"
#undef private
#include "../BF2/Sound/SoundEngine/Sample.h"
#include "../BF2/Sound/SoundEngine/Sound.h"

using namespace dice::hfe;
namespace {
struct PositionSample : Sample {
    Vec3 position = {0, 0, 0};
    int reads = 0;
    void releaseSource() override { std::abort(); }
    int getState() override { std::abort(); }
    const Vec3* getPosition(Vec3*) override { ++reads; return &position; }
    const Vec3* getPositionRef() override { std::abort(); }
    int start(int, int) override { std::abort(); }
    void update(int) override { std::abort(); }
    bool stop(bool) override { std::abort(); }
    bool isStopped() override { std::abort(); }
};
void check(bool value, const char* name)
{
    if (!value) { std::fprintf(stderr, "FAIL %s\n", name); std::exit(1); }
}
}
int main()
{
    // Construction alone creates no context and calls no OpenAL entry point.
    getSoundEngine();
    BfSoundEngine& engine = *g_soundEngineInstance;
    SoundTemplate* t = new SoundTemplate;
    Sound* sound = new Sound(t);
    PositionSample sample;
    sample.m_sound = sound;
    Vec3 velocity = {1, 0, 0};
    engine.m_listenerVelocity = &velocity;
    t->m_maxDistance = 10;
    sample.position.x = 10.5f;
    check(engine.cullingDelay(&sample) == 15, "half-metre at one metre/second");
    sample.position.x = 10.51f;
    check(engine.cullingDelay(&sample) == 15, "fractional frames floor");
    sample.position.x = 20;
    check(engine.cullingDelay(&sample) == 30, "upper clamp");
    sample.position.x = 10;
    check(engine.cullingDelay(&sample) == 0, "maximum-distance equality");
    sample.position.x = 9;
    check(engine.cullingDelay(&sample) == 0, "inside audible distance");
    sample.position.x = 10.5f;
    velocity.x = 0;
    check(engine.cullingDelay(&sample) == 30, "stationary outside sample");
    velocity.x = std::numeric_limits<float>::quiet_NaN();
    check(engine.cullingDelay(&sample) == 0, "unordered speed converts to integer indefinite then clamps");
    velocity.x = 1;
    sample.position.x = std::numeric_limits<float>::quiet_NaN();
    check(engine.cullingDelay(&sample) == 0, "unordered distance reaches conversion");
    t->m_is3d = false;
    const int reads = sample.reads;
    check(engine.cullingDelay(&sample) == 0 && sample.reads == reads, "2D bypasses position callback");
    sample.m_sound = 0;
    delete sound;
    shutdownSoundEngine();
    std::puts("audio culling delay: 9 checks passed; no device initialized");
}
