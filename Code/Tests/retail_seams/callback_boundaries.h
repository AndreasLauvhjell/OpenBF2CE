// [TEMP] [CHOSEN, not recovered] Typed callback boundaries. Unrequested calls stop.
#pragma once
#include "../../BF2/Game/IGameLogic.h"
#include "../../BF2/Game/Objects/IWeaponObject.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include "../../BF2/Math/Mat4.h"
#include <cstdio>
#include <cstdlib>
namespace retail_seam { [[noreturn]] inline void unexpectedCallback(const char* name) {
    std::fprintf(stderr,"[FRONTIER] retail_seam callback %s reached\n",name); std::fflush(stderr); std::abort();
} }
namespace dice { namespace hfe {
struct CoolingLogicBoundary : IGameLogic {
void addRef() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addRef"); }
int getRef() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getRef"); }
int release() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::release"); }
void* queryInterface(unsigned int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::queryInterface"); }
bool init() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::init"); }
bool load(const std::string& level) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::load"); }
bool unload() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::unload"); }
bool close() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::close"); }
void update(float deltaTime) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::update"); }
void reset() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::reset"); }
void restartDemoPlayback() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::restartDemoPlayback"); }
void runNextLevel() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::runNextLevel"); }
void setNextLevel(int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setNextLevel"); }
void addPreStoredTemplate(unsigned int, unsigned int, unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addPreStoredTemplate"); }
void createPreStoredObjects() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::createPreStoredObjects"); }
unsigned int getStartPreStoredNetID() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getStartPreStoredNetID"); }
unsigned int getEndPreStoredNetID() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getEndPreStoredNetID"); }
void setTeamName(int team, const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTeamName"); }
const std::string& getTeamName(int team) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTeamName"); }
int getTeamFromName(const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTeamFromName"); }
const std::string& getTeamDropVehicle(int team) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTeamDropVehicle"); }
void setNumDropVehiclesForTeam(int team, int n) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setNumDropVehiclesForTeam"); }
int getNumDropVehiclesForTeam(int team) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getNumDropVehiclesForTeam"); }
void setDropVehicleDeviationRadius(int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDropVehicleDeviationRadius"); }
int getDropVehicleDeviationRadius() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDropVehicleDeviationRadius"); }
int getDropVehicleDeviationMinRadius() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDropVehicleDeviationMinRadius"); }
void suicide() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::suicide"); }
bool killPlayer(world::IPlayer*, bool, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::killPlayer"); }
bool reSpawnPlayer(world::IPlayer*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::reSpawnPlayer"); }
bool selectSpawnGroup(world::IPlayer*, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::selectSpawnGroup"); }
bool selectTeam(world::IPlayer*, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::selectTeam"); }
bool selectKitAndUnlockLevel(world::IPlayer*, int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::selectKitAndUnlockLevel"); }
bool isLevelLoadedXP() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isLevelLoadedXP"); }
bool getNoVehiclesMode() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getNoVehiclesMode"); }
void setNoVehiclesMode(bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setNoVehiclesMode"); }
void setTicketState(unsigned int team, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTicketState"); }
int getTicketState(unsigned int team) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTicketState"); }
void setDefaultNumberOfTickets(unsigned int, unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDefaultNumberOfTickets"); }
unsigned int getDefaultNumberOfTickets(unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDefaultNumberOfTickets"); }
void setDefaultNumberOfTicketsEx(unsigned int, unsigned int, unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDefaultNumberOfTicketsEx"); }
unsigned int getDefaultNumberOfTicketsEx(unsigned int, unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDefaultNumberOfTicketsEx"); }
void setDefaultTimeToNextAIWave(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDefaultTimeToNextAIWave"); }
float getDefaultTimeToNextAIWave() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDefaultTimeToNextAIWave"); }
void setTicketLossAtEndPerMin(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTicketLossAtEndPerMin"); }
float getTicketLossAtEndPerMin() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTicketLossAtEndPerMin"); }
void setTicketLossPerMin(unsigned int team, float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTicketLossPerMin"); }
float getTicketLossPerMin(unsigned int team) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTicketLossPerMin"); }
void setMaximumLevelViewDistance(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setMaximumLevelViewDistance"); }
float getMaximumLevelViewDistance() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getMaximumLevelViewDistance"); }
void setExtraUAVVehicleFlightHeight(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setExtraUAVVehicleFlightHeight"); }
float getExtraUAVVehicleFlightHeight() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getExtraUAVVehicleFlightHeight"); }
void setFogStartEndAndBase(const Vec4&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setFogStartEndAndBase"); }
const Vec4& getFogStartEndAndBase() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getFogStartEndAndBase"); }
void setDefaultLevel(const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDefaultLevel"); }
const std::string& getDefaultLevel() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDefaultLevel"); }
void refreshTriggerables() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::refreshTriggerables"); }
void playEffect(Vec3, const world::IObjectTemplate*, Vec3) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::playEffect"); }
bool giveDamage(world::IObject*, float, world::IPlayer*, std::list<WeakPtr<world::IPlayer> >*, world::IObject*, int, world::IObject*, world::IObject*, Vec3, Vec3, int, bool, bool, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::giveDamage"); }
void handleExplosion(Vec3, float, int, float, world::IPlayer*, world::IArmorGLComp*, int, world::IObject*, world::IObject*, float, world::IObject*, world::IObject*, float, bool, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleExplosion"); }
void handlePickup(world::IObject*, world::IPlayer*, world::IObject*, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handlePickup"); }
void handleDrop(world::IObject*, world::IPlayer*, world::IObject*, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleDrop"); }
bool handleCollisionForProjectile(world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int, world::CollisionFaceInfo*, world::CollisionFaceInfo*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleCollisionForProjectile"); }
bool handleCollisionForReplenisher(bool, world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleCollisionForReplenisher"); }
bool handleCollisionForResurrecter(world::IObject*, world::IObject*, float, float, const Vec3&, const Vec3&, const Vec3&, int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleCollisionForResurrecter"); }
void handleCollision(world::IObject*, world::IObject*, const Vec3&, const Vec3&, const Vec3&, int, int, world::CollisionFaceInfo*, world::CollisionFaceInfo*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleCollision"); }
bool heal(world::IObject*, float, world::IPlayer*, int, int, float*, bool, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::heal"); }
bool replenishAmmo(world::IObject*, float, world::IPlayer*, int, int, float*, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::replenishAmmo"); }
void doImpact(int, int, world::MaterialCollisionType, const Vec3&, const Vec3&, const Vec3&, world::IObject*, world::IObject*, world::IProjectileObject*, world::CollisionFaceInfo*, Vec3, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::doImpact"); }
void playCollisionEffect(Vec3, const world::IObjectTemplate*, Vec3, Vec3) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::playCollisionEffect"); }
const std::vector<world::IObject*>& spawnMultipleObjects(const world::IObjectTemplate*, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::spawnMultipleObjects"); }
world::IObject* spawnObject(const std::string&, Vec3, Vec3, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::spawnObject"); }
world::IObject* spawnObject(const world::IObjectTemplate*, Vec3, Vec3, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::spawnObject"); }
void triggerSpecialGameEvent(SpecialGameEventType, void*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::triggerSpecialGameEvent"); }
bool remoteCommand(int, int, int, int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::remoteCommand"); }
void setUseActiveCombatArea(bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setUseActiveCombatArea"); }
bool getUseActiveCombatArea() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getUseActiveCombatArea"); }
void setActiveCombatArea(float, float, float, float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setActiveCombatArea"); }
void getActiveCombatArea(float*, float*, float*, float*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getActiveCombatArea"); }
float getTimeUntilRestartMap() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTimeUntilRestartMap"); }
bool isServer() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isServer"); }
void setKit(int, int, const std::string&, const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setKit"); }
world::IObjectTemplate* getKitTemplate(int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getKitTemplate"); }
std::string getKitTemplateString(int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getKitTemplateString"); }
std::string getSoldierSkin(int, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSoldierSkin"); }
void* getKits() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getKits"); }
void checkPlayerTriggers(world::IPlayer*, world::IObject*, io::PlayerInput, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::checkPlayerTriggers"); }
int getGameStatus() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getGameStatus"); }
BeginRoundState getBeginRoundState() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getBeginRoundState"); }
void setBeginRoundState(BeginRoundState) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setBeginRoundState"); }
unsigned int getNextStateChangeAtTick() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getNextStateChangeAtTick"); }
void setNextStateChangeAtTick(unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setNextStateChangeAtTick"); }
float getTimeToNextStateChange() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTimeToNextStateChange"); }
void addControlPoint(world::IObject*, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addControlPoint"); }
std::map<unsigned int, world::IObject*>* getControlPointMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getControlPointMap"); }
world::IObject* getControlPoint(unsigned int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getControlPoint"); }
void removeControlPoint(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeControlPoint"); }
bool getControlPointsInGroup(std::vector<world::IObject*>&, int group) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getControlPointsInGroup"); }
int getNumberOfControlPointGroups() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getNumberOfControlPointGroups"); }
void addFlag(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addFlag"); }
void* getFlagMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getFlagMap"); }
void removeFlag(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeFlag"); }
void addPco(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addPco"); }
std::map<unsigned int, world::IObject*>* getPcoMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getPcoMap"); }
void removePco(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removePco"); }
void addStrategicObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addStrategicObject"); }
std::map<std::string, world::StrategicObjectHolder*>* getStrategicObjectMap() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getStrategicObjectMap"); }
void removeStrategicObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeStrategicObject"); }
void addTargetObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addTargetObject"); }
void* getTargetObjectMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTargetObjectMap"); }
void removeTargetObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeTargetObject"); }
world::IObject* getTargetObject(unsigned int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTargetObject"); }
world::IObject* findBestTargetObject(const Vec3&, const Vec3&, world::TargetType, float, float, world::IObject*, world::IObject*, float, const world::IObject*, bool, bool, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::findBestTargetObject"); }
void addRemoteControlledObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addRemoteControlledObject"); }
void* getRemoteControlledObjectMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getRemoteControlledObjectMap"); }
void removeRemoteControlledObject(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeRemoteControlledObject"); }
world::IObject* getRemoteControlledObject(unsigned int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getRemoteControlledObject"); }
void addProjectile(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addProjectile"); }
void* getProjectileMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getProjectileMap"); }
void removeProjectile(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeProjectile"); }
void addObjectSpawner(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addObjectSpawner"); }
void* getObjectSpawnerMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getObjectSpawnerMap"); }
void removeObjectSpawner(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeObjectSpawner"); }
world::IObject* getObjectSpawner(unsigned int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getObjectSpawner"); }
void addSupplyDepot(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::addSupplyDepot"); }
void* getSupplyDepotMap() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSupplyDepotMap"); }
void removeSupplyDepot(world::IObject*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::removeSupplyDepot"); }
void setTeamLanguage(int, const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTeamLanguage"); }
const std::string& getTeamLanguage(int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTeamLanguage"); }
void setTeamFlag(int, const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTeamFlag"); }
const std::string& getTeamFlag(int) const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTeamFlag"); }
void toggleLocalFreeCamera() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::toggleLocalFreeCamera"); }
Vec3 getBeforeSpawnCameraPosition() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getBeforeSpawnCameraPosition"); }
Vec3 getBeforeSpawnCameraDirection() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getBeforeSpawnCameraDirection"); }
void resetPlayerFreeCameraPosition(world::IPlayer*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::resetPlayerFreeCameraPosition"); }
bool isLevelLoaded() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isLevelLoaded"); }
bool isPrecaching() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isPrecaching"); }
bool getEnableVoHelp() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getEnableVoHelp"); }
void stopPlayingVoMessages() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::stopPlayingVoMessages"); }
void setSupplyDropHeight(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setSupplyDropHeight"); }
float getSupplyDropHeight() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSupplyDropHeight"); }
void setVehicleDropHeight(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setVehicleDropHeight"); }
float getVehicleDropHeight() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getVehicleDropHeight"); }
void setSupplyDropNumSecsToLive(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setSupplyDropNumSecsToLive"); }
float getSupplyDropNumSecsToLive() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSupplyDropNumSecsToLive"); }
void setFeslEnvironment(int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setFeslEnvironment"); }
int getFeslEnvironment() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getFeslEnvironment"); }
void storeVoipServerInfo(bool, unsigned long, unsigned short, unsigned short, int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::storeVoipServerInfo"); }
void getVoipServerInfo(bool&, unsigned int&, unsigned short&, unsigned short&, int&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getVoipServerInfo"); }
void startupVoipClient() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::startupVoipClient"); }
bool isVoipClientRunning() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isVoipClientRunning"); }
bool getAirMouseInverted() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getAirMouseInverted"); }
void setAirMouseSensitivity(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setAirMouseSensitivity"); }
float getAirMouseSensitivity() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getAirMouseSensitivity"); }
bool becomeSquadLeader(bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::becomeSquadLeader"); }
TicketHistory& getTicketHistory() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getTicketHistory"); }
void setTicketHistory(const TicketHistory&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTicketHistory"); }
void setHitIndicationThreshold(float) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setHitIndicationThreshold"); }
float getHitIndicationThreshold() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getHitIndicationThreshold"); }
float getUAVActiveTime() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getUAVActiveTime"); }
float getSatelliteScanActiveTime() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSatelliteScanActiveTime"); }
float getUAVReloadTime() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getUAVReloadTime"); }
float getUAVRadius() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getUAVRadius"); }
float getSatelliteScanReloadTime() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSatelliteScanReloadTime"); }
float getSatelliteScanVisibleTime() const override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getSatelliteScanVisibleTime"); }
world::IObject* getGroundDecalObject() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getGroundDecalObject"); }
void noVehiclesOmit(std::string) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::noVehiclesOmit"); }
bool isOmitted(std::string) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::isOmitted"); }
void AddInvalidDropVehicleObject(std::string, bool) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::AddInvalidDropVehicleObject"); }
std::list<std::pair<std::string, bool> >* GetInvalidVehicleDropObjectList() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::GetInvalidVehicleDropObjectList"); }
void setDebugMissiles(int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDebugMissiles"); }
int getDebugMissiles() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDebugMissiles"); }
void setDebugReplenish(int) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setDebugReplenish"); }
int getDebugReplenish() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::getDebugReplenish"); }
void setTeamDropVehicle(int, const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setTeamDropVehicle"); }
void ClearDropVehicles() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::ClearDropVehicles"); }
void handleEvent(EventCategory, unsigned int, EventNode*, void*) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::handleEvent"); }
void killAllPlayers() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::killAllPlayers"); }
bool preCacheSpawnedTemplates() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::preCacheSpawnedTemplates"); }
void clearConsole() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::clearConsole"); }
bool loadUpdateComponents() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::loadUpdateComponents"); }
bool loadInitFile(const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::loadInitFile"); }
bool loadAllConFiles(const std::string&) override { retail_seam::unexpectedCallback("CoolingLogicBoundary::loadAllConFiles"); }
void loadVoiceMessages() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::loadVoiceMessages"); }
bool setCreatedOnLoadFlag() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::setCreatedOnLoadFlag"); }
void createSunTemplate() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::createSunTemplate"); }
void resetAllPlayers() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::resetAllPlayers"); }
void resetAllObjects() override { retail_seam::unexpectedCallback("CoolingLogicBoundary::resetAllObjects"); }
};
}}
namespace dice { namespace hfe { namespace world {
struct AmmoLinkBoundary : IWeaponObject {
void addRef() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::addRef"); }
int getRef() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getRef"); }
int release() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::release"); }
void* queryInterface(unsigned int) const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::queryInterface"); }
float getTimeToNotAllowChange() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getTimeToNotAllowChange"); }
FireRate getFireRate() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getFireRate"); }
int getFireAtTick() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getFireAtTick"); }
bool isFiring() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isFiring"); }
bool isReadyToUseFire() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isReadyToUseFire"); }
float getHeat() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getHeat"); }
void setHeat(float) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setHeat"); }
bool getHasHeat() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getHasHeat"); }
bool getUsesHeat() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getUsesHeat"); }
bool getShowHudIcon() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getShowHudIcon"); }
io::PlayerInputMap getFireInput() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getFireInput"); }
io::PlayerInputMap getAltFireInput() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAltFireInput"); }
bool launchesProjectile(int) const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::launchesProjectile"); }
void* getAbilityObjectList() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAbilityObjectList"); }
bool getAbilityWorking() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAbilityWorking"); }
float getAbility() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAbility"); }
void setAmmoInMag(unsigned int, int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setAmmoInMag"); }
void setFireRate(FireRate) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setFireRate"); }
void setZoom(int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setZoom"); }
void setWeaponState(unsigned int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setWeaponState"); }
void setStateSync(const WeaponState&) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setStateSync"); }
IPlayer* getPlayer() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getPlayer"); }
void setPlayer(IPlayer*) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setPlayer"); }
const Mat4& getProjectileOrigin() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getProjectileOrigin"); }
void detonateProjectiles() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::detonateProjectiles"); }
bool canBeRefilled() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::canBeRefilled"); }
bool shouldReload() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::shouldReload"); }
unsigned int reloadAmmo(unsigned int, bool) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::reloadAmmo"); }
float reloadAmmoPercent(float, bool) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::reloadAmmoPercent"); }
int getTotalAmmo() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getTotalAmmo"); }
bool isReadyToUse() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isReadyToUse"); }
float getReloadTimeLeftInPercent() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getReloadTimeLeftInPercent"); }
float getTotalReloadTimeLeftInPercent() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getTotalReloadTimeLeftInPercent"); }
int getAmmoInMag(unsigned int) const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAmmoInMag"); }
int getMaxNrOfMags() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMaxNrOfMags"); }
void setCurrentNrOfMags(int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setCurrentNrOfMags"); }
int getCurrentNrOfMags() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getCurrentNrOfMags"); }
int getAmmoType() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAmmoType"); }
int getMagSize() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMagSize"); }
int getMag0Size() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMag0Size"); }
float getReloadTime() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getReloadTime"); }
bool isReloading() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isReloading"); }
bool getAutoReload() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getAutoReload"); }
bool needsReload() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::needsReload"); }
void updateDeviation(io::PlayerInput, bool) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::updateDeviation"); }
float getDeviation() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getDeviation"); }
float getMinDeviation() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMinDeviation"); }
float getMaxDeviation() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMaxDeviation"); }
void setAIDeviation(float) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setAIDeviation"); }
Vec3 deviatePosition(Vec3&, int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::deviatePosition"); }
void setProjectileDeviationFixed(Vec3&, int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setProjectileDeviationFixed"); }
bool getHasRecoilForce() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getHasRecoilForce"); }
const RandomDistribution& getRecoilForceLeftRight() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getRecoilForceLeftRight"); }
const RandomDistribution& getRecoilForceUp() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getRecoilForceUp"); }
bool getGoBackOnRecoil() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getGoBackOnRecoil"); }
float getDevMod() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getDevMod"); }
float getRecoilForceModifier() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getRecoilForceModifier"); }
const std::vector<float>& getRecoilVector() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getRecoilVector"); }
float getPitchRecoil() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getPitchRecoil"); }
float getYawRecoil() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getYawRecoil"); }
int getPrevCameraId() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getPrevCameraId"); }
int getChangeCameraId() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getChangeCameraId"); }
int getZoom() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getZoom"); }
float getMouseSpeedMod() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMouseSpeedMod"); }
float getZoomFactor(unsigned int) const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getZoomFactor"); }
bool getNoisy() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getNoisy"); }
void setFlags(unsigned int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setFlags"); }
int getFlags() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getFlags"); }
IObject* getTargetObject() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getTargetObject"); }
bool hasTargetLock() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::hasTargetLock"); }
int getLastFiredProjectileId() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getLastFiredProjectileId"); }
void setTargetDirection(Vec3, Vec3) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setTargetDirection"); }
int getTargetSystemType() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getTargetSystemType"); }
float getMaxTargetDistance() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMaxTargetDistance"); }
float getMaxTargetAngle() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getMaxTargetAngle"); }
bool isAnimationReadyToUse() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isAnimationReadyToUse"); }
bool getUseScope() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getUseScope"); }
void projectileWasReset(IObject*) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::projectileWasReset"); }
void addProjectileReference(IObject*) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::addProjectileReference"); }
bool isSelectable() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isSelectable"); }
bool isUnselectable() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isUnselectable"); }
bool getWorksInWater() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getWorksInWater"); }
int getItemIndex() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getItemIndex"); }
IObject* getProjectile() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getProjectile"); }
void* getActiveWeaponGeometry() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getActiveWeaponGeometry"); }
int getWeaponState() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getWeaponState"); }
bool hasMissileConnection() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::hasMissileConnection"); }
bool isWaitingForMissileConfirm() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::isWaitingForMissileConfirm"); }
bool ownsProjectile(IObject*) const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::ownsProjectile"); }
void releaseProjectile(IObject*) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::releaseProjectile"); }
int getNetworkSafeItemIndex() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getNetworkSafeItemIndex"); }
void setNetworkSafeItemIndex(int) override { retail_seam::unexpectedCallback("AmmoLinkBoundary::setNetworkSafeItemIndex"); }
void enableWeapon() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::enableWeapon"); }
void disableWeapon() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::disableWeapon"); }
bool getDisableOnFire() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getDisableOnFire"); }
float getVelocity() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getVelocity"); }
IObjectTemplate* getProjectileTemplate() const override { retail_seam::unexpectedCallback("AmmoLinkBoundary::getProjectileTemplate"); }
void addNetworkableParts() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::addNetworkableParts"); }
void removeNetworkableParts() override { retail_seam::unexpectedCallback("AmmoLinkBoundary::removeNetworkableParts"); }
};
}}}
