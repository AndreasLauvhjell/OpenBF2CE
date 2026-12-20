// [CHOSEN, not recovered] Device-free check of the bundled OpenAL Soft's EAX send policy
// (Code/Build/openal-soft-patches/0001-eax-no-sends-for-multichannel-sources.patch).
//
// Retail's OpenAL never fed a multi-channel source to the EAX environment; the patch gives OpenAL
// Soft the same rule. This check loads the library named on the command line, renders through
// ALC_SOFT_loopback into memory (no audio device, no output), sets an indoor EAX 3 listener the
// way OpenALProvider::updateReverb does, plays a one-frame impulse on a plain source the way the
// music worker creates its source, and measures the energy left after 200 ms, when only reverb
// can remain:
//   mono source   -> a reverb tail (EAX itself works),
//   stereo source -> no tail (the patched rule), while its dry impulse is still heard.
//
// Usage: bf2_openal_eax_stereo_check <path to BF2OpenAL.dll / libopenal>
// Exit codes: 0 pass, 1 fail, 77 library path omitted or file absent (CTest reports a skip).
// Needs the bundled OpenAL Soft built with ALSOFT_EAX=ON on the target platform.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define OAL_CALL __cdecl
static void* openLibrary(const char* path) { return (void*) LoadLibraryA(path); }
static void* symbol(void* lib, const char* name) { return (void*) GetProcAddress((HMODULE) lib, name); }
#else
#include <dlfcn.h>
#define OAL_CALL
static void* openLibrary(const char* path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void* symbol(void* lib, const char* name) { return dlsym(lib, name); }
#endif

namespace {

typedef int ALenum;
typedef int ALint;
typedef unsigned int ALuint;
typedef int ALsizei;
typedef char ALboolean;
struct Device;
struct Context;

enum : int {
    AL_GAIN = 0x100A, AL_FORMAT_MONO16 = 0x1101, AL_FORMAT_STEREO16 = 0x1103,
    ALC_FREQUENCY = 0x1007, ALC_FORMAT_CHANNELS_SOFT = 0x1990, ALC_FORMAT_TYPE_SOFT = 0x1991,
    ALC_STEREO_SOFT = 0x1501, ALC_FLOAT_SOFT = 0x1406, ALC_MAX_AUXILIARY_SENDS = 0x20003
};

struct Guid { std::uint32_t d1; std::uint16_t d2, d3; std::uint8_t d4[8]; };
// The EAX 3.0 listener property set (the GUID BF2Audio passes, BfOpenAL.cpp).
const Guid kEaxListener = {0xA8FA6882, 0xB476, 0x11D3, {0xBD, 0xB9, 0x00, 0xC0, 0xF0, 0x2D, 0xDF, 0x87}};

struct EaxVector { float x, y, z; };
struct EaxListener {                       // EAX 3.0 listener block, 112 bytes, 32-bit longs
    std::uint32_t ulEnvironment; float flEnvironmentSize, flEnvironmentDiffusion;
    std::int32_t lRoom, lRoomHF, lRoomLF; float flDecayTime, flDecayHFRatio, flDecayLFRatio;
    std::int32_t lReflections; float flReflectionsDelay; EaxVector vReflectionsPan;
    std::int32_t lReverb; float flReverbDelay; EaxVector vReverbPan;
    float flEchoTime, flEchoDepth, flModulationTime, flModulationDepth, flAirAbsorptionHF,
          flHFReference, flLFReference, flRoomRolloffFactor; std::uint32_t ulFlags;
};
static_assert(sizeof(EaxListener) == 112, "EAX 3.0 listener block");

typedef void*     (OAL_CALL* PfnAlcGetProcAddress)(Device*, const char*);
typedef Device*   (OAL_CALL* PfnLoopbackOpen)(const char*);
typedef void      (OAL_CALL* PfnRender)(Device*, void*, ALsizei);
typedef Context*  (OAL_CALL* PfnCreateContext)(Device*, const ALint*);
typedef ALboolean (OAL_CALL* PfnMakeCurrent)(Context*);
typedef void      (OAL_CALL* PfnDestroyContext)(Context*);
typedef ALboolean (OAL_CALL* PfnCloseDevice)(Device*);
typedef ALboolean (OAL_CALL* PfnIsExtensionPresent)(const char*);
typedef void*     (OAL_CALL* PfnGetProcAddress)(const char*);
typedef void      (OAL_CALL* PfnGen)(ALsizei, ALuint*);
typedef void      (OAL_CALL* PfnBufferData)(ALuint, ALenum, const void*, ALsizei, ALsizei);
typedef void      (OAL_CALL* PfnQueue)(ALuint, ALsizei, const ALuint*);
typedef void      (OAL_CALL* PfnSourcef)(ALuint, ALenum, float);
typedef void      (OAL_CALL* PfnSourcePlay)(ALuint);
typedef void      (OAL_CALL* PfnUnqueue)(ALuint, ALsizei, ALuint*);
typedef ALenum    (OAL_CALL* PfnGetError)();
typedef ALenum    (OAL_CALL* PfnEaxSet)(const Guid*, ALuint, ALuint, void*, ALuint);

struct Api {
    PfnAlcGetProcAddress alcGetProcAddress;
    PfnCreateContext alcCreateContext; PfnMakeCurrent alcMakeContextCurrent;
    PfnDestroyContext alcDestroyContext; PfnCloseDevice alcCloseDevice;
    PfnIsExtensionPresent alIsExtensionPresent; PfnGetProcAddress alGetProcAddress;
    PfnGen alGenSources, alGenBuffers, alDeleteSources, alDeleteBuffers;
    PfnBufferData alBufferData; PfnQueue alSourceQueueBuffers;
    PfnSourcef alSourcef; PfnSourcePlay alSourcePlay;
    PfnSourcePlay alSourceStop; PfnUnqueue alSourceUnqueueBuffers; PfnGetError alGetError;
    PfnLoopbackOpen loopbackOpen; PfnRender render;
};

const int kRate = 44100;

bool setRoom(const Api& al, PfnEaxSet set, EaxListener& p)
{
    (void) al;
    return set(&kEaxListener, 1, 0, &p, sizeof p) == 0;
}

struct Energy { double dry; double tail; bool ok; };

bool musicCleanup(const Api& al, Device* device)
{
    ALuint source = 0, buffers[12] = {}, unqueued[12] = {};
    al.alGenSources(1, &source);
    al.alGenBuffers(12, buffers);
    const std::int16_t silence[1024] = {};
    for (ALuint buffer : buffers)
        al.alBufferData(buffer, AL_FORMAT_STEREO16, silence, sizeof(silence), kRate);
    al.alSourceQueueBuffers(source, 12, buffers);
    al.alSourcePlay(source);
    float out[128] = {};
    al.render(device, out, 64); // The queue still has over 6,000 frames when stopped.
    al.alSourceStop(source);
    al.alSourceUnqueueBuffers(source, 12, unqueued);
    al.alDeleteBuffers(12, buffers);
    const bool ok = al.alGetError() == 0;
    al.alDeleteSources(1, &source);
    std::printf("%s active music queue stops, unqueues 12 buffers and deletes without detach\n", ok ? "PASS" : "FAIL");
    return ok;
}

// One loopback context per case, so no EAX state carries over between cases.
Energy render(const Api& al, int channels)
{
    Energy result = {0.0, 0.0, false};
    Device* device = al.loopbackOpen(nullptr);
    if (!device) { std::printf("FAIL loopback device did not open\n"); return result; }
    const ALint attributes[] = { ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_FLOAT_SOFT,
                                 ALC_FREQUENCY, kRate, ALC_MAX_AUXILIARY_SENDS, 4, 0 };
    Context* context = al.alcCreateContext(device, attributes);
    if (!context || !al.alcMakeContextCurrent(context)) { std::printf("FAIL loopback context\n"); return result; }
    PfnEaxSet eaxSet = al.alIsExtensionPresent("EAX3.0") ? (PfnEaxSet) al.alGetProcAddress("EAXSet") : nullptr;
    if (!eaxSet)
    {
        std::printf("FAIL the library offers no EAX 3.0 (an OpenAL Soft built without ALSOFT_EAX?)\n");
    }
    else
    {
        // An indoor room with a long decay, at full room level (preset room plus a listener reverb
        // level that leaves it at 0 mB), sent whole as OpenALProvider::updateReverb sends it.
        EaxListener p = {};
        p.ulEnvironment = 0;          p.flEnvironmentSize = 7.5f;   p.flEnvironmentDiffusion = 1.0f;
        p.lRoom = 0;                  p.lRoomHF = 0;                p.lRoomLF = 0;
        p.flDecayTime = 2.5f;         p.flDecayHFRatio = 0.8f;      p.flDecayLFRatio = 1.0f;
        p.lReflections = 0;           p.flReflectionsDelay = 0.02f;
        p.lReverb = 200;              p.flReverbDelay = 0.03f;
        p.flEchoTime = 0.25f;         p.flModulationTime = 0.25f;   p.flAirAbsorptionHF = -5.0f;
        p.flHFReference = 5000.0f;    p.flLFReference = 250.0f;     p.ulFlags = 0x3F;
        if (!setRoom(al, eaxSet, p))
        {
            std::printf("FAIL EAXSet on the listener was refused\n");
        }
        else
        {
            // A plain source as the music worker makes it: no source-relative flag, no EAX source call.
            ALuint source = 0, buffer = 0;
            al.alGenSources(1, &source);
            // Same pre-play ordering as OpenALSample::start: zero, update gain, play.
            al.alSourcef(source, AL_GAIN, 0.0f);
            bool sourceBlock = true;
            al.alGenBuffers(1, &buffer);
            std::vector<std::int16_t> pcm(static_cast<std::size_t>(kRate / 10) * channels, 0);
            for (int c = 0; c < channels; ++c)
                pcm[c] = 30000;                                   // a one-frame impulse
            al.alBufferData(buffer, channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, pcm.data(),
                            static_cast<ALsizei>(pcm.size() * sizeof(std::int16_t)), kRate);
            al.alSourceQueueBuffers(source, 1, &buffer);
            al.alSourcef(source, AL_GAIN, 1.0f);
            al.alSourcePlay(source);
            std::vector<float> out(static_cast<std::size_t>(kRate) * 2 * 2);     // 2 s, stereo float
            al.render(device, out.data(), kRate * 2);
            const std::size_t split = static_cast<std::size_t>(kRate / 5) * 2;        // 200 ms
            for (std::size_t i = 0; i < out.size(); ++i)
                (i < split ? result.dry : result.tail) += static_cast<double>(out[i]) * out[i];
            result.ok = sourceBlock && std::isfinite(result.dry) && std::isfinite(result.tail);
            al.alSourceStop(source);
            al.alSourceUnqueueBuffers(source, 1, &buffer);
            al.alDeleteBuffers(1, &buffer);
            const bool unqueued = al.alGetError() == 0;
            std::printf("%s stopped streaming buffer unqueues and deletes without detach\n", unqueued ? "PASS" : "FAIL");
            result.ok = result.ok && unqueued;
            al.alDeleteSources(1, &source);
            result.ok = musicCleanup(al, device) && result.ok;
        }
    }
    al.alcMakeContextCurrent(nullptr);
    al.alcDestroyContext(context);
    al.alcCloseDevice(device);
    return result;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc == 1 || (argc == 2 && !*argv[1]))
    {
        std::puts("SKIP: pass an EAX-enabled OpenAL Soft library as the first command-line argument");
        return 77;
    }
    if (argc != 2)
    {
        std::printf("usage: %s <BF2OpenAL.dll or libopenal>\n", argv[0]);
        return 1;
    }
    // A library that loads is checked even without a file on disk (system libraries in a loader
    // cache); one that does not load is a skip only when no such file exists.
    void* lib = openLibrary(argv[1]);
    if (!lib)
    {
        if (FILE* f = std::fopen(argv[1], "rb"))
        {
            std::fclose(f);
            std::printf("FAIL %s does not load\n", argv[1]);
            return 1;
        }
        std::printf("SKIP %s does not exist (build it with Code/Build/build_openal_soft.py)\n", argv[1]);
        return 77;
    }

    Api al = {};
    al.alcGetProcAddress     = (PfnAlcGetProcAddress) symbol(lib, "alcGetProcAddress");
    al.alcCreateContext      = (PfnCreateContext) symbol(lib, "alcCreateContext");
    al.alcMakeContextCurrent = (PfnMakeCurrent) symbol(lib, "alcMakeContextCurrent");
    al.alcDestroyContext     = (PfnDestroyContext) symbol(lib, "alcDestroyContext");
    al.alcCloseDevice        = (PfnCloseDevice) symbol(lib, "alcCloseDevice");
    al.alIsExtensionPresent  = (PfnIsExtensionPresent) symbol(lib, "alIsExtensionPresent");
    al.alGetProcAddress      = (PfnGetProcAddress) symbol(lib, "alGetProcAddress");
    al.alGenSources          = (PfnGen) symbol(lib, "alGenSources");
    al.alGenBuffers          = (PfnGen) symbol(lib, "alGenBuffers");
    al.alDeleteSources       = (PfnGen) symbol(lib, "alDeleteSources");
    al.alDeleteBuffers       = (PfnGen) symbol(lib, "alDeleteBuffers");
    al.alBufferData          = (PfnBufferData) symbol(lib, "alBufferData");
    al.alSourceQueueBuffers  = (PfnQueue) symbol(lib, "alSourceQueueBuffers");
    al.alSourcef             = (PfnSourcef) symbol(lib, "alSourcef");
    al.alSourcePlay          = (PfnSourcePlay) symbol(lib, "alSourcePlay");
    al.alSourceStop          = (PfnSourcePlay) symbol(lib, "alSourceStop");
    al.alSourceUnqueueBuffers = (PfnUnqueue) symbol(lib, "alSourceUnqueueBuffers");
    al.alGetError            = (PfnGetError) symbol(lib, "alGetError");
    if (!al.alcGetProcAddress || !al.alcCreateContext || !al.alcMakeContextCurrent || !al.alcDestroyContext
        || !al.alcCloseDevice || !al.alIsExtensionPresent || !al.alGetProcAddress || !al.alGenSources
        || !al.alGenBuffers || !al.alDeleteSources || !al.alDeleteBuffers || !al.alBufferData
        || !al.alSourceQueueBuffers || !al.alSourcef || !al.alSourcePlay || !al.alSourceStop
        || !al.alSourceUnqueueBuffers || !al.alGetError)
    {
        std::printf("FAIL %s lacks a standard OpenAL export\n", argv[1]);
        return 1;
    }
    al.loopbackOpen = (PfnLoopbackOpen) al.alcGetProcAddress(nullptr, "alcLoopbackOpenDeviceSOFT");
    al.render       = (PfnRender) al.alcGetProcAddress(nullptr, "alcRenderSamplesSOFT");
    if (!al.loopbackOpen || !al.render)
    {
        std::printf("FAIL %s has no ALC_SOFT_loopback (not OpenAL Soft?)\n", argv[1]);
        return 1;
    }

    const Energy mono = render(al, 1);
    const Energy stereo = render(al, 2);
    if (!mono.ok || !stereo.ok)
        return 1;
    std::printf("mono   source: dry %.6f, tail after 200 ms %.6f\n", mono.dry, mono.tail);
    std::printf("stereo source: dry %.6f, tail after 200 ms %.6f\n", stereo.dry, stereo.tail);

    int failures = 0;
    const bool monoReverb = mono.tail > 1e-3;
    std::printf("%s mono source keeps its EAX reverb send\n", monoReverb ? "PASS" : "FAIL");
    failures += !monoReverb;
    const bool stereoDry = stereo.dry > 1e-3;
    std::printf("%s stereo source still plays its direct path\n", stereoDry ? "PASS" : "FAIL");
    failures += !stereoDry;
    const bool stereoNoReverb = stereo.tail < 1e-9;
    std::printf("%s stereo source has no EAX reverb send\n", stereoNoReverb ? "PASS" : "FAIL");
    failures += !stereoNoReverb;
    return failures ? 1 : 0;
}
