// [CHOSEN, not recovered] Client rest-contact physics settings on the `openbf2` console object.
// OpenBF2 extension; no retail image defines these commands. See Physics/RestContactSettings.h.

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"
#include "../../IO/Console/Console.h"
#include "../../Physics/RestContactSettings.h"

#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace {
const char* const kOpenBf2RestContactConsoleTag = "openbf2.physics.restcontact.console";

void report()
{
    const rest_contact_settings::State& s = rest_contact_settings::state();
    char line[160];
    std::snprintf(line, sizeof(line), "restGravityComp %d, restGravityCompSize %g m (retail 0, %g m)",
                  s.enabled ? 1 : 0, s.size, rest_contact_settings::kRetailGravityCompSize);
    if (io::mainConsole)
        io::mainConsole->output(std::string(line) + "\n");
}

bool queryRestGravityComp()
{
    report();
    return rest_contact_settings::state().enabled;
}

void changeRestGravityComp(bool on)
{
    rest_contact_settings::setEnabled(on);
    report();
}

float queryRestGravityCompSize()
{
    report();
    return rest_contact_settings::state().size;
}

void changeRestGravityCompSize(float size)
{
    rest_contact_settings::setSize(size);
    report();
}
} // anonymous namespace

// openbf2.physics.restGravityComp 0|1 - 1 (default): bodies under restGravityCompSize on every axis feel
// 0.1 of gravity while resting on two or more contacts; 0 = retail 0.5 m cap.
// openbf2.physics.restGravityCompSize <metres> - the cap used while restGravityComp is 1.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.restGravityComp", bool, true,
                              queryRestGravityComp(), changeRestGravityComp, kOpenBf2RestContactConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.restGravityCompSize", float, true,
                              queryRestGravityCompSize(), changeRestGravityCompSize, kOpenBf2RestContactConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp), client images only.
ConsoleObjectList& openBf2RestContactConsoleObjects()
{
    return consoleBindingList(kOpenBf2RestContactConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
