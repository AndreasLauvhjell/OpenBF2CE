// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/GameServer/GameServer.cpp"
#include "message_wrappers.h"

namespace retail_seam {
EventWrapper* makeRadioMessageEW(dice::hfe::RadioMessageReceivedEvent* event)
{ return new dice::hfe::RadioMessageEW(event); }
EventWrapper* makeServerRadioMessageEW(dice::hfe::RadioMessageReceivedEvent* event)
{ return new dice::hfe::ServerRadioMessageEW(event); }
EventWrapper* makeStringMessageEW(dice::hfe::StringReceivedEvent* event)
{ return new dice::hfe::StringMessageEW(event); }
EventWrapper* makeServerStringMessageEW(dice::hfe::StringReceivedEvent* event)
{ return new dice::hfe::ServerStringMessageEW(event); }
void destructRadioMessageEW(EventWrapper* wrapper)
{ static_cast<dice::hfe::RadioMessageEW*>(wrapper)->~RadioMessageEW(); }
void destructServerRadioMessageEW(EventWrapper* wrapper)
{ static_cast<dice::hfe::ServerRadioMessageEW*>(wrapper)->~ServerRadioMessageEW(); }
void destructStringMessageEW(EventWrapper* wrapper)
{ static_cast<dice::hfe::StringMessageEW*>(wrapper)->~StringMessageEW(); }
void destructServerStringMessageEW(EventWrapper* wrapper)
{ static_cast<dice::hfe::ServerStringMessageEW*>(wrapper)->~ServerStringMessageEW(); }
void destroyRadioMessageEW(EventWrapper* wrapper)
{ delete static_cast<dice::hfe::RadioMessageEW*>(wrapper); }
void destroyServerRadioMessageEW(EventWrapper* wrapper)
{ delete static_cast<dice::hfe::ServerRadioMessageEW*>(wrapper); }
void destroyStringMessageEW(EventWrapper* wrapper)
{ delete static_cast<dice::hfe::StringMessageEW*>(wrapper); }
void destroyServerStringMessageEW(EventWrapper* wrapper)
{ delete static_cast<dice::hfe::ServerStringMessageEW*>(wrapper); }
}
