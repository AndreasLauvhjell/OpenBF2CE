// [TEMP] [CHOSEN, not recovered] Device-free witnesses for BF2Audio instruction contracts.
#include <list>
#include <map>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <type_traits>
#define private public
#include "../BF2/Sound/SoundEngine/BfSoundEngine.h"
#undef private
#include "../BF2/Sound/SoundEngine/Sound.h"
#include "../BF2/Sound/SoundEngine/SoundFile.h"
#include "../BF2/Sound/SoundEngine/Sample.h"
#include "../BF2/Sound/SoundEngine/OpenALSample.h"
#include "../BF2/Sound/SoundEngine/SoundEvaluator.h"
#include "../BF2/Sound/SoundEngine/Reverb.h"
#include "../BF2/Sound/SoundEngine/OpenALProvider.h"

using namespace dice::hfe;
namespace {
int failures = 0, checks = 0;
void check(bool ok, const char* name)
{
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
template<class T> std::uintptr_t resultBits(T* p) { return reinterpret_cast<std::uintptr_t>(p); }
std::uintptr_t resultBits(bool b) { return b; } // Also builds against the pre-correction interface.
template<class T> typename std::enable_if<std::is_void<decltype(std::declval<T>().addRef())>::value, int>::type
addRefResult(T& t) { t.addRef(); return 0; }
template<class T> typename std::enable_if<!std::is_void<decltype(std::declval<T>().addRef())>::value, int>::type
addRefResult(T& t) { return t.addRef(); }
template<class T> typename std::enable_if<std::is_void<decltype(std::declval<T>().release())>::value, int>::type
releaseResult(T& t) { t.release(); return 0; }
template<class T> typename std::enable_if<!std::is_void<decltype(std::declval<T>().release())>::value, int>::type
releaseResult(T& t) { return t.release(); }

struct Voice {
    SoundTemplate* t = new SoundTemplate;
    Sound* sound = new Sound(t);
    SoundFile* file = new SoundFile("fixture.wav");
    Voice()
    {
        file->addRef();
        t->m_files.push_back(file);
        file->m_numSamples = 100;
        file->m_loopStart = 20;
        file->m_loopEnd = 90;
        file->m_format.samplesPerSecond = 60;
    }
    ~Voice() { delete sound; }
};

struct SoundObserver : NullSound {
    ISoundTemplate* t = nullptr;
    ISound** slot = nullptr;
    ISound* onStop = nullptr;
    ISound* onEvaluator = nullptr;
    ISound* onObstruction = nullptr;
    ISoundEvaluator* evaluator = nullptr;
    int plays = 0, volumeClears = 0, obstructionClears = 0, releases = 0;
    ISoundTemplate* getTemplate() const override { return t; }
    void play() override { ++plays; }
    void stop() override { if (slot) *slot = onStop; }
    ISoundEvaluator* getVolumeEvaluator() const override { return evaluator; }
    void setVolumeEvaluator(ISoundEvaluator*, const float*) override
    { ++volumeClears; if (slot) *slot = onEvaluator; }
    void setObstructionEvaluator(ISoundObstructionEvaluator*) override
    { ++obstructionClears; if (slot) *slot = onObstruction; }
    int release() override { ++releases; return 1; }
};

struct SampleObserver : Sample {
    Vec3 position = {0, 0, 0};
    int stoppedReads = 0, startAt = -1, startLoops = -1, steals = 0;
    void releaseSource() override { ++steals; }
    int getState() override { return 0; }
    const Vec3* getPosition(Vec3*) override { return &position; }
    const Vec3* getPositionRef() override { return &position; }
    int start(int at, int loops) override { startAt = at; startLoops = loops; return 1; }
    void update(int) override {}
    bool stop(bool) override { std::abort(); }
    bool isStopped() override { ++stoppedReads; return false; }
};

struct ObstructionSample : OpenALSample {
    int state = 0;
    ObstructionSample() : OpenALSample(nullptr) {}
    int getState() override { return state; }
    const Vec3* getPosition(Vec3* out) override { *out = m_position; return out; }
    int getCurrentBlockStart() override { std::abort(); }
    bool startBuffers(int, int) override { std::abort(); }
    int updateBuffers() override { std::abort(); }
    bool endLoop() override { std::abort(); }
    bool isLoopingDone() override { std::abort(); }
};
struct NaNObstruction : ISoundObstructionEvaluator {
    float evaluate(ISound*, const Vec3*) override { return std::numeric_limits<float>::quiet_NaN(); }
};
struct PitchRowObserver : ISoundEvaluator {
    int row = 0;
    float getValue(float, int sample) override { row = sample; return 1.0f; }
};
// Only createSample may be reached: this checks the engine's full-pointer rejection test.
struct ProviderObserver : ISoundProvider {
    int creates = 0;
    Sample** createSample(Sample** out, SoundTemplate*, int, const Vec3*) override
    { ++creates; *out = nullptr; return out; }
    int getProviderNames(std::vector<const char*>*) override { std::abort(); }
    int open(const std::string&) override { std::abort(); }
    void close() override { std::abort(); }
    void setListenerVelocity(const Vec3*) override { std::abort(); }
    void setMasterVolume(float) override { std::abort(); }
    void updateReverb(const EAXLISTENERPROPERTIES*) override { std::abort(); }
    int unresolvedSlot8() override { std::abort(); }
    void setDopplerFactor(float) override { std::abort(); }
    float getDopplerFactor() override { std::abort(); }
    void setAirAbsorption(float) override { std::abort(); }
    int getEaxVersion() override { std::abort(); }
    int getMaxVoices() override { std::abort(); }
    const char* getInfo() override { std::abort(); }
};
using AvailableResult = decltype(std::declval<SoundTemplate>().checkSampleAvailable(0));
struct PointerTemplate : SoundTemplate {
    SoundFile* selected = nullptr;
    AvailableResult checkSampleAvailable(int) const override { return (AvailableResult)selected; }
};

void firstSix(BfSoundEngine& engine)
{
    Voice a, b;
    // 0x10016FB0 -> 0x10016CE0 returns the selected file, not its truth value.
    check(resultBits(a.t->checkSampleAvailable(0)) == reinterpret_cast<std::uintptr_t>(a.file),
          "0x10016FB0 selected file identity");
    check(resultBits(a.t->checkSampleAvailable(1)) == 0, "0x10016FB0 absent file");
    a.file->m_loaded = true;
    engine.setInteractiveMode(true);
    check(resultBits(a.t->checkSampleAvailable(0)) == reinterpret_cast<std::uintptr_t>(a.file),
          "0x10017014 interactive loaded file identity");
    engine.setInteractiveMode(false); a.file->m_loaded = false;
    const int added = addRefResult(*a.t), released = releaseResult(*a.t);
    check(added == 2 && released == 1, "0x10015AF0/0x10015B00 template reference results");
    SoundObserver oldSound, newSound;
    oldSound.t = a.t; newSound.t = b.t;
    {
        AmbientPlayer ambient;
        ambient.m_current = &oldSound;
        ambient.crossfadeTo(&newSound, 1.0f);
        check(newSound.plays == 1 && ambient.m_next == &newSound,
              "0x10001366 distinct available files start the new ambient");
    }
    {
        alignas(256) SoundFile alignedFile("aligned.wav");
        PointerTemplate* t = new PointerTemplate;
        t->selected = &alignedFile; t->m_is3d = false;
        Sound sound(t);
        ProviderObserver provider;
        engine.m_activeProvider = &provider;
        engine.playSample(&sound, 0, nullptr);
        t->selected = nullptr;
        engine.playSample(&sound, 0, nullptr);
        engine.m_activeProvider = nullptr;
        check(provider.creates == 1, "0x100061A9 tests whole pointer even when low byte is zero");
    }

    // 0x10005E13 and 0x10005E89: exactly two reads; start(loopStart,1).
    SampleObserver sample;
    sample.m_sound = a.sound; sample.m_started = true;
    a.sound->m_loopOverride = 2; a.t->m_loopCount = 2;
    engine.m_frame = 11;
    engine.m_waiting.push_back(&sample);
    engine.startWaiting();
    check(sample.stoppedReads == 2 && sample.startAt == 20 && sample.startLoops == 1,
          "0x10005D80 two isStopped calls on late multi-loop start");
    engine.m_waiting.clear(); sample.m_sound = nullptr;

    // 0x100012B6 caches B for the evaluator pair; D4/DD reload C/D separately.
    {
        AmbientPlayer ambient;
        SoundObserver sa, sb, sc, sd;
        sa.slot = sb.slot = sc.slot = &ambient.m_current;
        sa.onStop = &sb; sb.onEvaluator = &sc; sc.onObstruction = &sd;
        sb.evaluator = reinterpret_cast<ISoundEvaluator*>(ambient.m_fadeIn);
        ambient.m_current = &sa;
        ambient.stopSlot(&ambient.m_current);
        check(sb.volumeClears == 1 && sc.obstructionClears == 1 && sd.releases == 1
                  && sa.releases == 0 && ambient.m_current == nullptr,
              "0x100012A0 reload slot after each mutating callback");
    }
    {
        AmbientPlayer ambient;
        ambient.m_fadeStart = 0; ambient.m_fadeEnd = 1218879252;
        engine.m_frame = 999975905;
        ambient.update();
        check(ambient.m_t == 0.8204060196876526f,
              "0x10001590 FILD/FIDIV frame ratio rounds once");
    }
    sample.m_sound = a.sound;
    sample.position.x = 114.4333267211914f;
    engine.m_frame = 0;
    g_soundProperties->set(SoundProperties::DistanceDelayThreshold, 0.1f);
    g_soundProperties->set(SoundProperties::DistanceDelayFactor, 1.0f);
    engine.schedule(&sample);
    check(sample.m_startFrame == 10 && sample.m_readyFrame == 10,
          "0x10006880 float constants and shipped multiply order give ten frames");
    engine.m_delayed.clear(); sample.m_sound = nullptr;
    std::uint32_t balanceBits = 0x3f000001;
    float balance; std::memcpy(&balance, &balanceBits, sizeof(balance));
    g_soundProperties->set(SoundProperties::Balance2d3dDefault, balance);
    engine.updateBalance();
    check(engine.m_gain2d == 0.9999998807907104f,
          "0x10004DF5 subtract then double the 2D gain");

    NullSoundTemplate n1, n2;
    unsigned char before[sizeof(n1)];
    std::memcpy(before, static_cast<const void*>(&n1), sizeof(n1));
    n1.addRef();
    check(std::memcmp(before, static_cast<const void*>(&n1), sizeof(n1)) == 0, "0x10009EF0 addRef does not touch receiver");
    n1.release(); n1.release();
    check(std::memcmp(before, static_cast<const void*>(&n1), sizeof(n1)) == 0, "0x10009F00 release does not touch receiver");
    check(addRefResult(n1) == 1 && releaseResult(n1) == 1, "0x10009EF0/0x10009F00 constant integer results");
    check(&n1.getPosition() == &n1.getDirection(), "0x1000A110/0x1000A130 same receiver vector");
    check(&n1.getPosition() != &n2.getPosition(), "0x1000A110 distinct receivers have distinct vectors");
    check(&n1.getDirection() != &n2.getDirection(), "0x1000A130 distinct receivers have distinct vectors");
}

void voiceLimit(BfSoundEngine& engine)
{
    const int indefinite = (std::numeric_limits<int>::min)();
    g_soundProperties->set(SoundProperties::MinFreeSources, std::numeric_limits<float>::quiet_NaN());
    engine.updateVoiceLimit(16);
    check(engine.m_maxVoices == indefinite + 16 && g_maxSources == indefinite + 16,
          "0x10004C9E NaN voice reserve converts to integer indefinite");
    g_soundProperties->set(SoundProperties::MinFreeSources, 4.0f);
}

void invalidNumbers(BfSoundEngine& engine)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const int indefinite = (std::numeric_limits<int>::min)();
    AmbientSmoother smoother = {&nan, 1.0f, 0.1f};
    smoother.update(1);
    check(smoother.value == 1.0f, "0x100011C9 unordered gap leaves smoother unchanged");
    float target = 2.0f;
    smoother = {&target, 1.0f, nan}; smoother.update(1);
    check(std::isnan(smoother.value), "0x100011B7 unordered positive move is retained");
    target = 0.0f;
    smoother = {&target, 1.0f, nan}; smoother.update(1);
    check(smoother.value == 0.0f, "0x100011DE unordered negative move selects gap");
    check(std::isnan(clamp01(nan)), "0x100042B0 clamp retains NaN");
    g_soundProperties->set(0, nan);
    check(g_soundProperties->get(0) == 0.0f, "0x10004473 ambient time NaN selects zero");
    g_soundProperties->set(2, nan); g_soundProperties->set(3, nan);
    check(std::isnan(g_soundProperties->get(2)) && std::isnan(g_soundProperties->get(3)),
          "0x1000442D obstruction amount/speed NaN passes through");
    voiceLimit(engine);

    g_soundProperties->set(SoundProperties::Balance2d3dDefault, nan);
    engine.updateBalance();
    check(engine.m_gain2d == 1.0f && engine.m_gain3d == 0.0f,
          "0x10004DEC/0x10004E29 unordered balance selects lower bounds");
    g_airMinDistance = 15.0f; g_airMaxDistance = 30.0f; g_airMax = 0.9f;
    check(engine.airAbsorption(nan) == 0.0f, "0x10004EC3 unordered distance returns zero absorption");
    g_airMaxDistance = nan;
    check(std::isnan(engine.airAbsorption(20.0f)), "0x10004ED0 unordered maximum reaches interpolation");

    Voice waiting, playing;
    waiting.t->m_volume = nan;
    waiting.t->m_loopCount = playing.t->m_loopCount = 2;
    waiting.sound->m_loopOverride = playing.sound->m_loopOverride = 2;
    SampleObserver want, have;
    want.m_sound = waiting.sound; have.m_sound = playing.sound;
    want.m_started = have.m_started = true;
    engine.m_frame = 0;
    engine.m_waiting.push_back(&want); engine.m_playing.push_back(&have);
    engine.updateSamples(1);
    check(have.steals == 0 && engine.m_playing.size() == 1,
          "0x100072A3 unordered waiting priority cannot steal a voice");
    engine.m_waiting.clear(); engine.m_playing.clear(); engine.m_delayed.clear();
    want.m_sound = have.m_sound = nullptr;

    check(linearToMillibel(nan) == indefinite, "0x10012732 NaN millibels give integer indefinite");
    Voice voice;
    ObstructionSample sample;
    sample.m_sound = voice.sound;
    g_eaxAvailable = true;
    g_soundProperties->set(SoundProperties::Listener3dObstruction, 0.0f);
    sample.setObstruction(nan);
    check(sample.m_eax.lObstruction == indefinite, "0x100129F0 NaN obstruction gives integer indefinite");
    sample.setOcclusion(nan);
    check(sample.m_eax.lOcclusion == indefinite, "0x10012A70 NaN occlusion gives integer indefinite");
    g_eaxAvailable = false;
    voice.t->m_is3d = false;
    NaNObstruction evaluator;
    voice.sound->setObstructionEvaluator(&evaluator);
    sample.m_obstruction = 0.5f;
    const float gain = sample.computeObstructionGain();
    check(sample.m_obstruction == 0.4000000059604645f && gain == 0.6000000238418579f,
          "0x100131B3 unordered slew delta selects minus 0.1");
    sample.state = 2;
    check(std::isnan(sample.computeObstructionGain()), "0x10013263 direct NaN obstruction gain stays NaN");
    sample.m_sound = nullptr;

    Reverb reverb;
    reverb.m_preset.lRoom = -1000;
    reverb.setRoomLevel(nan);
    check(reverb.m_current.lRoom == -10000, "0x100154EF unordered room volume selects minus 10000");
    voice.t->m_minDistance = 1.0f; voice.t->m_halfVolumeDistance = nan; voice.t->m_volume = 1.0f;
    voice.t->recomputeDistances();
    check(voice.t->m_halfVolumeDistance == 0.0f && voice.t->m_rolloff == 1.0f,
          "0x10015FE8 unordered half distance resets distance and rolloff");
    voice.t->m_halfVolumeDistance = 10.0f; voice.t->m_volume = nan;
    voice.t->recomputeDistances();
    check(voice.t->m_halfVolumeDistance == 10.0f && voice.t->m_rolloff == 1.0f,
          "0x10016001 unordered volume selects fallback rolloff");
    voice.t->m_pitch = nan;
    check(voice.sound->computePitch(0.0f, 0) == 0.3f, "0x1001622F unordered pitch selects 0.3");
    voice.t->m_pitch = 1.0f;
    PitchRowObserver pitchRow;
    voice.sound->setPitchEvaluator(&pitchRow, nullptr);
    voice.sound->computePitch(nan, 7);
    check(pitchRow.row == indefinite + 7, "0x100161F7 NaN envelope row uses integer indefinite");
    voice.sound->setPitchEvaluator(nullptr, nullptr);
    EnvelopePoint points[] = {{0.0f, 0.25f, 0.25f}, {1.0f, 0.75f, 0.75f}};
    SoundEvaluator curve(0.0f, 1.0f, 0.0f, 1.0f, false, 2, points);
    check(curve.getValue(nan, 0) == 0.25f, "0x100191E0 unordered scan returns first value");
    g_soundProperties->set(SoundProperties::SoundfileUseUsageRefcount, nan);
    voice.file->m_refCount = 2; voice.file->m_usageCount = 0;
    check(voice.file->isUsed(), "0x1001A458 unordered usage policy selects refcount");
    voice.file->m_loaded = true; voice.file->m_type = 1;
    const int loadedBefore = g_loadedFileCount++;
    voice.file->unloadIfUnused(false, false);
    check(voice.file->m_loaded, "0x1001AB86 unordered usage policy retains referenced file");
    voice.file->m_loaded = false; g_loadedFileCount = loadedBefore;
    voice.file->m_refCount = 1;
}
}

int main(int argc, char** argv)
{
    // Retail's post-D3D game thread uses PC24. This changes no audio/device state.
#if defined(__i386__) || defined(__x86_64__)
    unsigned short saved, single;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    single = (saved & ~0x0300u);
    __asm__ volatile("fldcw %0" : : "m"(single));
#endif
    getSoundEngine(); // Constructors only: no initialize/openProvider/audio API.
    // The isolated mode lets UBSan check the cross-architecture conversion witness alone.
    if (argc == 2 && std::strcmp(argv[1], "--voice-limit-only") == 0)
        voiceLimit(*g_soundEngineInstance);
    else
    {
        firstSix(*g_soundEngineInstance);
        invalidNumbers(*g_soundEngineInstance);
    }
    shutdownSoundEngine();
    check(alc_OpenDevice == nullptr && al_GetError == nullptr, "audio entry points remain unresolved");
#if defined(__i386__) || defined(__x86_64__)
    __asm__ volatile("fldcw %0" : : "m"(saved));
#endif
    std::printf("audio fidelity: %d/%d passed; no device initialized\n", checks - failures, checks);
    return failures ? 1 : 0;
}
