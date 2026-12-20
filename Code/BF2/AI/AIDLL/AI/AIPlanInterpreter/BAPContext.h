// Variable scope for a bot action plan. [INFERRED] Source placement.
// Call clear to delete the owned variables before destruction; the destructor frees only list nodes.

#ifndef AI_AIDLL_AI_AIPLANINTERPRETER_BAPCONTEXT_H       // [INFERRED] guard style
#define AI_AIDLL_AI_AIPLANINTERPRETER_BAPCONTEXT_H

#include <list>

namespace dice {
namespace hfe {
namespace ai {

// Base for owned script variables; deletion uses the virtual destructor.
class BotScriptVariable
{
public:
    virtual ~BotScriptVariable();       // - the vptr store, nothing more
};

class BAPContext
{
public:
    BAPContext();
    ~BAPContext();                      // - , and it leaks; see above
    void clear();

    // [CHOSEN, not recovered] added by ai-w1-e-fire (coord/ai-requests.md 2026-11-01); the owner may
    // rename it. The wrapper preserves append order: ELF BBPFireInfantery::createPlanInternal
    // loads [context] (the header, not header->next) at 2654A3/265524/271257 and passes it
    // to list::insert at 2654C6/265547/27127A after the inlined variable constructions.
    void addVariable(BotScriptVariable* variable) { m_variables.push_back(variable); }

private:
    /* 0 */ std::list<BotScriptVariable*> m_variables;   // the whole object
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIPLANINTERPRETER_BAPCONTEXT_H
