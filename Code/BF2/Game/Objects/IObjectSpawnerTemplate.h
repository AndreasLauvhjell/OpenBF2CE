// Authored object-spawner properties. [INFERRED] Source placement.
#ifndef GAME_OBJECTS_IOBJECTSPAWNERTEMPLATE_H
#define GAME_OBJECTS_IOBJECTSPAWNERTEMPLATE_H

#include "../../Core/IBase.h"
#include "../../Math/Vec3.h"
#include <string>

namespace dice { namespace hfe { namespace world {

// Secondary interface over the spawner's authored slots, delays and placement.
// Preserve the IBase quartet followed by these 38 slots, with no destructor slot.
// ELF table 0x0889C058; BF2.exe 0x008EB308; dedicated PE 0x007CEEC8.
class IObjectSpawnerTemplate : public IBase
{
public:
    virtual void setObjectTemplate(unsigned int index, std::string name) = 0;
    virtual void setObjectTemplate(std::string name) = 0;
    virtual std::string getObjectTemplate() const = 0;
    virtual std::string getObjectTemplate(unsigned int index) const = 0;
    virtual void setSpawnDelay(float seconds) = 0;
    virtual void spawnDelay(float seconds) = 0;
    virtual void setMaxSpawnDelay(float seconds) = 0;
    virtual float getMaxSpawnDelay() = 0;
    virtual void setMinSpawnDelay(float seconds) = 0;
    virtual float getMinSpawnDelay() = 0;
    virtual void setSpawnDelayAtStart(bool enabled) = 0;
    virtual bool getSpawnDelayAtStart() = 0;
    virtual void setTimeToLive(float seconds) = 0;
    virtual float getTimeToLive() = 0;
    virtual void setDistance(float distance) = 0;
    virtual float getDistance() = 0;
    virtual void setTeam(unsigned int team) = 0;
    virtual unsigned int getTeam() = 0;
    virtual void setActiveOnStart(bool enabled) = 0;
    virtual bool getActiveOnStart() = 0;
    virtual void setNrOfObjectToSpawn(int count) = 0;
    virtual int getNrOfObjectToSpawn() = 0;
    virtual void setRadius(float radius) = 0;
    virtual float getRadius() = 0;
    virtual void setMaxNrOfObjectSpawned(unsigned int count) = 0;
    virtual unsigned int getMaxNrOfObjectSpawned() = 0;
    virtual void setUseButtonRadius(float radius) = 0;
    virtual float getUseButtonRadius() = 0;
    virtual void setEffectOnSpawn(std::string name) = 0;
    virtual const std::string& getEffectOnSpawn() = 0;
    virtual void setSpawnOffset(Vec3 offset) = 0;
    virtual Vec3 getSpawnOffset() = 0;
    virtual void setDamageWhenLost(float damage) = 0;
    virtual float getDamageWhenLost() = 0;
    virtual void setHoldObject(bool hold) = 0;
    virtual bool getHoldObject() = 0;
    virtual void setTeamOnVehicle(bool enabled) = 0;
    virtual bool getTeamOnVehicle() = 0;
};

} } }

#endif
