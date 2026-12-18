// [TEMP] [CHOSEN, not recovered] Console-output and load observers only; no audio device is opened.
// Production source: Sound/BfSound.cpp
#include "client_ui_fixture.h"
#include "../BF2/IO/Console/Console.h"
#include "../BF2/Sound/BfSound.h"
#include "../BF2/Core/EventManager.h"
#include "../BF2/Game/Main/Game.h"
struct OutputConsole : io::OldConsole {
    int calls = 0;
    bool run(const std::string& path, const std::string&, const std::string&,
             const std::string&, const std::string&, const std::string&, const std::string&,
             const std::string&, const std::string&, std::string& out) override {
        if (path == "Common/Sound/AudioTweak.con") {
            CHECK(&out == &io::Console::ignoredString_);
            out += "T";
            ++calls;
        }
        return true; // fixture console completed its selected output write.
    }
};
struct LoadEngine : NullSoundEngine {
    int loads = 0;
    void* getSoundFiles(int* count) override { *count = 0; return nullptr; }
    void loadSoundFiles() override { ++loads; }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    setDedicated(true);
    eventManager = new EventManager;
    OutputConsole console;
    io::mainConsole = &console;
    LoadEngine engine;
    g_soundEngine = &engine;
    BfSound sound;
    io::Console::ignoredString_ = "seed";
    sound.handleEvent(ECCore, 3, nullptr, nullptr);
    sound.handleEvent(ECCore, 3, nullptr, nullptr);
    CHECK(console.calls == 2 && engine.loads == 2);
    CHECK(io::Console::ignoredString_ == "seedTT");
    return finish();
}
