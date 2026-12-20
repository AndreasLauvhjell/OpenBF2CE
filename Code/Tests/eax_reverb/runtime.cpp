// [TEMP] [CHOSEN, not recovered] Device-free BF2Audio integration fixture.
// Real: provider discovery/open/detection, preset parser, listener update, WAV parser/upload,
// scheduler, SoundTemplate, Sound, StaticSample::start and OpenALSample::update.
// Stand-ins: platform loading/device/context creation, memory-backed synthetic WAV files,
// listener reverb supplied instead of world raycasts.
// Music's worker is not run: its plain-source policy is checked separately after the game samples.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "BfSoundEngine.h"
#include "OpenALProvider.h"
#include "OpenALSample.h"
#include "Reverb.h"
#include "Sound.h"
#include "SoundFile.h"
#include "SoundTrace.h"
#include "Win32System.h"
#include "../../BF2/Sound/ISoundFileIO.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static void* openLibrary(const char* p) { return reinterpret_cast<void*>(LoadLibraryA(p)); }
static void* symbol(void* p, const char* n) { return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(p), n)); }
static void closeLibrary(void* p) { FreeLibrary(static_cast<HMODULE>(p)); }
#else
#include <dlfcn.h>
static void* openLibrary(const char* p) { return dlopen(p, RTLD_NOW | RTLD_LOCAL); }
static void* symbol(void* p, const char* n) { return dlsym(p, n); }
static void closeLibrary(void* p) { dlclose(p); }
#endif

using namespace dice::hfe;
namespace {
const int rate = 44100;
const char* libraryPath;
bool expectPatched = false;
int failures = 0;
int eaxFailures = 0;
int listenerSets = 0;
ALCdevice* device;
PFN_alGetError realGetError;
PFN_alGetProcAddress realGetProcAddress;
PFN_alIsExtensionPresent realIsExtensionPresent;
PFN_alcCreateContext realCreateContext;
PFN_EAXSet realEaxSet;
PFN_EAXGet realEaxGet;
typedef ALCdevice* (__cdecl* LoopbackOpen)(const char*);
typedef void (__cdecl* Render)(ALCdevice*, void*, ALsizei);
LoopbackOpen loopbackOpen;
Render renderSamples;

void check(bool ok, const char* message)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", message);
    failures += !ok;
}
[[noreturn]] void unexpected(const char* name)
{
    std::fprintf(stderr, "FAIL unexpected fixture boundary: %s\n", name);
    std::abort();
}
ALenum __cdecl logError()
{
    const ALenum result = realGetError();
    std::printf("alGetError -> 0x%x\n", result);
    // countVoices deliberately exhausts the source limit on some implementations.
    if (result && result != 0xa005) ++failures;
    return result;
}
ALboolean __cdecl logExtension(const ALchar* name)
{
    const ALboolean result = realIsExtensionPresent(name);
    std::printf("alIsExtensionPresent(%s) -> %d\n", name, static_cast<int>(result));
    return result;
}

ALenum __cdecl logSet(const EAXGUID* guid, ALuint property, ALuint source, ALvoid* value, ALuint size)
{
    const bool isListener = std::memcmp(guid, &g_eaxListenerGuid, sizeof(*guid)) == 0;
    const bool isSource = std::memcmp(guid, &g_eaxBufferGuid, sizeof(*guid)) == 0;
    if (property != 1 || (!isListener && !isSource)) unexpected("EAXSet property");
    const long room = isListener ? static_cast<EAXLISTENERPROPERTIES*>(value)->lRoom
                                : static_cast<EAXBUFFERPROPERTIES*>(value)->lRoom;
    const ALenum result = realEaxSet(guid, property, source, value, size);
    std::printf("EAXSet guid=%08x property=%u source=%u room=%ld size=%u -> 0x%x\n",
        guid->Data1, property, source, room, size, result);
    eaxFailures += result != 0;
    listenerSets += isListener;
    return result;
}
ALenum __cdecl logGet(const EAXGUID* guid, ALuint property, ALuint source, ALvoid* value, ALuint size)
{
    const ALenum result = realEaxGet(guid, property, source, value, size);
    std::printf("EAXGet guid=%08x property=%u source=%u size=%u -> 0x%x\n", guid->Data1, property, source, size, result);
    eaxFailures += result != 0;
    return result;
}
void* __cdecl logProc(const ALchar* name)
{
    void* p = realGetProcAddress(name);
    std::printf("alGetProcAddress(%s) -> %s\n", name, p ? "present" : "absent");
    if (std::strcmp(name, "EAXSet") == 0) { realEaxSet = reinterpret_cast<PFN_EAXSet>(p); return p ? reinterpret_cast<void*>(&logSet) : nullptr; }
    if (std::strcmp(name, "EAXGet") == 0) { realEaxGet = reinterpret_cast<PFN_EAXGet>(p); return p ? reinterpret_cast<void*>(&logGet) : nullptr; }
    return p;
}
ALCdevice* __cdecl openLoopback(const ALchar* name)
{
    std::printf("alcOpenDevice(%s) -> loopback stand-in\n", name ? name : "default");
    device = loopbackOpen(nullptr);
    return device;
}
ALCcontext* __cdecl createLoopback(ALCdevice* d, const ALint* attributes)
{
    // Preserve the provider's attributes and default send count; add only the loopback format.
    std::vector<ALint> a;
    for (const ALint* p = attributes; p && *p; p += 2) { a.push_back(p[0]); a.push_back(p[1]); }
    a.insert(a.end(), {0x1990, 0x1501, 0x1991, 0x1406, 0}); // stereo, float32
    return realCreateContext(d, a.data());
}

// Only the WAV data is synthesized. Preset bytes come from the hand-written fixture.
struct FileIO : ISoundFileIO {
    struct File { std::vector<unsigned char> data; int position = 0; };
    std::string preset;
    static void append(std::vector<unsigned char>& b, std::uint32_t value, int bytes)
    { for (int i = 0; i < bytes; ++i) b.push_back(static_cast<unsigned char>(value >> (8*i))); }
    void* open(const char* name) override
    {
        File* f = new File;
        if (std::strcmp(name, "indoor.eax") == 0) f->data.assign(preset.begin(), preset.end());
        else if (std::strcmp(name, "mono.wav") == 0 || std::strcmp(name, "stereo.wav") == 0)
        {
            const int channels = std::strcmp(name, "mono.wav") == 0 ? 1 : 2;
            const int bytes = rate / 10 * channels * 2;
            auto& b = f->data;
            b.insert(b.end(), {'R','I','F','F'}); append(b, 36+bytes, 4);
            b.insert(b.end(), {'W','A','V','E','f','m','t',' '}); append(b, 16, 4);
            append(b, 1, 2); append(b, channels, 2); append(b, rate, 4);
            append(b, rate*channels*2, 4); append(b, channels*2, 2); append(b, 16, 2);
            b.insert(b.end(), {'d','a','t','a'}); append(b, bytes, 4);
            for (int c = 0; c < channels; ++c) append(b, 30000, 2);
            b.resize(44+bytes, 0);
        }
        else unexpected("file open");
        return f;
    }
    int close(void* p) override { delete static_cast<File*>(p); return 0; }
    int seek(void* p, int offset, int origin) override
    {
        File& f = *static_cast<File*>(p);
        const int base = origin == 0 ? 0 : origin == 1 ? f.position : static_cast<int>(f.data.size());
        f.position = base + offset;
        if (f.position < 0 || f.position > static_cast<int>(f.data.size())) unexpected("file seek");
        return f.position;
    }
    int read(void* p, void* out, int bytes) override
    {
        File& f = *static_cast<File*>(p);
        const int n = std::min(bytes, static_cast<int>(f.data.size())-f.position);
        if (n < 0) unexpected("file read");
        std::memcpy(out, f.data.data()+f.position, n); f.position += n; return n;
    }
};

struct Energy { double dry = 0, tail = 0; };

void parserIntegers(FileIO& io)
{
    const std::string original = io.preset;
    auto* previous = g_soundFileIO;
    g_soundFileIO = &io;
    const struct { const char* text; std::int32_t expected; } cases[] = {
        {"2147483647", 2147483647}, {"2147483648", -2147483647 - 1},
        {"4294967295", -1}, {"4294967296", 0},
        {"999999999999999999999999999999", 1073741823},
        {"-2147483648", -2147483647 - 1}, {"-2147483649", 2147483647},
        {"-999999999999999999999999999999", -1073741823},
        {" \t\v\f\r+42suffix", 42}, {"-4294967295", 1},
        {"invalid", 0}, {"+", 0}, {"--1", 0}, {"0x10", 0}, {"-1800.", -1800}
    };
    for (const auto& c : cases)
    {
        io.preset = original;
        for (const char* field : {"environment", "room", "room HF", "room LF", "reflections", "reverb", "flags"})
        {
            const std::string label = std::string("\n") + field + '\n';
            const auto start = io.preset.find(label) + label.size();
            io.preset.replace(start, io.preset.find('\n', start) - start, c.text);
        }
        Reverb parsed;
        const bool loaded = parsed.load("indoor.eax");
        const auto& p = parsed.m_preset;
        check(loaded && p.lRoom == c.expected && p.lRoomHF == c.expected && p.lRoomLF == c.expected
            && p.lReflections == c.expected && p.lReverb == c.expected
            && p.ulEnvironment == static_cast<std::uint32_t>(c.expected)
            && p.ulFlags == static_cast<std::uint32_t>(c.expected),
            "production Reverb integer parser wraps modulo 2^32");
    }
    io.preset = original;
    g_soundFileIO = previous;
}

Energy run(FileIO& io, int channels, float listenerLevel, float sourceLevel, bool plain)
{
    std::printf("CASE channels=%d listener=%.2f source=%.2f plain=%d\n", channels, listenerLevel, sourceLevel, plain);
    const int errorsBefore = eaxFailures;
    ISoundEngine* engine = getSoundEngine();
    auto* e = static_cast<BfSoundEngine*>(engine);
    e->setSoundFileIO(&io);
    const int opened = e->initialize(static_cast<SoundQuality>(0), "2", 32);
    check(opened == 0, "hardware + EAX provider row opens");
    if (opened != 0) unexpected("provider open");
    check(g_eaxAvailable && e->getEaxVersion() == 3, "provider detects EAX 3");
    if (!g_eaxAvailable || !eax_Get) unexpected("EAX detection");
    ALint sends = 0;
    alc_GetIntegerv(device, 0x20003, 1, &sends); // ALC_MAX_AUXILIARY_SENDS
    std::printf("OpenAL version=%s auxiliary sends=%d\n", al_GetString(0xb002), sends);
    check(sends >= 4, "EAX has four auxiliary sends without overriding the provider's send attributes");
    e->setMasterVolume(1.0f);
    e->setReverb("indoor.eax");
    check(e->m_reverb != nullptr, "real Reverb::load accepted synthetic preset");
    if (!e->m_reverb) unexpected("preset load");
    const auto& preset = e->m_reverb->m_preset;
    check(preset.lRoom == -1800 && preset.lReflections == -1200 && preset.lReverb == -400
        && preset.flDecayTime == 1.8f && preset.flReflectionsDelay == 0.012f && preset.ulFlags == 63,
        "preset parser preserves room, reflections, delay, decay, reverb and flags");
    e->setListenerReverb(listenerLevel);
    e->update(1); // Real updateBalance/updateListener/Reverb::setRoomLevel/apply.
    const int expectedRoom = listenerLevel == 0 ? -10000 : -2474;
    std::printf("game listener room=%ld\n", static_cast<long>(e->m_reverb->m_current.lRoom));
    check(e->m_reverb->m_current.lRoom == expectedRoom, "listener millibel conversion");
    EAXLISTENERPROPERTIES listener = {};
    check(eax_Get && eax_Get(&g_eaxListenerGuid, 1, 0, &listener, sizeof(listener)) == 0, "listener EAXGet succeeds");
    logError();
    std::printf("library listener room=%d flags=%u\n", listener.lRoom, listener.ulFlags);
    check(listener.lRoom == expectedRoom, "library received listener room");

    SoundTemplate* t = static_cast<SoundTemplate*>(e->createTemplate());
    check(t->getReverbLevel() == 1.0f, "new template defaults to a full reverb send");
    t->setIs3dSound(channels == 1);
    t->setReverbLevel(sourceLevel);
    t->setFilename(channels == 1 ? "mono.wav" : "stereo.wav");
    ISound* sound = t->createSound();
    e->loadSoundFiles();
    SoundFile* file = t->getSoundFile(0);
    check(file && file->m_loaded && file->m_format.channels == channels, "real SoundFile WAV load/upload");
    ALuint source = 0;
    if (plain)
    {
        al_GenSources(1, &source);
        al_SourceQueueBuffers(source, 1, &file->m_bufferLoop);
        al_Sourcef(source, AL_GAIN, 1.0f);
        al_SourcePlay(source);
    }
    else
    {
        sound->play();
        e->update(1);
        check(e->m_playing.size() == 1, "real scheduler started one sample");
        if (e->m_playing.size() != 1) unexpected("sample start");
        source = static_cast<OpenALSample*>(e->m_playing.front())->m_source;
        EAXBUFFERPROPERTIES props = {};
        check(eax_Get(&g_eaxBufferGuid, 1, source, &props, sizeof(props)) == 0, "source EAXGet succeeds");
        logError();
        std::printf("library source room=%d obstruction=%d occlusion=%d air=%g flags=%u\n",
            props.lRoom, props.lObstruction, props.lOcclusion, props.flAirAbsorptionFactor, props.ulFlags);
        check(props.lRoom == linearToMillibel(sourceLevel), "library received template reverb level");
    }
    std::vector<float> out(rate * 2 * 2);
    renderSamples(device, out.data(), rate * 2);
    logError();
    Energy energy;
    for (std::size_t i = 0; i < out.size(); ++i)
        (i < static_cast<std::size_t>(rate/5*2) ? energy.dry : energy.tail) += static_cast<double>(out[i])*out[i];
    std::printf("ENERGY channels=%d listener=%.2f source=%.2f plain=%d dry=%.12g tail=%.12g\n",
        channels, listenerLevel, sourceLevel, plain, energy.dry, energy.tail);
    check(std::isfinite(energy.dry) && std::isfinite(energy.tail) && energy.dry > 1e-3, "finite, nonzero direct signal");
    check(eaxFailures == errorsBefore, "all EAX calls accepted");
    if (plain) { al_SourceStop(source); al_DeleteSources(1, &source); }
    e->stopAllSamples();
    sound->release();
    t->release();
    e->shutdown();
    shutdownSoundEngine();
    return energy;
}

void rejectionLatches(FileIO& io)
{
    std::puts("CASE deliberate invalid listener, then valid listener on the same provider");
    auto* e = static_cast<BfSoundEngine*>(getSoundEngine());
    e->setSoundFileIO(&io);
    if (e->initialize(static_cast<SoundQuality>(0), "2", 32) != 0) unexpected("provider open");
    e->setReverb("indoor.eax");
    if (!e->m_reverb) unexpected("preset load");
    e->setListenerReverb(0.46f);
    e->m_reverb->m_current.flEnvironmentSize = 0.5f; // Deliberately below EAX's minimum of 1.
    const int setsBefore = listenerSets;
    const int errorsBefore = eaxFailures;
    e->update(1);
    check(eaxFailures == errorsBefore + 1, "invalid listener is rejected (expected AL_INVALID_OPERATION)");
    e->m_reverb->m_current.flEnvironmentSize = 5.0f;
    e->m_reverb->markDirty();
    e->update(1);
    check(listenerSets == setsBefore + 1, "rejected update disables later listener EAXSet calls");
    check(!e->m_reverb->m_dirty, "Reverb::apply clears dirty even when provider is disabled");
    e->shutdown();
    shutdownSoundEngine();
}
} // namespace

namespace dice { namespace hfe { namespace win32 {
// Only these output-free platform replacements are linked; Win32System.cpp is excluded.
void* loadLibrary(const char* name)
{
    if (std::strcmp(name, "BF2OpenAL.dll") != 0) unexpected("library name");
    void* lib = openLibrary(libraryPath);
    if (!lib) unexpected("library load");
    realGetError = reinterpret_cast<PFN_alGetError>(symbol(lib, "alGetError"));
    realGetProcAddress = reinterpret_cast<PFN_alGetProcAddress>(symbol(lib, "alGetProcAddress"));
    realIsExtensionPresent = reinterpret_cast<PFN_alIsExtensionPresent>(symbol(lib, "alIsExtensionPresent"));
    realCreateContext = reinterpret_cast<PFN_alcCreateContext>(symbol(lib, "alcCreateContext"));
    typedef void* (__cdecl* AlcProc)(ALCdevice*, const char*);
    auto proc = reinterpret_cast<AlcProc>(symbol(lib, "alcGetProcAddress"));
    if (!realGetError || !realGetProcAddress || !realIsExtensionPresent || !realCreateContext || !proc) unexpected("library exports");
    loopbackOpen = reinterpret_cast<LoopbackOpen>(proc(nullptr, "alcLoopbackOpenDeviceSOFT"));
    renderSamples = reinterpret_cast<Render>(proc(nullptr, "alcRenderSamplesSOFT"));
    if (!loopbackOpen || !renderSamples) unexpected("loopback extension");
    return lib;
}
void freeLibrary(void* p) { if (p) closeLibrary(p); }
void* getProcAddress(void* lib, const char* name)
{
    if (std::strcmp(name, "alcOpenDevice") == 0) return reinterpret_cast<void*>(&openLoopback);
    if (std::strcmp(name, "alcCreateContext") == 0) return reinterpret_cast<void*>(&createLoopback);
    if (std::strcmp(name, "alGetError") == 0) return reinterpret_cast<void*>(&logError);
    if (std::strcmp(name, "alGetProcAddress") == 0) return reinterpret_cast<void*>(&logProc);
    if (std::strcmp(name, "alIsExtensionPresent") == 0) return reinterpret_cast<void*>(&logExtension);
    return symbol(lib, name);
}
void outputDebugString(const char* text) { std::fputs(text, stderr); }
bool hasSoundDevice() { return true; } // A loopback device is supplied by openLoopback.
void sleep(unsigned int) { unexpected("sleep"); }
#if defined(_WIN32)
long exchange(volatile long* p, long v) { const long old = *p; *p = v; return old; }
#else
long exchange(std::atomic<long>* p, long v) { return p->exchange(v); }
#endif
Thread* createThread(void (__cdecl*)(Thread*), void*) { unexpected("createThread"); }
void joinAndDeleteThread(Thread*) { unexpected("joinAndDeleteThread"); }
bool threadShouldStop(const Thread*) { unexpected("threadShouldStop"); }
void* threadArgument(const Thread*) { unexpected("threadArgument"); }
} } }

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 1 || !*argv[1]) { std::puts("SKIP: pass an EAX-enabled OpenAL Soft library as the first command-line argument"); return 77; }
    if (argc < 3) { std::printf("usage: %s <OpenAL Soft library> <synthetic preset> [--patched]\n", argv[0]); return 1; }
    libraryPath = argv[1];
    FILE* libraryFile = std::fopen(libraryPath, "rb");
    if (!libraryFile) { std::puts("SKIP: the specified OpenAL Soft library file is absent"); return 77; }
    std::fclose(libraryFile);
    for (int i = 3; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--patched") == 0) expectPatched = true;
        else return 1;
    }
    FileIO io;
    FILE* f = std::fopen(argv[2], "rb");
    if (!f) { std::puts("FAIL synthetic preset cannot be opened"); return 1; }
    char buf[1024];
    while (const std::size_t n = std::fread(buf, 1, sizeof(buf), f)) io.preset.append(buf, n);
    const bool readError = std::ferror(f) != 0;
    std::fclose(f);
    if (readError || io.preset.empty()) return 1;
    getSoundEngine(); // Supplies the production trace and file callbacks; opens no device.
    parserIntegers(io);
    std::printf("EAX native listener=%zu source=%zu; no physical device\n",
        sizeof(EAXLISTENERPROPERTIES), sizeof(EAXBUFFERPROPERTIES));
    check(linearToMillibel(1.0f) == 0 && linearToMillibel(0.0f) == -10000
        && linearToMillibel(0.5f) == -602 && linearToMillibel(0.3f) == -1045,
        "source millibels at default, zero and weapon-component reverb levels");
    const Energy mono = run(io, 1, 0.46f, 1.0f, false);
    const Energy stereo = run(io, 2, 0.46f, 1.0f, false);
    const Energy music = run(io, 2, 0.46f, 1.0f, true);
    const Energy outdoors = run(io, 1, 0.0f, 1.0f, false);
    const Energy noSend = run(io, 1, 0.46f, 0.0f, false);
    check(mono.tail > 1e-6, "mono indoor reverb tail");
    check(expectPatched ? stereo.tail < 1e-9 : stereo.tail > 1e-6, "stereo policy matches library selection");
    check(expectPatched ? music.tail < 1e-9 : music.tail > 1e-6, "plain music source policy matches library selection");
    check(outdoors.tail < mono.tail*1e-6, "listener zero suppresses reverb");
    check(noSend.tail < mono.tail*1e-6, "source zero suppresses reverb");
    check(listenerSets == 5, "one listener update per fresh provider");
    rejectionLatches(io);
    std::printf("EAX game-code loopback: %s (%d failures); no sound device opened\n", failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
