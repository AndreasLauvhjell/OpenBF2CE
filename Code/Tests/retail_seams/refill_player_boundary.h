// [TEMP] [CHOSEN, not recovered] Only the ammo-stamp override is callable in the derived fixture.
#pragma once
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/IPlayer.h"
namespace dice { namespace hfe { namespace world {
struct RefillPlayerBoundary : IPlayer {
void addRef() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::addRef"); }
int getRef() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getRef"); }
int release() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::release"); }
void* queryInterface(unsigned int) const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::queryInterface"); }
unsigned int getClassID() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getClassID"); }
WeakPtr<IPlayer> getWeakPtr() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getWeakPtr"); }
void setName(const std::string& name) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setName"); }
const std::string& getName() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getName"); }
void setFlags(const Flag32Bits<IPlayer>& flags) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFlags"); }
bool testFlags(const Flag32Bits<IPlayer>& flags) const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::testFlags"); }
void handleUpdate(float dt, unsigned int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::handleUpdate"); }
void handleFrameUpdate(float dt) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::handleFrameUpdate"); }
UpdateFreqencyType getUpdateFrequencyType() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getUpdateFrequencyType"); }
void setUpdateFrequencyType(UpdateFreqencyType type) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setUpdateFrequencyType"); }
void handleInput(io::PlayerInput& input, float dt, unsigned int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::handleInput"); }
void getAutoInput(io::PlayerInput& out, bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getAutoInput"); }
IObject* getVehicle() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getVehicle"); }
bool setVehicle(IObject* vehicle, int seat) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setVehicle"); }
int getInputId() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getInputId"); }
int getId() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getId"); }
void setIsRemote(bool remote) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsRemote"); }
bool getIsRemote() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsRemote"); }
void setIsAIPlayer(bool ai) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsAIPlayer"); }
bool getIsAIPlayer() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsAIPlayer"); }
void setIsAlive(bool alive) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsAlive"); }
bool getIsAlive() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsAlive"); }
void setSuicide(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSuicide"); }
bool getSuicide() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSuicide"); }
bool getIsConnected() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsConnected"); }
void setIsConnected(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsConnected"); }
float getCrossHairFadeValue() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCrossHairFadeValue"); }
void setViewDistance(float) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setViewDistance"); }
float getViewDistance() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getViewDistance"); }
void setFov(float fov, float time) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFov"); }
float getFov() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFov"); }
float getEndFov() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getEndFov"); }
ActionBuffer* getActionBuffer() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getActionBuffer"); }
void* getAIPlayerInput() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getAIPlayerInput"); }
void setDefaultVehicle(IObject*) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setDefaultVehicle"); }
IObject* getDefaultVehicle() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getDefaultVehicle"); }
IObject* getFreeCamera() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFreeCamera"); }
void setFreeCameraEnabled(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFreeCameraEnabled"); }
bool getFreeCameraEnabled() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFreeCameraEnabled"); }
void toggleFreeCameraEnabled() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::toggleFreeCameraEnabled"); }
void setOverheadCameraEnabled(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setOverheadCameraEnabled"); }
bool getOverheadCameraEnabled() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getOverheadCameraEnabled"); }
void setOverheadCameraTopDownView(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setOverheadCameraTopDownView"); }
bool getOverheadCameraTopDownView() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getOverheadCameraTopDownView"); }
void setCommanderCamOverhead(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setCommanderCamOverhead"); }
bool getCommanderCamOverhead() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCommanderCamOverhead"); }
int getTickCount() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTickCount"); }
void addTick() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::addTick"); }
void subTick() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::subTick"); }
void resetTickCounter() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::resetTickCounter"); }
float getTimeOutSideWorld() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTimeOutSideWorld"); }
void setTeam(int team, bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setTeam"); }
int getTeam() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTeam"); }
unsigned int getSpawnAtTick() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSpawnAtTick"); }
void setSpawnAtTick(unsigned int tick) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSpawnAtTick"); }
float getTimeToSpawn() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTimeToSpawn"); }
float getManDownTimeLeft() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getManDownTimeLeft"); }
void setIsManDown(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsManDown"); }
bool getIsManDown() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsManDown"); }
unsigned int getManDownAtTick() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getManDownAtTick"); }
void setSquadId(unsigned int id) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSquadId"); }
int getSquadId() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSquadId"); }
void setIsCommander(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsCommander"); }
bool getIsCommander() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsCommander"); }
void setUAVIsReady(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setUAVIsReady"); }
bool getUAVIsReady() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getUAVIsReady"); }
void setSatelliteIsReady(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSatelliteIsReady"); }
bool getSatelliteIsReady() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSatelliteIsReady"); }
void setLastTimeCommander(double t) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setLastTimeCommander"); }
double getLastTimeCommander() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getLastTimeCommander"); }
void setCommanderReapplyWaitTime(double t) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setCommanderReapplyWaitTime"); }
double getCommanderReapplyWaitTime() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCommanderReapplyWaitTime"); }
void setIsSquadLeader(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsSquadLeader"); }
bool getIsSquadLeader() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsSquadLeader"); }
bool getIsGassed() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsGassed"); }
void setIsInsideCP(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsInsideCP"); }
bool getIsInsideCP() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsInsideCP"); }
void setHasSimulatedFrame(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setHasSimulatedFrame"); }
bool getHasSimulatedFrame() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getHasSimulatedFrame"); }
void setSpawnGroup(int group) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSpawnGroup"); }
int getSpawnGroup() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSpawnGroup"); }
void setInterpolationTime(unsigned int ms) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setInterpolationTime"); }
unsigned int getInterpolationTime() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getInterpolationTime"); }
void setPing(unsigned int ping) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setPing"); }
unsigned int getPing() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPing"); }
void setKit(int kit) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setKit"); }
int getKit() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getKit"); }
PlayerScoreData* getScoreData() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getScoreData"); }
void setFlagHolder(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFlagHolder"); }
bool getFlagHolder() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFlagHolder"); }
ICameraObject* getCamera() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCamera"); }
void setCamera(ICameraObject* camera) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setCamera"); }
bool hasFirstPersonView() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::hasFirstPersonView"); }
double getTimeConnected() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTimeConnected"); }
io::INetworkable* getNetworkable() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getNetworkable"); }
bool getStateSync(io::BitStream* stream, IObject* object) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getStateSync"); }
bool setStateSync(io::BitStream* stream, IObject* object, double) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setStateSync"); }
void reset() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::reset"); }
void setFiringState(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFiringState"); }
bool getFiringState() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFiringState"); }
void setAltFiringState(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setAltFiringState"); }
bool getAltFiringState() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getAltFiringState"); }
void setFlareFiringState(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFlareFiringState"); }
bool getFlareFiringState() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFlareFiringState"); }
void setSprintState(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSprintState"); }
bool getSprintState() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSprintState"); }
void setSprintStateLastTick(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSprintStateLastTick"); }
bool getSprintStateLastTick() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSprintStateLastTick"); }
void setReloadState() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setReloadState"); }
bool getAndResetReloadState() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getAndResetReloadState"); }
void updateFiringState(unsigned int, IObject*) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::updateFiringState"); }
void updateGhostFiringState() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::updateGhostFiringState"); }
void setHitIndicator(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setHitIndicator"); }
bool getHitIndicator() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getHitIndicator"); }
float updateHitFromDirection(const Vec3& direction) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::updateHitFromDirection"); }
float getHitFromDirection() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getHitFromDirection"); }
void updateCameraShake(float amount) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::updateCameraShake"); }
float getCameraShake() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCameraShake"); }
unsigned int getSquadInviteMask() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getSquadInviteMask"); }
void setSquadInviteMask(unsigned int mask) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setSquadInviteMask"); }
bool getIsInvitedToSquad(int squad) const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsInvitedToSquad"); }
void setKitTimeStamp(double t) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setKitTimeStamp"); }
double getKitTimeStamp() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getKitTimeStamp"); }
void setCurrentFiringButton(io::PlayerInputMap button) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setCurrentFiringButton"); }
io::PlayerInputMap getCurrentFiringButton() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCurrentFiringButton"); }
void setPersonalDecalTemplate(const IObjectTemplate* decal) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setPersonalDecalTemplate"); }
const IObjectTemplate* getPersonalDecalTemplate() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPersonalDecalTemplate"); }
void enableVOHelp(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::enableVOHelp"); }
void enableVOHelpMessage(int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::enableVOHelpMessage"); }
void disableVOHelpMessage(int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::disableVOHelpMessage"); }
bool getVOHelpMessagePlayed(int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getVOHelpMessagePlayed"); }
void doAddTouchItem(IPlayer* other) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::doAddTouchItem"); }
void setHealRepairedAtTick(unsigned int tick, bool giving, bool repairing) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setHealRepairedAtTick"); }
unsigned int getHealRepairedAtTick() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getHealRepairedAtTick"); }
void setGaveAmmoAtTick(unsigned int tick, bool giving) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setGaveAmmoAtTick"); }
unsigned int getGaveAmmoAtTick() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getGaveAmmoAtTick"); }
void setFailedExitAtTick(unsigned int tick) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setFailedExitAtTick"); }
unsigned int getFailedExitAtTick() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getFailedExitAtTick"); }
bool getIsGivingAbility() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsGivingAbility"); }
bool getIsRepairing() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsRepairing"); }
bool getIsGivingReplenish() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsGivingReplenish"); }
int getChosenUnlockLevel(int kit, int slot) const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getChosenUnlockLevel"); }
void setChosenUnlockLevel(int kit, int slot, int level) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setChosenUnlockLevel"); }
bool isUnlocked(int kit, int slot, int level) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::isUnlocked"); }
int getUnlockLevel(int kit, int slot) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getUnlockLevel"); }
void setUnlocks(std::map<int, int>* unlocks) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setUnlocks"); }
std::map<int, int>* getUnlocks() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getUnlocks"); }
void setPeerAddress(const std::string& address) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setPeerAddress"); }
const std::string& getPeerAddress() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPeerAddress"); }
bool getVoipEnabled() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getVoipEnabled"); }
unsigned short getVoipSessionId() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getVoipSessionId"); }
void setVoipSessionId(unsigned short id) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setVoipSessionId"); }
bool getIsMuted() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsMuted"); }
bool getIsTalking() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsTalking"); }
double getLastTalkTime() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getLastTalkTime"); }
double getStopTalkingThreshold() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getStopTalkingThreshold"); }
void setIsMuted(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsMuted"); }
void setIsTalking(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsTalking"); }
void setVoipEnabled(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setVoipEnabled"); }
void setVotingStatus(PlayerVotingStatus status) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setVotingStatus"); }
PlayerVotingStatus getVotingStatus() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getVotingStatus"); }
void setParticipateInVoting(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setParticipateInVoting"); }
bool getParticipateInVoting() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getParticipateInVoting"); }
void setTargetOfVote(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setTargetOfVote"); }
bool getTargetOfVote() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTargetOfVote"); }
int getProfileId() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getProfileId"); }
void setProfileId(int id) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setProfileId"); }
void setBlurryVision(float, float, float) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setBlurryVision"); }
float getBlurValue() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getBlurValue"); }
bool getIsNearGasCloud() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsNearGasCloud"); }
bool getIsGasMaskOn() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsGasMaskOn"); }
void setIsGasMaskOn(bool, bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setIsGasMaskOn"); }
void setGasMaskHudItem(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setGasMaskHudItem"); }
float getPlayerGasMaskChangeTimer() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPlayerGasMaskChangeTimer"); }
float getPlayerNightVisionChangeTimer() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPlayerNightVisionChangeTimer"); }
bool getIsUnderwater() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsUnderwater"); }
float getNormalizedNightVisionPower() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getNormalizedNightVisionPower"); }
void setNightVision(bool, bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setNightVision"); }
void rechargeNightVision() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::rechargeNightVision"); }
void setVisualNightVision(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setVisualNightVision"); }
bool getNightVision() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getNightVision"); }
void disableFlashBangEffect() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::disableFlashBangEffect"); }
void disableBlurryVision() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::disableBlurryVision"); }
io::PlayerInput getPlayerInput() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getPlayerInput"); }
void resetOnDeath() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::resetOnDeath"); }
bool isPlayerInNightMap() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::isPlayerInNightMap"); }
void setTracePlayerId(int id) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setTracePlayerId"); }
int getTracePlayerId() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getTracePlayerId"); }
void allocateFreeCamera() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::allocateFreeCamera"); }
bool getIsThisASpam(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getIsThisASpam"); }
void setRadioSpamFlagCount(int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setRadioSpamFlagCount"); }
int getRadioSpamFlagCount() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getRadioSpamFlagCount"); }
void setRadioSpamBlockedFlagCount(int) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setRadioSpamBlockedFlagCount"); }
int getRadioSpamBlockedFlagCount() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getRadioSpamBlockedFlagCount"); }
void setRadioSpamFilterFlagTimer(float) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setRadioSpamFilterFlagTimer"); }
float getRadioSpamFilterFlagTimer() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getRadioSpamFilterFlagTimer"); }
void resetSpamFilter() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::resetSpamFilter"); }
void getCloseMines(std::vector<IObject*>& out) const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getCloseMines"); }
bool getAutoReload() const override { retail_seam::unexpectedCallback("RefillPlayerBoundary::getAutoReload"); }
void setAutoReload(bool) override { retail_seam::unexpectedCallback("RefillPlayerBoundary::setAutoReload"); }
void updateClientSettings() override { retail_seam::unexpectedCallback("RefillPlayerBoundary::updateClientSettings"); }
};
} } }
