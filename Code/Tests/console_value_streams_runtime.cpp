// [TEMP] [CHOSEN, not recovered] Content-free stream checks. Include the real TUs
// to reach their anonymous-namespace operators; the runner omits their original objects.
#include "../BF2/Game/Objects/Game/ModuleWorldObjTemplGame.cpp"
#include "../BF2/Game/Utility/Vars.cpp"
#include "../BF2/Game/Objects/EngineTemplate.h"
#include "../BF2/IO/Network/ProtocolLayer/PResult.h"
#include <utility>

namespace dice { namespace hfe { namespace world { namespace {
unsigned checks = 0, failures = 0;
void check(bool passed, const char* message)
{
    ++checks;
    if (!passed) { ++failures; std::fprintf(stderr, "FAIL: %s\n", message); }
}

template<class T>
void read(const std::string& token, int expected, int previous = 99)
{
    T value = static_cast<T>(previous);
    std::istringstream stream(token);
    check(&(stream >> value) == &stream && static_cast<int>(value) == expected, "reader value/reference");
    check(stream.fail() == token.empty(), "reader preserves extraction state");
}

template<class T>
void write(int value, const std::string& expected)
{
    std::ostringstream stream;
    stream << "prefix:";
    check(&(stream << static_cast<T>(value)) == &stream, "writer stream reference");
    check(stream.str() == "prefix:" + expected, "writer appends exact text");
    if (expected.empty())
    {
        stream.width(7);
        stream << static_cast<T>(value);
        check(stream.width() == 7, "unmapped writer performs no insertion");
    }
}

template<class T, unsigned N>
void exactNames(const char* const (&names)[N], unsigned prefix)
{
    for (unsigned i = 0; i < N; ++i)
    {
        read<T>(names[i], i);
        read<T>(names[i] + prefix, i);
        read<T>(std::to_string(i), N);
        std::string lower = names[i];
        lower[0] = static_cast<char>(lower[0] + ('a' - 'A'));
        read<T>(lower, N);
        write<T>(i, names[i]);
    }
    read<T>("unknown", N);
    read<T>("", N);
    T value = static_cast<T>(99);
    std::istringstream failed(names[0]);
    failed.setstate(std::ios::failbit);
    failed >> value;
    check(static_cast<int>(value) == N && failed.fail(), "pre-failed read writes sentinel");
    write<T>(-1, ""); write<T>(N, ""); write<T>(99, "");
}
} } } }

int main()
{
    using namespace dice::hfe::world;
    const char* const ammo[] = {"ATNone", "ATAmmoBar", "ATIcon", "ATIconAndStrengthBar",
        "ATIconAndReloadBar", "ATIconNoText", "ATIconAndHeatBar"};
    const char* const bars[] = {"ABNone", "ABAmmoBarOnly", "ABAmmoBarHeatBar", "ABAmmoBarReloadBar",
        "ABHeatBarOnly", "ABReloadBarOnly", "ABIconOnly"};
    const char* const cross[] = {"CHTNone", "CHTIcon", "CHTCrossHair"};
    exactNames<AmmoType>(ammo, 2);
    exactNames<AmmoBar>(bars, 2);
    exactNames<CrossHairType>(cross, 3);

    for (const auto& entry : {std::make_pair("CPSpawnGroup", 2), {"CPObjectSpawner", 4}, {"CPAreaValue", 16},
                              {"SpawnGroup", 2}, {"cpobjectspawner", 2}, {"4", 2}, {"unknown", 2}, {"", 2}})
        read<ControlPointType>(entry.first, entry.second);
    ControlPointType cp = static_cast<ControlPointType>(16);
    std::istringstream failedCP("CPAreaValue");
    failedCP.setstate(std::ios::failbit);
    failedCP >> cp;
    check(static_cast<int>(cp) == 2 && failedCP.fail(), "pre-failed control-point read writes 2");

    for (const auto& entry : {std::make_pair("TTYNone", 0), {"TTYTime", 1}, {"TTYMove", 4}, {"TTYFire", 2},
                              {"ttynone", 0}, {"ttytime", 1}, {"ttymove", 4}, {"ttyfire", 2},
                              {"0", 0}, {"1", 1}, {"2", 2}, {"4", 4}, {"x", 0}, {"-", 0},
                              {"3", 16}, {"9", 16}, {"04", 16}, {"Time", 16}, {"unknown", 16}, {"", 16}})
        read<TriggerType>(entry.first, entry.second, 16);
    TriggerType trigger = static_cast<TriggerType>(16);
    std::istringstream failedTrigger("TTYTime");
    failedTrigger.setstate(std::ios::failbit);
    failedTrigger >> trigger;
    check(static_cast<int>(trigger) == 16 && failedTrigger.fail(), "pre-failed trigger read preserves value");
    write<TriggerType>(0, "TTYNone"); write<TriggerType>(1, "TTYTime");
    write<TriggerType>(2, "TTYFire"); write<TriggerType>(4, "TTYMove");
    write<TriggerType>(3, ""); write<TriggerType>(8, ""); write<TriggerType>(16, "");

    const char* const tooltips[] = {"TTHeavyTank", "TTLightTank", "TTArtillery", "TTApc", "TTScoutCar",
        "TTFighter", "TTDiveBomber", "TTBomber", "TTAAGun", "TTStationaryMG", "TTDestroyer", "TTBattleship",
        "TTCarrier", "TTSubmarine", "TTLcvp", "", "TTBF110", "TTMosquito", "TTATGun", "TTArmoredCar",
        "TTSturmGeschutz", "TTM3GMC"};
    for (int i = 0; i < 22; ++i) write<ToolTipType>(i, tooltips[i]);
    write<ToolTipType>(-1, ""); write<ToolTipType>(22, ""); write<ToolTipType>(99, "");

    for (const auto& entry : {std::make_pair(1, "c_ETPlane"), {2, "c_ETCar"}, {6, "c_ETTank"},
                              {9, "c_ETShip"}, {17, "c_ETRocket"}, {25, "c_ETTorpedo"}, {33, "c_ETHelicopter"},
                              {66, "c_ETNewCar"}, {70, "c_ETNewTank"}, {194, "c_ETNewCar2"}})
        write<EngineType>(entry.first, entry.second);
    write<EngineType>(-1, ""); write<EngineType>(0, ""); write<EngineType>(3, ""); write<EngineType>(195, "");
    write<heatBarType>(4, "R"); write<heatBarType>(5, "G"); write<heatBarType>(6, "B");
    write<heatBarType>(-1, ""); write<heatBarType>(3, ""); write<heatBarType>(7, "");

    const char* const results[] = {"PROk", "PRNewConnection", "PRServerIsFull", "Unknown", "PRConnectFailed",
        "PRInvalidParam", "PRSocketFailed", "PRAllocFailed", "PRNoPacket", "PRFailed", "PRTimeOut",
        "PRIgnored", "PRSystem", "PRDisconnect", "PRRecvBufferOverflow", "PRSendBufferOverflow",
        "PRPacketTooBig", "PRInvalidPassword", "PRConnecting"};
    for (int i = 0; i < 19; ++i) write<dice::hfe::io::PResult>(i, results[i]);
    for (int i = 19; i < 30; ++i) write<dice::hfe::io::PResult>(i, "Unknown");
    write<dice::hfe::io::PResult>(30, "PRInvalidReservedPassword");
    write<dice::hfe::io::PResult>(31, "Unknown");

    dice::hfe::ConfigValue a, b;
    for (const auto& names : {std::make_pair("a", "aa"), {"A", "a"}, {"a", "b"}, {"", "a"}})
    {
        a.myName = names.first; b.myName = names.second;
        check(a < b && !(b < a) && !(a < a), "configuration name ordering");
    }
    std::printf("Console value streams: %u/%u checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
