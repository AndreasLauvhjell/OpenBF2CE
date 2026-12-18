// Descriptor-attested input predicates; source placement and field names [INFERRED].
#ifndef BFMEME_BUTTONEVENTS_H
#define BFMEME_BUTTONEVENTS_H
#include "Event.h"
#if !DEDICATED
namespace dice { namespace meme {
// Table 0x0094DAA8 retains Event's 17 slots.
class TypeEvent : public Event
{
public:
    TypeEvent();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool matches(System*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    int m_eventType; // +08
};
// Tables 0x0094D808/0x0094D850 retain Event's 17 slots.
class ButtonEvent : public TypeEvent
{
public:
    ButtonEvent();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool matches(System*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    int m_buttonType; // +0C
};
class ExtendedButtonEvent : public ButtonEvent
{
public:
    ExtendedButtonEvent();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool matches(System*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    int m_repeatCount; // +10; factory leaves it untouched, so stream before matching.
};
// Table 0x0094D8F8 retains Event's 17 slots.
class AnyKeyEvent : public Event
{
public:
    AnyKeyEvent();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool matches(System*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    int m_eventType; // +08, pressed/released/released outside
};
} }
#endif
#endif
