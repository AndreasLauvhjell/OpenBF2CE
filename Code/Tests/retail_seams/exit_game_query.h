// [TEMP] [CHOSEN, not recovered] Only the game interface query is callable.
#pragma once
#include "../../BF2/Game/IGame.h"
#include "../../BF2/Game/MapInfo.h"
#include "../../BF2/Core/Ids.h"
#include <cstdio>
#include <cstdlib>
namespace retail_seam {
using namespace dice::hfe;
struct ExitGameQuery : IGame {
    bool server=true;
    [[noreturn]] static void unexpected() { std::fputs("[FRONTIER] exit game observer unexpected call\n",stderr); std::fflush(stderr); std::abort(); }
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned int iid) const override
    {
        if (iid!=IID_IGameServer) unexpected();
        return server ? const_cast<ExitGameQuery*>(this) : nullptr;
    }
    ~ExitGameQuery() override = default;
    bool init() override { unexpected(); }
    void shutdown() override { unexpected(); }
    bool load() override { unexpected(); }
    bool loadPath(const std::string&) override { unexpected(); }
    bool unload() override { unexpected(); }
    StatsMonitor* getStatsMonitor() const override { unexpected(); }
    bool update(int steps, float dt) override { unexpected(); }
    bool say(const std::string&) override { unexpected(); }
    TargetChannel getCurrentChannel() override { unexpected(); }
    void setCurrentChannel(TargetChannel) override { unexpected(); }
    int getCurrentFlags() override { unexpected(); }
    void setCurrentFlags(int) override { unexpected(); }
    ChannelMessageType getCurrentType() override { unexpected(); }
    void setCurrentType(ChannelMessageType) override { unexpected(); }
    MapInfo getMapInfo() const override { unexpected(); }
    bool radioMessage(TargetChannel, const std::string&, world::IPlayer*, unsigned int, bool, bool) override { unexpected(); }
    bool radioMessageFromPlayer(TargetChannel, const std::string&, unsigned int, unsigned int, bool, bool) override { unexpected(); }
    bool localRadioMessage(TargetChannel, const std::string&) override { unexpected(); }
    bool gameInfoMessage(TargetChannel, const std::string&, unsigned int, unsigned int, bool) override { unexpected(); }
    bool localGameInfoMessage(TargetChannel, const std::string&) override { unexpected(); }
    void addPlayerInput(const io::PlayerInput&) override { unexpected(); }
    int getCurrentInputIndex() override { unexpected(); }
    void confirmGhost(int, unsigned int) override { unexpected(); }
    void confirmReset(int) override { unexpected(); }
    world::IObject* createObjectOnAllClients(const world::IObjectTemplate*, Math::Vec3, Math::Vec3, bool, int, int) override { unexpected(); }
    world::IObject* getObjectFromNetworkableId(const unsigned short&) const override { unexpected(); }
    void createAndDestroyObject(const world::IObjectTemplate*) override { unexpected(); }
    void sendGameEventToAllPlaying(GameEvent*) override { unexpected(); }
    void sendGameEventIfPlaying(unsigned int, GameEvent*) override { unexpected(); }
    void sendGameEventToAll(GameEvent*) override { unexpected(); }
    void sendGameEvent(unsigned int, GameEvent*) override { unexpected(); }
    void sendGameEventToAllConnected(GameEvent*) override { unexpected(); }
    void sendGameEventIfConnected(unsigned int, GameEvent*) override { unexpected(); }
    void sendMissileMessageToOccupyingPlayers(world::IObject*, world::MissileLockMessage) override { unexpected(); }
    bool destroyObject(world::IObject*) override { unexpected(); }
    bool enterVehicle(world::IPlayer*, world::IObject*, bool) override { unexpected(); }
    bool exitVehicle(world::IPlayer*, bool, bool) override { unexpected(); }
    std::string listPlayers() const override { unexpected(); }
    void joinSquad(int) override { unexpected(); }
    void leaveSquad(int) override { unexpected(); }
    std::string listSquadMembers(int, int) override { unexpected(); }
    std::string listSquads(int) override { unexpected(); }
    void changeSquadName(const std::string&, bool) override { unexpected(); }
    void makeMeCommander() override { unexpected(); }
    void popNextCommanderApplicant(int) override { unexpected(); }
    std::string getSpottedMessage(unsigned short) override { unexpected(); }
    void sendSpottedMessage(world::IPlayer*, unsigned short, Vec2, world::VehicleType) override { unexpected(); }
    void callForSpecialist(world::IPlayer*, HudNodeTypes) override { unexpected(); }
    void recordDemo(DemoRecorder*) override { unexpected(); }
    void stopRecording() override { unexpected(); }
    bool isPlayingDemo() override { unexpected(); }
    void setSimulationRate(int) override { unexpected(); }
    int getSimulationRate() override { unexpected(); }
    void debugShowActiveGhosts(int) override { unexpected(); }
    const std::string& getCurrentMapName() const override { unexpected(); }
    const std::string& getCurrentMapGameMode() const override { unexpected(); }
    const std::string& getCurrentMapLevelPath() const override { unexpected(); }
    int getCurrentMapMaxPlayers() const override { unexpected(); }
    int getCurrentMapSize() const override { unexpected(); }
    void setCurrentMapSize(unsigned int) override { unexpected(); }
    const io::BasicNetworkStats* getNetworkStats() const override { unexpected(); }
    void sendUDPPacket(const char*, unsigned short, void*, int) override { unexpected(); }
    void addTextToChatWindow(const char*) override { unexpected(); }
    void failedExitVehicle(int) override { unexpected(); }
    bool isPunkBusterEnabled() const override { unexpected(); }
    bool getAbortLoadLevel() const override { unexpected(); }
};
}
