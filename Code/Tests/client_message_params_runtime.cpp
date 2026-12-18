// [TEMP] [CHOSEN, not recovered] Compile the actual message handler into this fixture.
// The alternate entry never initializes BF2, the host, a window or a sound device.
#ifndef BF2_MESSAGE_SOURCE
#define BF2_MESSAGE_SOURCE "../BF2/Game/Main/BF2.cpp"
#endif
#include BF2_MESSAGE_SOURCE
#include "../BF2/Menu/MainMenuLogic.h"
#include <cstdint>
namespace {
struct Menu : dice::hfe::MainMenuLogic {
    int escapes = 0;
    dice::hfe::BF2Console* getConsole() const override { return nullptr; }
    void onEscape() override { ++escapes; }
};
bool closeCommand(std::uintptr_t wParam)
{
    bool destroyed = false;
    auto DestroyWindow = [&](int) { destroyed = true; };
    int hwnd = 1;
    switch (0) { case 0:
#include "window_close_arm.h"
    }
dispatch:
    return destroyed;
}
}
extern "C" int bf2ClientCheckMain(int, char**)
{
    using namespace dice::hfe;
    unsigned failures = 0;
    SettingsRepostitory config;
    auto* savedSettings = settings;
    auto* savedMenu = menuLogic;
    settings = &config;
    Menu menu;
    menuLogic = &menu;
    for (WPARAM value : {WPARAM(27), WPARAM(0x11b), WPARAM(0x100001b)})
        bf2MessageHandler(nullptr, WM_CHAR, value, 0);
    if (menu.escapes != 3) { ++failures; std::fprintf(stderr, "FAIL escapes=%d expected=3\n", menu.escapes); }
    for (std::uintptr_t value : {2u, 0x10002u, 0xffff0002u})
        if (!closeCommand(value)) { ++failures; std::fprintf(stderr, "FAIL close=%zx\n", value); }
    if (closeCommand(3) || closeCommand(0x20000)) ++failures;
    settings = savedSettings;
    menuLogic = savedMenu;
    std::printf("8 checks, %u failures (Win32 close arm with observer)\n", failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
