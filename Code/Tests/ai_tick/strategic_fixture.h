// [TEMP] [CHOSEN, not recovered] Only the base random-position method is driven.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AIStrategicObject.h"
#include <cstdlib>
struct StrategicFixture : dice::hfe::ai::AIStrategicObject
{
    using Object = dice::hfe::ai::AIStrategicObject;
    using Status = dice::hfe::ai::StatusMap::Status;
    using Strategy = dice::hfe::ai::Strategy;
    using SAI = dice::hfe::ai::ISAI;
    StrategicFixture() : Object(1, 0) {}
    dice::hfe::Vec3 getOrderPos(int, int) const override { std::abort(); }
    float updateTemperature(const Strategy*, int) override { std::abort(); }
    void update(int, SAI*, bool&) override { std::abort(); }
    int getChangedAttackDefence(int) override { std::abort(); }
    float getControlPointTakeOverCounter() override { std::abort(); }
    bool isEnemyTakingOverBase(int) override { std::abort(); }
    float calculateDefenseNeed(int) override { std::abort(); }
    float calculateAttackValue(int) override { std::abort(); }
    float calculateAttackCost(int) override { std::abort(); }
    bool isNeighbour(Object*) const override { std::abort(); }
    bool hasNeighbourWithStatus(Status, int) const override { std::abort(); }
    bool isNeighbouringObject(Object*) const override { std::abort(); }
    bool hasNeighbouringObjectWithStatus(Status, int) const override { std::abort(); }
    int getTacticalStatus(int) const override { std::abort(); }
    bool isAreaTakeable() override { std::abort(); }
    bool collectSquadResources(int, SAI*) override { std::abort(); }
    int collectAdditionalSquadResources(int, int, SAI*) override { std::abort(); }
    bool releaseSurplus(int) override { std::abort(); }
    bool retainBot(int, int, SAI*) override { std::abort(); }
    void setAsDirty(int) override { std::abort(); }
    void orderBot(int, const std::list<Object*>&, int, SAI*) override { std::abort(); }
};
