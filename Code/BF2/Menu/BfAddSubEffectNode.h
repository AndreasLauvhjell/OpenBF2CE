// Descriptor-attested timed menu effects; source placement and field names [INFERRED].
#ifndef MENU_BFADDSUBEFFECTNODE_H
#define MENU_BFADDSUBEFFECTNODE_H
#include "../External/BFMeme/EffectNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
class Action;
// Primary tables 0x00937148/0x00937210 retain EffectNode's Node prefix.
class BfAddSubEffectNode : public EffectNode
{
public:
    BfAddSubEffectNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_value; Data* m_endValue;               // retail +0C,+10
    Data* m_startTime; Data* m_startPercentage;    // +14,+18
    Data* m_endTime; Data* m_delay;               // +1C,+20
    float m_delayLeft;                           // +24
    Data* m_up; Data* m_go;                      // +28,+2C
    float m_elapsed, m_difference;               // +30,+34
    float m_startAmount, m_endAmount;            // +38,+3C
    float m_startRate, m_endRate;                // +40,+44
    bool m_initialize;                          // +48
};
class BfAddSubNextEffectNode : public EffectNode
{
public:
    BfAddSubNextEffectNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_value; Data* m_endValue;               // retail +0C,+10
    Action* m_nextAction;                        // +14
    Data* m_startTime; Data* m_startPercentage;    // +18,+1C
    Data* m_endTime; Data* m_delay;               // +20,+24
    float m_delayLeft;                           // +28
    Data* m_up; Data* m_go;                      // +2C,+30
    float m_elapsed, m_difference;               // +34,+38
    float m_startAmount, m_endAmount;            // +3C,+40
    float m_startRate, m_endRate;                // +44,+48
    bool m_initialize;                          // +4C
};
} }
#endif
#endif

