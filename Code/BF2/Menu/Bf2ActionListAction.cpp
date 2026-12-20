// Combines commands assigned to the same HUD button slot instead of replacing the prior action.
#include "Bf2ActionListAction.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007CB910
Bf2ActionListAction::Bf2ActionListAction() {}             // 7CB910, base then vptr only
// BF2.exe 0x007CB8D0
TypeDescriptor* Bf2ActionListAction::getClassType()
{
    // BF2.exe 0x007CB880 addInstance.
    // BF2.exe 0x007CB890 removeInstance.
    // BF2.exe 0x007CB8A0 getInstanceCount.
    static ClassTypeDescriptor<Bf2ActionListAction, ActionListAction>
        type("dice::meme::Bf2ActionListAction");
    return &type;
}
TypeDescriptor* Bf2ActionListAction::getType() { return getClassType(); }

// Every action runs; the reported value is the last one's, and an empty
// list reports false. No payload null guard, exactly as the base body.
// BF2.exe 0x007CB810
bool Bf2ActionListAction::execute(System* system, const Rect* bounds,
                                  const NodeState* state, const NodeInputEvent* event)
{
    ObjectCollection* actions = &m_actions;
    bool result = false;
    for (ObjectCollectionPosition* position = actions->first(); position;
         position = actions->next(position))
    {
        Action* action = static_cast<Action*>(actions->getObject(position));
        result = action->execute(system, bounds, state, event);
    }
    return result;
}

// first() runs before the size test and its result is thrown away on
// every non-empty list; reproduced because it is a real virtual call.
// BF2.exe 0x007CB7D0
bool Bf2ActionListAction::addAction(System* system, Action* action)
{
    ObjectCollection* actions = &m_actions;
    ObjectCollectionPosition* position = actions->first();
    if (actions->size() > 0) position = actions->last();
    return actions->insert(system, position, action);
}
#if defined(_M_IX86)
static_assert(sizeof(Bf2ActionListAction) == 24, "client Bf2ActionListAction");
#endif
} }
#endif
