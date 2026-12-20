// Complete17-slot table94EEB8 and eight-slot descriptor94EE84 read in BF2.exe.
#include "Event.h"
#if !DEDICATED
#include "Node.h"
#include "Stream.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
Event::Event() : m_inputIndex(0) {} // Factory writes only this byte; padding untouched.
// BF2.exe 0x0083B080
TypeDescriptor* Event::getClassType()
{
    // BF2.exe 0x0083B050 addInstance.
    // BF2.exe 0x0083B060 removeInstance.
    // BF2.exe 0x0083B070 getInstanceCount.
    static ClassTypeDescriptor<Event, Object> type("dice::meme::Event");
    return &type;
}
TypeDescriptor* Event::getType() { return getClassType(); }
unsigned int Event::getObjectSize() { return sizeof(Event); }
// BF2.exe 0x0083AE90
bool Event::streamProperties(System* system, Stream* stream)
{
    return Object::streamProperties(system, stream)
        && stream->streamUByte(&m_inputIndex, "Input index (0 == all indexes)");
}
// BF2.exe 0x0083AED0
bool Event::matches(System*, const NodeInputEvent* input) // 83AED0, null input not guarded.
{ return m_inputIndex == 0 || input->index == m_inputIndex; }
// BF2.exe 0x0083AE70, fastcall wrapper. Callers 0x008308E0, 0x00830BB0,
// 0x00830D30 and 0x00830DE0 supply System, Event and NodeInputEvent.
bool __fastcall matchesEvent(System* system, Event* event, const NodeInputEvent* input)
{
    return event ? event->matches(system, input) : false;
}
#if defined(_M_IX86)
static_assert(sizeof(Event) == 8, "BFMeme Event layout");
#endif
} }
#endif
