// [TEMP] [CHOSEN, not recovered] Content-free light warning receiver and cap checks.
// Production source: Game/Objects/Visual/LightSource.cpp
#include "../BF2/Game/Objects/Visual/LightSource.h"
#include "../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#include "../BF2/Core/Debug.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
unsigned checks, failures;
void check(bool value, const char* description)
{
    ++checks;
    if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", description); }
}
struct NamedLight : LightSource {
    explicit NamedLight(const LightSourceTemplate* source) : LightSource(source) {}
    mutable unsigned nameReads = 0;
    mutable float firstAtName = 0, secondAtName = 0;
    std::string name = "instance name";
    const std::string& getName() const override
    {
        ++nameReads;
        firstAtName = getConeAngle1();
        secondAtName = getConeAngle2();
        return name;
    }
};
}

extern "C" int bf2ClientCheckMain(int, char**)
{
    // Filter the shipped fatal warning so its continuation and caches can be
    // inspected. Objects live until process exit; no scene is initialized.
    const bool enabled = debugOn[DebugTypeError];
    debugOn[DebugTypeError] = false;
    auto* source = new LightSourceTemplate;
    auto* light = new NamedLight(source);
    light->setConeAngle1(45.0f);
    light->setConeAngle2(90.0f);
    check(light->nameReads == 0, "ordinary angles do not request a warning name");
    light->setConeAngle1(181.0f);
    check(light->nameReads == 1 && light->firstAtName == 45.0f,
          "first warning dispatches object getName before the capped store");
    check(light->getConeAngle1() == 180.0f, "first cone is capped at 180");
    light->setConeAngle2(190.0f);
    check(light->nameReads == 2 && light->secondAtName == 90.0f,
          "second warning dispatches object getName before the capped store");
    check(light->getConeAngle2() == 180.0f, "second cone is capped at 180");
#if !DEDICATED
    const float radians = 180.0f * 0.01745329238474369f;
    check(light->getConeAngleRads1() == radians && light->getConeAngleRads2() == radians,
          "client radians caches follow the capped values");
#endif
    light->setConeAngle1(std::numeric_limits<float>::quiet_NaN());
    light->setConeAngle2(std::numeric_limits<float>::quiet_NaN());
    check(light->nameReads == 2 && std::isnan(light->getConeAngle1()) && std::isnan(light->getConeAngle2()),
          "unordered inputs retain their values without requesting a warning name");
    debugOn[DebugTypeError] = enabled;
    std::printf("light angles: %u checks, %u failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
