// [TEMP] [CHOSEN, not recovered] Typed isServer observer; unused calls abort.
#include "../BF2/Game/IGameLogic.h"
#include "../BF2/IO/Input/PlayerInput.h"
#include <cstdlib>
namespace dice { namespace hfe {
struct ServerFlagObserver : dice::hfe::IGameLogic {
    bool server = true;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    bool init() override { std::abort(); }
    bool load(const std::string& level) override { std::abort(); }
    bool unload() override { std::abort(); }
    bool close() override { std::abort(); }
    void update(float deltaTime) override { std::abort(); }
    void reset() override { std::abort(); }
    void restartDemoPlayback() override { std::abort(); }
    void runNextLevel() override { std::abort(); }
    void setNextLevel(int) override { std::abort(); }
    void addPreStoredTemplate(unsigned int, unsigned int, unsigned int) override { std::abort(); }
    void createPreStoredObjects() override { std::abort(); }
    unsigned int getStartPreStoredNetID() const override { std::abort(); }
    unsigned int getEndPreStoredNetID() const override { std::abort(); }
    void setTeamName(int team, const std::string&) override { std::abort(); }
    const std::string& getTeamName(int team) override { std::abort(); }
    int getTeamFromName(const std::string&) override { std::abort(); }
    const std::string& getTeamDropVehicle(int team) const override { std::abort(); }
    void setNumDropVehiclesForTeam(int team, int n) override { std::abort(); }
    int getNumDropVehiclesForTeam(int team) override { std::abort(); }
    void setDropVehicleDeviationRadius(int, int) override { std::abort(); }
    int getDropVehicleDeviationRadius() override { std::abort(); }
    int getDropVehicleDeviationMinRadius() override { std::abort(); }
    void suicide() override { std::abort(); }
    bool killPlayer(world::IPlayer*, bool, bool) override { std::abort(); }
    bool reSpawnPlayer(world::IPlayer*) override { std::abort(); }
    bool selectSpawnGroup(world::IPlayer*, int) override { std::abort(); }
    bool selectTeam(world::IPlayer*, int) override { std::abort(); }
    bool selectKitAndUnlockLevel(world::IPlayer*, int, int) override { std::abort(); }
    bool isLevelLoadedXP() override { std::abort(); }
    bool getNoVehiclesMode() override { std::abort(); }
    void setNoVehiclesMode(bool) override { std::abort(); }
    void setTicketState(unsigned int team, int) override { std::abort(); }
    int getTicketState(unsigned int team) override { std::abort(); }
    void setDefaultNumberOfTickets(unsigned int, unsigned int) override { std::abort(); }
    unsigned int getDefaultNumberOfTickets(unsigned int) override { std::abort(); }
    void setDefaultNumberOfTicketsEx(unsigned int, unsigned int, unsigned int) override { std::abort(); }
    unsigned int getDefaultNumberOfTicketsEx(unsigned int, unsigned int) override { std::abort(); }
    void setDefaultTimeToNextAIWave(float) override { std::abort(); }
    float getDefaultTimeToNextAIWave() override { std::abort(); }
    void setTicketLossAtEndPerMin(float) override { std::abort(); }
    float getTicketLossAtEndPerMin() override { std::abort(); }
    void setTicketLossPerMin(unsigned int team, float) override { std::abort(); }
    float getTicketLossPerMin(unsigned int team) override { std::abort(); }
    void setMaximumLevelViewDistance(float) override { std::abort(); }
    float getMaximumLevelViewDistance() const override { std::abort(); }
    void setExtraUAVVehicleFlightHeight(float) override { std::abort(); }
    float getExtraUAVVehicleFlightHeight() const override { std::abort(); }
    void setFogStartEndAndBase(const Vec4&) override { std::abort(); }
    const Vec4& getFogStartEndAndBase() const override { std::abort(); }
    void setDefaultLevel(const std::string&) override { std::abort(); }
    const std::string& getDefaultLevel() const override { std::abort(); }
    void refreshTriggerables() override { std::abort(); }
    void playEffect(Vec3, const world::IObjectTemplate*, Vec3) override { std::abort(); }
    bool giveDamage(world::IObject*, float, world::IPlayer*, std::list<WeakPtr<world::IPlayer> >*, world::IObject*, int, world::IObject*, world::IObject*, Vec3, Vec3, int, bool, bool, bool) override { std::abort(); }
    void handleExplosion(Vec3, float, int, float, world::IPlayer*, world::IArmorGLComp*, int, world::IObject*, world::IObject*, float, world::IObject*, world::IObject*, float, bool, bool) override { std::abort(); }
    void handlePickup(world::IObject*, world::IPlayer*, world::IObject*, bool) override { std::abort(); }
    void handleDrop(world::IObject*, world::IPlayer*, world::IObject*, bool) override { std::abort(); }
    bool handleCollisionForProjectile(world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int, world::CollisionFaceInfo*, world::CollisionFaceInfo*) override { std::abort(); }
    bool handleCollisionForReplenisher(bool, world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int) override { std::abort(); }
    bool handleCollisionForResurrecter(world::IObject*, world::IObject*, float, float, const Vec3&, const Vec3&, const Vec3&, int, int) override { std::abort(); }
    void handleCollision(world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int, world::CollisionFaceInfo*, world::CollisionFaceInfo*) override { std::abort(); }
    bool heal(world::IObject*, float, world::IPlayer*, int, int, float*, bool, bool) override { std::abort(); }
    bool replenishAmmo(world::IObject*, float, world::IPlayer*, int, int, float*, bool) override { std::abort(); }
    void doImpact(int, int, world::MaterialCollisionType, const Vec3&, const Vec3&, const Vec3&, world::IObject*, world::IObject*, world::IProjectileObject*, world::CollisionFaceInfo*, Vec3, bool) override { std::abort(); }
    void playCollisionEffect(Vec3, const world::IObjectTemplate*, Vec3, Vec3) override { std::abort(); }
    const std::vector<world::IObject*>& spawnMultipleObjects(const world::IObjectTemplate*, int) override { std::abort(); }
    world::IObject* spawnObject(const std::string&, Vec3, Vec3, int) override { std::abort(); }
    world::IObject* spawnObject(const world::IObjectTemplate*, Vec3, Vec3, int) override { std::abort(); }
    void triggerSpecialGameEvent(SpecialGameEventType, void*) override { std::abort(); }
    bool remoteCommand(int, int, int, int, int) override { std::abort(); }
    void setUseActiveCombatArea(bool) override { std::abort(); }
    bool getUseActiveCombatArea() override { std::abort(); }
    void setActiveCombatArea(float, float, float, float) override { std::abort(); }
    void getActiveCombatArea(float*, float*, float*, float*) override { std::abort(); }
    float getTimeUntilRestartMap() override { std::abort(); }
    bool isServer() const override { return server; }
    void setKit(int, int, const std::string&, const std::string&) override { std::abort(); }
    world::IObjectTemplate* getKitTemplate(int, int) override { std::abort(); }
    std::string getKitTemplateString(int, int) override { std::abort(); }
    std::string getSoldierSkin(int, int) override { std::abort(); }
    void* getKits() const override { std::abort(); }
    void checkPlayerTriggers(world::IPlayer*, world::IObject*, io::PlayerInput, bool) override { std::abort(); }
    int getGameStatus() override { std::abort(); }
    BeginRoundState getBeginRoundState() override { std::abort(); }
    void setBeginRoundState(BeginRoundState) override { std::abort(); }
    unsigned int getNextStateChangeAtTick() override { std::abort(); }
    void setNextStateChangeAtTick(unsigned int) override { std::abort(); }
    float getTimeToNextStateChange() override { std::abort(); }
    void addControlPoint(world::IObject*, int) override { std::abort(); }
    std::map<unsigned int, world::IObject*>* getControlPointMap() const override { std::abort(); }
    world::IObject* getControlPoint(unsigned int) override { std::abort(); }
    void removeControlPoint(world::IObject*) override { std::abort(); }
    bool getControlPointsInGroup(std::vector<world::IObject*>&, int group) override { std::abort(); }
    int getNumberOfControlPointGroups() override { std::abort(); }
    void addFlag(world::IObject*) override { std::abort(); }
    void* getFlagMap() const override { std::abort(); }
    void removeFlag(world::IObject*) override { std::abort(); }
    void addPco(world::IObject*) override { std::abort(); }
    std::map<unsigned int, world::IObject*>* getPcoMap() const override { std::abort(); }
    void removePco(world::IObject*) override { std::abort(); }
    void addStrategicObject(world::IObject*) override { std::abort(); }
    std::map<std::string, world::StrategicObjectHolder*>* getStrategicObjectMap() override { std::abort(); }
    void removeStrategicObject(world::IObject*) override { std::abort(); }
    void addTargetObject(world::IObject*) override { std::abort(); }
    void* getTargetObjectMap() const override { std::abort(); }
    void removeTargetObject(world::IObject*) override { std::abort(); }
    world::IObject* getTargetObject(unsigned int) const override { std::abort(); }
    world::IObject* findBestTargetObject(const Vec3&, const Vec3&, world::TargetType, float, float, world::IObject*, world::IObject*, float, const world::IObject*, bool, bool, bool) override { std::abort(); }
    void addRemoteControlledObject(world::IObject*) override { std::abort(); }
    void* getRemoteControlledObjectMap() const override { std::abort(); }
    void removeRemoteControlledObject(world::IObject*) override { std::abort(); }
    world::IObject* getRemoteControlledObject(unsigned int) const override { std::abort(); }
    void addProjectile(world::IObject*) override { std::abort(); }
    void* getProjectileMap() const override { std::abort(); }
    void removeProjectile(world::IObject*) override { std::abort(); }
    void addObjectSpawner(world::IObject*) override { std::abort(); }
    void* getObjectSpawnerMap() const override { std::abort(); }
    void removeObjectSpawner(world::IObject*) override { std::abort(); }
    world::IObject* getObjectSpawner(unsigned int) const override { std::abort(); }
    void addSupplyDepot(world::IObject*) override { std::abort(); }
    void* getSupplyDepotMap() const override { std::abort(); }
    void removeSupplyDepot(world::IObject*) override { std::abort(); }
    void setTeamLanguage(int, const std::string&) override { std::abort(); }
    const std::string& getTeamLanguage(int) const override { std::abort(); }
    void setTeamFlag(int, const std::string&) override { std::abort(); }
    const std::string& getTeamFlag(int) const override { std::abort(); }
    void toggleLocalFreeCamera() override { std::abort(); }
    Vec3 getBeforeSpawnCameraPosition() const override { std::abort(); }
    Vec3 getBeforeSpawnCameraDirection() const override { std::abort(); }
    void resetPlayerFreeCameraPosition(world::IPlayer*) override { std::abort(); }
    bool isLevelLoaded() const override { std::abort(); }
    bool isPrecaching() const override { std::abort(); }
    bool getEnableVoHelp() override { std::abort(); }
    void stopPlayingVoMessages() override { std::abort(); }
    void setSupplyDropHeight(float) override { std::abort(); }
    float getSupplyDropHeight() override { std::abort(); }
    void setVehicleDropHeight(float) override { std::abort(); }
    float getVehicleDropHeight() override { std::abort(); }
    void setSupplyDropNumSecsToLive(float) override { std::abort(); }
    float getSupplyDropNumSecsToLive() override { std::abort(); }
    void setFeslEnvironment(int) override { std::abort(); }
    int getFeslEnvironment() override { std::abort(); }
    void storeVoipServerInfo(bool, unsigned long, unsigned short, unsigned short, int) override { std::abort(); }
    void getVoipServerInfo(bool&, unsigned int&, unsigned short&, unsigned short&, int&) override { std::abort(); }
    void startupVoipClient() override { std::abort(); }
    bool isVoipClientRunning() override { std::abort(); }
    bool getAirMouseInverted() override { std::abort(); }
    void setAirMouseSensitivity(float) override { std::abort(); }
    float getAirMouseSensitivity() override { std::abort(); }
    bool becomeSquadLeader(bool) override { std::abort(); }
    TicketHistory& getTicketHistory() override { std::abort(); }
    void setTicketHistory(const TicketHistory&) override { std::abort(); }
    void setHitIndicationThreshold(float) override { std::abort(); }
    float getHitIndicationThreshold() override { std::abort(); }
    float getUAVActiveTime() const override { std::abort(); }
    float getSatelliteScanActiveTime() const override { std::abort(); }
    float getUAVReloadTime() const override { std::abort(); }
    float getUAVRadius() const override { std::abort(); }
    float getSatelliteScanReloadTime() const override { std::abort(); }
    float getSatelliteScanVisibleTime() const override { std::abort(); }
    world::IObject* getGroundDecalObject() override { std::abort(); }
    void noVehiclesOmit(std::string) override { std::abort(); }
    bool isOmitted(std::string) override { std::abort(); }
    void AddInvalidDropVehicleObject(std::string, bool) override { std::abort(); }
    std::list<std::pair<std::string, bool> >* GetInvalidVehicleDropObjectList() override { std::abort(); }
    void setDebugMissiles(int) override { std::abort(); }
    int getDebugMissiles() override { std::abort(); }
    void setDebugReplenish(int) override { std::abort(); }
    int getDebugReplenish() override { std::abort(); }
    void setTeamDropVehicle(int, const std::string&) override { std::abort(); }
    void ClearDropVehicles() override { std::abort(); }
    void handleEvent(EventCategory, unsigned int, EventNode*, void*) override { std::abort(); }
    void killAllPlayers() override { std::abort(); }
    bool preCacheSpawnedTemplates() override { std::abort(); }
    void clearConsole() override { std::abort(); }
    bool loadUpdateComponents() override { std::abort(); }
    bool loadInitFile(const std::string&) override { std::abort(); }
    bool loadAllConFiles(const std::string&) override { std::abort(); }
    void loadVoiceMessages() override { std::abort(); }
    bool setCreatedOnLoadFlag() override { std::abort(); }
    void createSunTemplate() override { std::abort(); }
    void resetAllPlayers() override { std::abort(); }
    void resetAllObjects() override { std::abort(); }
};
} }
