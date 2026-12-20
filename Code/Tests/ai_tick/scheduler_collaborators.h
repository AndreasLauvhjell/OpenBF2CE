// [TEMP] [CHOSEN, not recovered] Observe production scheduling callbacks.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/BFSquad.h"
namespace dice { namespace hfe { namespace ai {
IBFSquad::IBFSquad() {}
IBFSquad::~IBFSquad() {}
}}}
namespace squad_fixture_checks {
struct Orders : IBFSquad {
    unsigned requests=0;
    int getNextEmptySquad(int) const override { std::abort(); }
    bool joinSquad(int,IAIPlayer*) override { std::abort(); }
    int exitSquad(int,IAIPlayer*) override { std::abort(); }
    bool isSquadLeader(int,IAIPlayer*) override { std::abort(); }
    int assignAsSquadLeader(int,IAIPlayer*) override { std::abort(); }
    int retireAsSquadLeader(int,IAIPlayer*) override { std::abort(); }
    int issueSquadAttackOrder(const Vec3&,int,int,IAIObject*) override { std::abort(); }
    int issueSquadMoveOrder(const Vec3&,int,int,IAIObject*) override { std::abort(); }
    int issueSquadDefendOrder(const Vec3&,int,int,IAIObject*) override { std::abort(); }
    void acceptSquadOrder(int,IAIPlayer*) override { std::abort(); }
    void declineSquadOrder(int,IAIPlayer*) override { std::abort(); }
    int acceptCommanderAttackOrder(int,IAIPlayer*) override { std::abort(); }
    int acceptCommanderDefendOrder(int,IAIPlayer*) override { std::abort(); }
    int acceptCommanderMoveOrder(int,IAIPlayer*) override { std::abort(); }
    int declineCommanderAttackOrder(int,IAIPlayer*) override { std::abort(); }
    int declineCommanderDefendOrder(int,IAIPlayer*) override { std::abort(); }
    int declineCommanderMoveOrder(int,IAIPlayer*) override { std::abort(); }
    int requestNewCommanderOrder(int squad,IAIPlayer* player) override
    { if(squad!=1 || !player)std::abort();++requests;return 0; }
    world::IObject* getCommanderOrder(int,int,Vec3&,IAIObject*) override { std::abort(); }
    world::IObject* getSquadOrder(int,int,Vec3&,IAIObject*) override { std::abort(); }
};
struct SearchTimer : Timer {
    UpdateTimeScalar getUpdateTime() const override { return time; }
};
struct SearchBudget : Pathfinding {
    double budget=0;
    unsigned calls=0;
    void updatePathfinding(double value) override { budget=value;++calls; }
};
}
