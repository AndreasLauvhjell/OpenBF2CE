// Descriptor-attested integer edit node; individual source placement and field names [INFERRED].
#ifndef MENU_BFEDITNODEINT_H
#define MENU_BFEDITNODEINT_H
#include "BfEditNode.h"
#include "../External/BFMeme/System.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary 0x00934ED0 inherits BfEditNode, then repeats its editable state.
// No virtual declarations are added above the existing Node prefix.
class BfEditNodeInt : public BfEditNode
{
public:
    BfEditNodeInt();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    bool onEvent4(System*, const Rect*, const NodeState*, int, int, int) override;
    void updateVisibleStart(System*, const Rect*);
    static TypeDescriptor* getClassType();
    // BF2.exe 0x007AACF0; called by the existing native Node +A0 routing seam.
    bool releaseIntegerFocus(System* system, const Rect*, const NodeState*)
    {
        if (m_integerFocused) {
            m_integerFocused = false;
            system->unlockPointer();
        }
        return false; // shipped call to Node's 0x00455410 default
    }
protected:
    BfEditData* m_integerEditData; // retail +50, borrowed
    Data* m_integerString;       // +54
    Data* m_integerValue;        // +58
    Action* m_integerAction;     // +5C
    int m_integerMaxCharacters;  // +60
    FontHandle m_integerFont;    // +64
    int m_integerMinimum, m_integerMaximum; // +68,+6C
    int m_integerFirstVisible, m_integerCursor; // +70,+74
    float m_integerBlinkTime;    // +78
    bool m_integerFocused;       // +7C
    int m_integerPendingKey, m_integerPendingCharacter; // +80,+84, untouched by construction
    int m_integerPendingInput;   // +88
    bool m_integerIgnoreClick, m_integerFlag8d, m_integerSlowBlink, m_integerSkipCharacter; // +8C..8F
    bool m_integerRefresh;       // +90
    float m_integerCachedValue;  // +94
};
} }
#endif
#endif
