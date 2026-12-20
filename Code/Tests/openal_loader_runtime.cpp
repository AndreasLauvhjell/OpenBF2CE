// [TEMP] [CHOSEN, not recovered] Production POSIX loader provenance; no device or context.
#include "../BF2/Sound/SoundEngine/BfSoundEngine.h"
#include "../BF2/Sound/SoundEngine/Win32System.h"
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <sys/stat.h>

static void* symbol(void* module, const char* name) { return dlsym(module, name); }

int main(int argc, char** argv)
{
    dice::hfe::getSoundEngine(); // Initializes the production trace without opening a device.
    if (argc == 4 && std::strcmp(argv[1], "--loader") == 0)
    {
        void* bundled = nullptr;
        const char* request = argv[2];
        if (std::strcmp(request, "system-after-bundle") == 0)
        {
            bundled = dice::hfe::win32::loadLibrary("BF2OpenAL.dll");
            if (!bundled) return 1;
            request = "OpenAL32.dll";
        }
        void* module = dice::hfe::win32::loadLibrary(request);
        bool ok = !module && (std::strcmp(argv[3], "missing") == 0 || std::strcmp(argv[3], "refused") == 0);
        if (module && std::strcmp(argv[3], "missing") != 0 && std::strcmp(argv[3], "refused") != 0)
        {
            Dl_info loaded = {};
            if (dladdr(symbol(module, "alGetError"), &loaded) && loaded.dli_fname)
            {
                struct stat actual = {}, expected = {};
                ok = std::strcmp(loaded.dli_fname, argv[3]) == 0
                    || (::stat(loaded.dli_fname, &actual) == 0 && ::stat(argv[3], &expected) == 0
                        && actual.st_dev == expected.st_dev && actual.st_ino == expected.st_ino);
                std::printf("Loaded %s\n", loaded.dli_fname);
            }
        }
        dice::hfe::win32::freeLibrary(module);
        dice::hfe::win32::freeLibrary(bundled);
        std::printf("%s loader provenance %s\n", ok ? "PASS" : "FAIL", request);
        return ok ? 0 : 1;
    }
    std::fprintf(stderr, "usage: %s --loader <library request> <expected path|missing|refused>\n", argv[0]);
    return 1;
}
