// [TEMP] [CHOSEN, not recovered] Observe script-output identity and retention, without sound instances.
// Production source: Sound/BfSound.cpp
#include "client_ui_fixture.h"
#include "../BF2/IO/Console/Console.h"
#define private public
#include "../BF2/Sound/BfSound.h"
#undef private
#include "../BF2/Core/EventManager.h"
#include "../BF2/Game/Main/Game.h"
struct OutputConsole : io::OldConsole {
    int calls = 0;
    bool run(const std::string& path, const std::string&, const std::string&,
             const std::string&, const std::string&, const std::string&, const std::string&,
             const std::string&, const std::string&, std::string& out) override {
        CHECK(&out == &io::Console::ignoredString_);
        CHECK(path == (calls % 2 ? "Common/Sound/ModGameSounds.con" : "Common/Sound/GameSounds.con"));
        out += calls++ % 2 ? "M" : "G";
        return true; // fixture console completed its selected output write.
    }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    setDedicated(true);
    eventManager = new EventManager;
    OutputConsole console;
    io::mainConsole = &console;
    BfSound sound;
    io::Console::ignoredString_ = "seed";
    sound.loadGameSounds();
    sound.loadGameSounds();
    CHECK(console.calls == 4 && io::Console::ignoredString_ == "seedGMGM");
    return finish();
}
