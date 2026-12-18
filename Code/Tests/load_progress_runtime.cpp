// [TEMP] [CHOSEN, not recovered] Content-free observation of the production loading callback.
#include "Core/Debug.h"
#include "Core/LoadStat.h"
#include <cstdio>
#include <string>
#include <vector>

void invokeLoadProgressFixture();
using namespace dice::hfe;
namespace {
std::vector<std::string> reports;
void observe(DebugType, const std::string&, const std::string&, int,
             const std::string&, const std::string& text, const std::string&, void*)
{
    reports.push_back(text);
}
}
int main()
{
    LoadStat state;
    auto* previous = loadStat;
    loadStat = &state;
    state.m_unknown0B = false;
    state.m_unknown24 = 0;
    state.m_unknown38 = 0;
    setDebugCallback(DEBUGTYPE_1, observe, nullptr);
    invokeLoadProgressFixture();
    invokeLoadProgressFixture();
    state.m_unknown38 = 0.015f;
    invokeLoadProgressFixture();
    state.m_unknown38 = 0;
    invokeLoadProgressFixture();
    state.m_unknown0B = true;
    invokeLoadProgressFixture();
    invokeLoadProgressFixture();
    setDebugCallback(DEBUGTYPE_1, nullptr, nullptr);
    loadStat = previous;
    const bool passed = reports == std::vector<std::string>({"Loaded 0%", "Loaded 1%", "Loaded 0%", "Loaded 100%"});
    if (!passed)
        for (const auto& text : reports) std::fprintf(stderr, "observed: %s\n", text.c_str());
    std::printf("loading progress: %s\n", passed ? "passed" : "failed");
    return passed ? 0 : 1;
}
