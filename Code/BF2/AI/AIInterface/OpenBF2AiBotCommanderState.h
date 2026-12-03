// [CHOSEN, not recovered] Personal mod: state shared between the engine and the AIDLL for the
// openbf2.sv.ai.botCommander switches (a bot holds the commander seat in coop so that the server
// accepts the strategic AI's commander tools, until a human applies). No retail image has it.
//
// The block lives in the engine image (Game/Main/OpenBF2BotCommanderConsole.cpp) and is published
// in the class manager the first time one of the switches is set. A server that never sets a switch
// publishes nothing, and every reader then keeps vanilla behaviour.

#ifndef AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERSTATE_H
#define AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERSTATE_H

namespace dice {
namespace hfe {

const char* const kOpenBf2AiBotCommanderStateName = "OpenBF2AiBotCommanderState";

struct OpenBf2AiBotCommanderState
{
    enum { kTeamCount = 2 };

    int  enabled[kTeamCount + 1];   // [0] global 0/1, [1] / [2] team 1 / 2 (negative = use global)
    int  seatedBot[kTeamCount];     // team 1 / 2: the bot the engine seated as commander, -1 none
    bool log;                       // mirror of openbf2.sv.debug.log for the AIDLL's [TEMP] lines
    // [TEMP] Context and counters of the botcmd test log (OpenBF2AiBotCommanderLog.h).
    // [RETIRE-WHEN: bot-commander-verified]
    bool         active[kTeamCount];     // the policy is on in coop, or its bot still holds the seat
    int          round;                  // rounds closed since the server started
    unsigned int tick;                   // server tick of the last engine update
    double       roundTime;              // seconds since the first playing update of the round
    unsigned int guardHits[kTeamCount];  // leader-index guard hits in this round
    unsigned int squadLifts[kTeamCount]; // held members taken out around a squad change, this round

    bool isSwitchOn(int team) const
    {
        if (team < 1 || team > kTeamCount)
            return false;
        return (enabled[team] < 0 ? enabled[0] : enabled[team]) != 0;
    }

    bool isActive(int team) const
    {
        return team >= 1 && team <= kTeamCount && active[team - 1];
    }

    int seatedBotOf(int team) const
    {
        return (team < 1 || team > kTeamCount) ? -1 : seatedBot[team - 1];
    }
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AIBOTCOMMANDERSTATE_H
