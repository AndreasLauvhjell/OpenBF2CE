// [TEMP] [CHOSEN, not recovered] Profile console metadata and live values, without files/devices.
#include "../BF2/Core/ConsoleObjectMacro.h"
#include "../BF2/Game/LocalProfileManager.h"
#include "../BF2/Game/Main/BF2ClientSeams.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace dice { namespace hfe {
struct LocalProfileFixture {
    static void select(LocalProfileManager& manager, LocalProfile* profile)
    { manager.m_currentProfile = profile; }
};
ConsoleObjectList& localProfileConsoleObjects();
} }
using namespace dice::hfe;
static int checks, failures;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)
static ConsoleObject* row(const char* name)
{
    for (auto* entry : localProfileConsoleObjects())
        if (std::strcmp(entry->getFunctionName(), name) == 0) return entry;
    std::abort();
}
extern "C" int bf2ClientCheckMain(int, char**)
{
    LocalProfileManager manager;
    LocalProfile profile;
    LocalProfileFixture::select(manager, &profile);
    g_localProfileManager = &manager;
    for (const char* name : {"setName", "setNick", "setGamespyNick", "setEmail", "setNumTimesLoggedIn"}) {
        auto* entry = row(name);
        const bool numeric = std::strcmp(name, "setNumTimesLoggedIn") == 0;
        CHECK(entry->getType() == 1 && entry->isDynamic() && entry->isSetGet());
        CHECK(entry->getMinNoArgs() == 0 && entry->getMaxNoArgs() == 1);
        CHECK(std::strcmp(entry->getReturnType(), numeric ? "int" : "std::string") == 0);
        std::string value = numeric ? "17" : "value with spaces";
        CHECK(entry->execute(&value, 1).empty() && !entry->hasReturnValue());
        CHECK(entry->execute(nullptr, 0) == value && entry->hasReturnValue());
    }
    auto* password = row("setPassword");
    CHECK(password->getType() == 3 && password->isDynamic() && !password->isSetGet());
    CHECK(password->getMinNoArgs() == 1 && password->getMaxNoArgs() == 1);
    CHECK(std::strcmp(password->getReturnType(), "std::string") == 0);
    // Empty encoded input takes the original no-codec-work path.
    std::string empty;
    CHECK(password->execute(&empty, 1).empty() && !password->hasReturnValue());
    std::printf("%d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
