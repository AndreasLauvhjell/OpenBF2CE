// [TEMP] [CHOSEN, not recovered] Content-free arithmetic, stream and cover-ownership checks.
#include "IO/Console/ConsoleUtils.h"
#include "Game/GameLogic/ModuleGameLogic.h"
#include "Scene/Object/ObjectTemplateUtil.h"
#include "Scene/Object/PlayerManager.h"
#include "IO/File/FileManager.h"
#include "IO/File/UnixFileSystem.h"
#include "AI/AIInterface/BFKnowledge/AITemplateCover.h"
#include "AI/AIInterface/BFKnowledge/PlanePolygon.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>

namespace {
int checks = 0;
int failures = 0;
void check(bool condition, const char* name)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL %s\n", name); }
}

// [TEMP] Observes ownership of the supplied polygon without initializing the AI or engine.
struct OwnedPolygon : dice::hfe::PlanePolygon
{
    explicit OwnedPolygon(int& count) : deleted(count) {}
    ~OwnedPolygon() override { ++deleted; }
    int& deleted;
};

// [TEMP] Records the extracted name; no player is created or registered.
struct Players : dice::hfe::world::PlayerManager
{
    std::string name;
    int lookups = 0;
    dice::hfe::world::IPlayer* getPlayerFromName(const std::string& value) override
    {
        ++lookups;
        name = value;
        return nullptr;
    }
};

// [TEMP] Captures physical-open attempts; no path is opened on the host.
struct Files : dice::hfe::io::UnixFileSystem
{
    std::vector<std::string> paths;
    const std::string home = "home";
    const std::string root = "root";
    const std::string& getHomeSubstitution() const override { return home; }
    const std::string& getRootSubstitution() const override { return root; }
    dice::hfe::io::IStream* open(const std::string& name, dice::hfe::io::FileMode,
                                dice::hfe::io::FileAccess, unsigned int) override
    {
        paths.push_back(name);
        return nullptr;
    }
};
}

int main()
{
    using namespace dice::hfe;
    const char* operations[] = {"+", "add", "-", "sub", "*", "mul", "/", "div"};
    const float expected[] = {9.0f, 9.0f, 5.0f, 5.0f, 14.0f, 14.0f, 3.5f, 3.5f};
    for (int i = 0; i < 8; ++i)
    {
        check(io::console_mathExprF(7.0f, operations[i], 2.0f) == expected[i], operations[i]);
        check(io::console_mathExprI(7, operations[i], 2) == static_cast<int>(expected[i]), operations[i]);
    }
    check(io::console_mathExprI(-7, "div", 2) == -3, "signed division truncates toward zero");
    check(std::isinf(io::console_mathExprF(1.0f, "/", 0.0f)), "float zero divisor remains unguarded");
    check(io::console_mathExprF(7.0f, "ADD", 2.0f) == 0.0f, "scalar names are case sensitive");
    check(io::console_mathExprI(7, "unknown", 0) == 0, "unknown operation does not divide");
    check(io::console_mathExprF(7.0f, "", 2.0f) == 0.0f, "empty operation returns zero");

    const Vec2 a2 = {7, -4}, b2 = {2, 3};
    const Vec3 a3 = {7, -4, 8}, b3 = {2, 3, -1};
    const Vec4 a4 = {7, -4, 8, 5}, b4 = {2, 3, -1, 9};
    const char* vectorOperations[] = {"+", "add", "-", "sub", "*", "mul", "/", "div", "", "ADD"};
    for (int i = 0; i < 10; ++i)
    {
        const Vec2 v2 = io::console_mathExprV2(a2, vectorOperations[i], b2);
        const Vec3 v3 = io::console_mathExprV3(a3, vectorOperations[i], b3);
        const Vec4 v4 = io::console_mathExprV4(a4, vectorOperations[i], b4);
        const Vec4 expectedVector = i < 2 ? Vec4{9, -1, 7, 14} :
            (i < 4 ? Vec4{5, -7, 9, -4} : Vec4{0, 0, 0, 0});
        check(v2.x == expectedVector.x && v2.y == expectedVector.y, "Vec2 operation");
        check(v3.x == expectedVector.x && v3.y == expectedVector.y && v3.z == expectedVector.z,
              "Vec3 operation");
        check(v4.x == expectedVector.x && v4.y == expectedVector.y && v4.z == expectedVector.z &&
              v4.w == expectedVector.w, "Vec4 operation");
    }
    check(a4.x == 7 && b4.w == 9, "vector arguments are copied");

    // ELF 0x08525DA0/0x08525EC0: all 25 names, bare aliases and sentinel handling.
    const char* medals[] = {
+        "MKillingSpree",
        "MTankBuster",
        "MTankGunner",
        "MFighterPilot",
        "MFighterStrafing",
        "MFighterBomber",
        "MMedic",
        "MEngineer",
        "MEagleEye",
        "MMachineGunner",
        "MGrenadier",
        "MBuggyStuntman",
        "MHelicopterPilot",
        "MHelicopterGunner",
        "MPurpleHeart",
        "MBazooka",
        "MButcher",
        "MCommanderWinning",
        "MCommanderSurviving",
        "MCommanderKills",
        "MCommanderAssasin",
        "MMiddleEastWins",
        "MAsiaWins",
        "MEuropeWins",
        "MAirService",
    };
    for (int i = 0; i < 25; ++i)
    {
        std::ostringstream out;
        check(&dice::hfe::operator<<(out, static_cast<world::Medal>(i)) == &out &&
              out.str() == medals[i], "medal formatting");
        for (int bare = 0; bare != 2; ++bare)
        {
            std::istringstream in(std::string(medals[i] + bare) + " tail");
            world::Medal value = static_cast<world::Medal>(-1);
            check(&dice::hfe::operator>>(in, value) == &in && static_cast<int>(value) == i &&
                  !in.fail(), "medal name parsing");
            std::string tail;
            in >> tail;
            check(tail == "tail", "medal extraction consumes one token");
        }
    }
    for (const char* text : {"0", "25", "mkillingSpree", "CommanderAssassin", "NoMedal", "unknown"})
    {
        std::istringstream in(text);
        world::Medal value = static_cast<world::Medal>(0);
        dice::hfe::operator>>(in, value);
        check(static_cast<int>(value) == 25 && !in.fail(), "unknown medal uses sentinel without failbit");
    }
    std::istringstream empty;
    world::Medal value = static_cast<world::Medal>(0);
    dice::hfe::operator>>(empty, value);
    check(empty.fail() && static_cast<int>(value) == 25, "failed medal extraction stores sentinel");
    std::ostringstream unknown;
    unknown << "prefix";
    dice::hfe::operator<<(unknown, static_cast<world::Medal>(25));
    dice::hfe::operator<<(unknown, static_cast<world::Medal>(-1));
    check(unknown.str() == "prefix", "unknown medals emit nothing");

    // ELF 0x08526470/0x085264F0: this is the hfe pair, not world::'s template vocabulary.
    const char* kits[] = {"KTSpecops", "KTSniper", "KTAssault", "KTSupport", "KTEngineer",
                          "KTMedic", "KTAT", "KTNoKit"};
    for (int i = 0; i < 8; ++i)
    {
        const int stored = i == 7 ? 13 : i;
        std::ostringstream out;
        dice::hfe::operator<<(out, static_cast<KitType>(stored));
        check(out.str() == kits[i], "game-logic kit formatting");
        for (const std::string& token : {std::string(kits[i]), std::string(kits[i] + 2),
                                        std::to_string(i)})
        {
            std::istringstream in(token);
            KitType type = static_cast<KitType>(-1);
            dice::hfe::operator>>(in, type);
            check(static_cast<int>(type) == stored && !in.fail(), "game-logic kit aliases");
        }
    }
    for (const char* text : {"8", "13", "specops", "KTExtended1", "unknown", ""})
    {
        std::istringstream in(text);
        KitType type = static_cast<KitType>(0);
        dice::hfe::operator>>(in, type);
        check(static_cast<int>(type) == 13, "unknown or missing kit stores 13");
    }
    std::ostringstream invalidKit;
    dice::hfe::operator<<(invalidKit, static_cast<KitType>(7));
    dice::hfe::operator<<(invalidKit, static_cast<KitType>(-1));
    check(invalidKit.str().empty(), "unnamed kit values emit nothing");

    // ELF 0x084831C0 through the loose-file caller, including the repeated prefix quirk.
    {
        Files files;
        io::FileManager manager;
        manager.setBaseSystem(&files);
        manager.removeAllPaths();
        manager.addPath("search");
        const char* inputs[] = {"file", "@MOD@/file", "pre/@MOD@/file", "@HOME@/file",
                                "@ROOT@/file", "/absolute/@MOD@/file", "@home@/file"};
        const char* outputs[] = {"search/file", "search/file", "pre/pre/search/file",
                                 "home/search/file", "root/search/file",
                                 "/absolute/@MOD@/file", "search/@home@/file"};
        for (int i = 0; i < 7; ++i)
        {
            files.paths.clear();
            const std::string input(inputs[i]);
            manager.openwin32(input, io::FILEMODE_READ, static_cast<io::FileAccess>(0), 0);
            check(files.paths.size() == 1 && files.paths[0] == outputs[i] && input == inputs[i],
                  "path expansion and caller-string isolation");
        }
    }

    std::ostringstream noPlayer;
    world::operator<<(noPlayer, static_cast<const world::IPlayer*>(nullptr));
    check(noPlayer.str() == "NoPlayer", "null player formatting");

    {
        Players players;
        world::PlayerManager* saved = world::playerManager;
        world::playerManager = &players;
        world::IPlayer* player = nullptr;
        std::istringstream in("name tail");
        check(&world::operator>>(in, player) == &in && players.name == "name" &&
              players.lookups == 1 && !player, "player parser forwards one name");
        std::string tail;
        in >> tail;
        check(tail == "tail", "player parser leaves the next token");
        std::istringstream failed;
        world::operator>>(failed, player);
        check(failed.fail() && players.name.empty() && players.lookups == 2 && !player,
              "player lookup still runs after extraction failure");
        world::playerManager = saved;
    }

    // ELF 0x08415FB0/0x08415FF0 and 0x08416030/0x08416070.
    ai::AITemplateCover cover(-2.5f);
    check(cover.m_coverValue == -2.5f && !cover.m_polygon && cover.m_height == 0.0f &&
          !cover.m_initialized && cover.m_transparency == 0.0f && !cover.m_portals &&
          cover.m_pathfindingPlaneCount == 0 && !cover.m_pathfindingPlaneCorners,
          "cover value constructor initializes all fields");
    int deleted = 0;
    OwnedPolygon* polygon = new OwnedPolygon(deleted);
    {
        ai::AITemplateCover owned(3.0f, polygon);
        check(owned.m_polygon == polygon && owned.m_coverValue == 3.0f && !owned.m_initialized &&
              owned.m_height == 0.0f && owned.m_transparency == 0.0f && !owned.m_portals &&
              owned.m_pathfindingPlaneCount == 0 && !owned.m_pathfindingPlaneCorners && deleted == 0,
              "cover takes polygon without initializing it");
    }
    check(deleted == 1, "cover deletes supplied polygon once");
    std::printf("server utilities: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
