#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Event family.
#include "ButtonEvents.h"
#if !DEDICATED
#include "Node.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
namespace {
// Helper names [INFERRED]; Stream::EnumName/EnumNext establish their int signatures.
// BF2.exe 0x0083AF00
const char* __fastcall eventTypeName(int value)
{
    switch (value)
    {
    case 0: return "No event";
    case 1: return "ButtonPress";
    case 2: return "ButtonRelease";
    case 3: return "ButtonReleaseOutside";
    case 4: return "UnicodePress";
    case 5: return "UnicodeRelease";
    case 6: return "UnicodeReleaseOutside";
    case 7: return "GainFocus";
    case 8: return "LostFocus";
    case 9: return "PointerIn";
    case 10: return "PointerOut";
    case 11: return "PointerMove";
    case 12: return "PointerMoveOut";
    case 13: return "PreShow";
    case 14: return "PostShow";
    case 15: return "PreHide";
    case 16: return "PostHide";
    case 17: return "PreWaitShow";
    case 18: return "PreWaitHide";
    case 19: return "Quit";
    case 20: return "Disable";
    case 21: return "Enable";
    case 22: return "Update";
    default: return nullptr;
    }
}
// BF2.exe 0x0083C380
const char* __fastcall buttonTypeName(int value)
{
    switch (value)
    {
    case 0: return "No button";
    case 1: return "Select";
    case 2: return "Cancel";
    case 3: return "Back";
    case 4: return "Edit";
    case 5: return "Leftwards";
    case 6: return "Upwards";
    case 7: return "Rightwards";
    case 8: return "Downwards";
    case 9: return "Home";
    case 10: return "End";
    case 11: return "PageUp";
    case 12: return "PageDown";
    case 13: return "Insert";
    case 14: return "Delete";
    case 15: return "Backspace";
    case 16: return "Tab";
    case 17: return "Start";
    case 18: return "Enter";
    case 19: return "Scroll up";
    case 20: return "Scroll down";
    case 21: return "Alt. select";
    default: return nullptr;
    }
}
// BF2.exe 0x00834480
int __fastcall buttonEventNext(int value)
{
    switch (value) { case 0: return 1; case 1: return 2; case 2: return 3; default: return 0; }
}
// BF2.exe 0x008344B0
int __fastcall buttonTypeNext(int value)
{
    return buttonTypeName(value) ? static_cast<int>(static_cast<unsigned int>(value) + 1u) : 0;
}
// BF2.exe 0x00834790
const char* __fastcall anyKeyEventName(int value)
{
    switch (value) { case 1: return "pressed"; case 2: return "released";
    case 3: return "released outside"; default: return nullptr; }
}
// BF2.exe 0x00834B50
int __fastcall eventTypeNext(int value)
{
    return eventTypeName(value) ? static_cast<int>(static_cast<unsigned int>(value) + 1u) : 0;
}
}
// BF2.exe 0x008346C0
ButtonEvent::ButtonEvent() : m_buttonType(1) {}
// BF2.exe 0x00834700: no store to +10.
ExtendedButtonEvent::ExtendedButtonEvent() {}
// BF2.exe 0x008348A0
AnyKeyEvent::AnyKeyEvent() : m_eventType(1) {}
// BF2.exe 0x00834C30
TypeEvent::TypeEvent() : m_eventType(1) {}
// BF2.exe 0x008346F0
unsigned int ButtonEvent::getObjectSize() { return sizeof(ButtonEvent); }
// BF2.exe 0x00828D50
unsigned int ExtendedButtonEvent::getObjectSize() { return sizeof(ExtendedButtonEvent); }
// BF2.exe 0x00834800
unsigned int AnyKeyEvent::getObjectSize() { return sizeof(AnyKeyEvent); }
// BF2.exe 0x00834800
unsigned int TypeEvent::getObjectSize() { return sizeof(TypeEvent); }
// BF2.exe 0x00834440
bool ButtonEvent::matches(System* system, const NodeInputEvent* input)
{
    if (!Event::matches(system, input) || input->type != m_eventType) return false;
    return bf2x87::wide(input->first) == bf2x87::wideExact(m_buttonType);
}
// BF2.exe 0x008344D0: calls Event directly, rather than ButtonEvent::matches.
bool ExtendedButtonEvent::matches(System* system, const NodeInputEvent* input)
{
    if (!Event::matches(system, input) || input->type != m_eventType) return false;
    if (bf2x87::wide(input->first) != bf2x87::wideExact(m_buttonType)) return false;
    return bf2x87::wide(input->second) == bf2x87::wideExact(m_repeatCount);
}
// BF2.exe 0x00834730
bool AnyKeyEvent::matches(System* system, const NodeInputEvent* input)
{
    if (!Event::matches(system, input)) return false;
    switch (m_eventType)
    {
    case 1: return input->type == 1 || input->type == 4;
    case 2: return input->type == 2 || input->type == 5;
    case 3: return input->type == 3 || input->type == 6;
    default: return false;
    }
}
// BF2.exe 0x00834B20
bool TypeEvent::matches(System* system, const NodeInputEvent* input)
{ return Event::matches(system, input) && input->type == m_eventType; }
// BF2.exe 0x00834590
bool ButtonEvent::streamProperties(System* system, Stream* stream)
{
    if (!Event::streamProperties(system, stream)) return false;
    if (!stream->streamEnum(&m_eventType, buttonEventNext, eventTypeName, "Event type")) return false;
    return stream->streamEnum(&m_buttonType, buttonTypeNext, buttonTypeName, "Button type") != false;
}
// BF2.exe 0x00834600
bool ExtendedButtonEvent::streamProperties(System* system, Stream* stream)
{
    if (!ButtonEvent::streamProperties(system, stream)) return false;
    return stream->streamInt(&m_repeatCount, "Repeat count") != false;
}
// BF2.exe 0x00834810
bool AnyKeyEvent::streamProperties(System* system, Stream* stream)
{
    if (!Event::streamProperties(system, stream)) return false;
    return stream->streamEnum(&m_eventType, buttonEventNext, anyKeyEventName, "Event type") != false;
}
// BF2.exe 0x00834BA0
bool TypeEvent::streamProperties(System* system, Stream* stream)
{
    if (!Event::streamProperties(system, stream)) return false;
    return stream->streamEnum(&m_eventType, eventTypeNext, eventTypeName, "Event type") != false;
}
// BF2.exe 0x00834640
TypeDescriptor* ButtonEvent::getClassType()
{
    // BF2.exe 0x00834520 getBaseType -> TypeEvent (BF2.exe 0x00834BF0).
    // BF2.exe 0x008346C0 create; BF2.exe 0x00834530 addInstance;
    // BF2.exe 0x00834540 removeInstance; BF2.exe 0x00834550 getInstanceCount.
    static ClassTypeDescriptor<ButtonEvent, TypeEvent> type("dice::meme::ButtonEvent");
    return &type;
}
// BF2.exe 0x00834640
TypeDescriptor* ButtonEvent::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008712F0
TypeDescriptor* const registeredButtonEventType = ButtonEvent::getClassType();
}
// BF2.exe 0x00834680
TypeDescriptor* ExtendedButtonEvent::getClassType()
{
    // BF2.exe 0x00834700 create; BF2.exe 0x00834560 addInstance;
    // BF2.exe 0x00834570 removeInstance; BF2.exe 0x00834580 getInstanceCount.
    // BF2.exe 0x00834520 getBaseType -> TypeEvent; descriptor 0x0094D784.
    static ClassTypeDescriptor<ExtendedButtonEvent, TypeEvent> type("dice::meme::ExtendedButtonEvent");
    return &type;
}
// BF2.exe 0x00834680
TypeDescriptor* ExtendedButtonEvent::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871330
TypeDescriptor* const registeredExtendedButtonEventType = ExtendedButtonEvent::getClassType();
}
// BF2.exe 0x00834860
TypeDescriptor* AnyKeyEvent::getClassType()
{
    // BF2.exe 0x008347C0 getBaseType -> Event (BF2.exe 0x0083B080).
    // BF2.exe 0x008348A0 create; BF2.exe 0x008347D0 addInstance;
    // BF2.exe 0x008347E0 removeInstance; BF2.exe 0x008347F0 getInstanceCount.
    static ClassTypeDescriptor<AnyKeyEvent, Event> type("dice::meme::AnyKeyEvent");
    return &type;
}
// BF2.exe 0x00834860
TypeDescriptor* AnyKeyEvent::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871380
TypeDescriptor* const registeredAnyKeyEventType = AnyKeyEvent::getClassType();
}
// BF2.exe 0x00834BF0
TypeDescriptor* TypeEvent::getClassType()
{
    // BF2.exe 0x008347C0 getBaseType -> Event (BF2.exe 0x0083B080).
    // BF2.exe 0x00834C30 create; BF2.exe 0x00834B70 addInstance;
    // BF2.exe 0x00834B80 removeInstance; BF2.exe 0x00834B90 getInstanceCount.
    static ClassTypeDescriptor<TypeEvent, Event> type("dice::meme::TypeEvent");
    return &type;
}
// BF2.exe 0x00834BF0
TypeDescriptor* TypeEvent::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871450
TypeDescriptor* const registeredTypeEventType = TypeEvent::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(ButtonEvent) == 16, "client ButtonEvent storage");
static_assert(sizeof(ExtendedButtonEvent) == 20, "client ExtendedButtonEvent storage");
static_assert(sizeof(AnyKeyEvent) == 12 && sizeof(TypeEvent) == 12, "client event storage");
#endif
} }
#endif

