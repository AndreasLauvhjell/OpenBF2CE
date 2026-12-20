// [TEMP] [CHOSEN, not recovered] Production map-slope return and caller stores.
#include "../BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/MapProperties.h"
#include "../BF2/AI/AIDLL/AI/Main/IAIPathfinding.h"
#include "../BF2/AI/AIInterface/BFKnowledge/AIPlayer.h"
#include "../BF2/AI/AIInterface/BFKnowledge/BFTerrain.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>

using namespace dice::hfe::ai;
using Carrier = bf2x87::AIExtendedReturn;
static_assert(std::is_same<decltype(std::declval<IAIPlayer&>().getFieldOfViewModifier()), Carrier>::value, "player carrier");
static_assert(std::is_same<decltype(std::declval<IAITerrain&>().getSlope(0, 0)), Carrier>::value, "terrain carrier");
static_assert(std::is_same<decltype(std::declval<IAIPathfindingSetup::IMapContainer&>().getMaxSlope()), Carrier>::value, "map carrier");

template<class Bits, class Scalar> Bits bits(Scalar value)
{
    Bits result;
    static_assert(sizeof(result) == sizeof(value), "width");
    std::memcpy(&result, &value, sizeof result);
    return result;
}

int main()
{
    MapProperties properties;
    const float inputs[] = {0, -1, 1};
    // ELF 002FE197 returns ST0. 003A8AEA/003A8B30 store double and
    // 00476C81 stores float. Exact endpoint values under the chosen library
    // policy are pi/2, pi and zero; these constants are independent of the
    // production helper and catch a premature float return before FSTPL.
    const std::uint64_t doubles[] = {0x3ff921fb54442d18ULL, 0x400921fb54442d18ULL, 0};
    const std::uint32_t floats[] = {0x3fc90fdbU, 0x40490fdbU, 0};
    unsigned failures = 0;
    for (unsigned i = 0; i != 3; ++i)
    {
        properties.m_maxSlopeCos = inputs[i];
        const Carrier value = properties.getMaxSlope();
        failures += bits<std::uint64_t>(static_cast<double>(value)) != doubles[i];
        failures += bits<std::uint32_t>(static_cast<float>(value)) != floats[i];
    }
    std::printf("library return arithmetic: 6 stores, %u failures\n", failures);
    return failures ? 1 : 0;
}
