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
    bool active[kTeamCount];        // team 1 / 2: the policy is on in coop (engine update)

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
