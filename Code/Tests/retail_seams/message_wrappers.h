// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "../../BF2/Game/GameServer/GameServer.h"
namespace retail_seam {
using EventWrapper = dice::hfe::GameServer::IEventWrapper;
// Makers allocate wrappers and borrow the event. destruct ends the lifetime;
// destroy also frees the allocation. Do not use both on the same wrapper.
EventWrapper* makeRadioMessageEW(dice::hfe::RadioMessageReceivedEvent* event);
EventWrapper* makeServerRadioMessageEW(dice::hfe::RadioMessageReceivedEvent* event);
EventWrapper* makeStringMessageEW(dice::hfe::StringReceivedEvent* event);
EventWrapper* makeServerStringMessageEW(dice::hfe::StringReceivedEvent* event);
void destructRadioMessageEW(EventWrapper* wrapper);
void destructServerRadioMessageEW(EventWrapper* wrapper);
void destructStringMessageEW(EventWrapper* wrapper);
void destructServerStringMessageEW(EventWrapper* wrapper);
void destroyRadioMessageEW(EventWrapper* wrapper);
void destroyServerRadioMessageEW(EventWrapper* wrapper);
void destroyStringMessageEW(EventWrapper* wrapper);
void destroyServerStringMessageEW(EventWrapper* wrapper);
}
