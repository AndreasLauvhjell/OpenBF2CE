// Named HUD slider; source placement [INFERRED].
#ifndef MENU_BF2SLIDERNODE_H
#define MENU_BF2SLIDERNODE_H
#include "BfSliderNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Bf2SliderNode : public BfSliderNode
{
public:
    Bf2SliderNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    const char* getName() override;
    bool setName(const char*) override;
    bool slot_0x24() override;
    static TypeDescriptor* getClassType();
    // [CHOSEN, not recovered] Native accessor for retail +C8 at 0x007CDCE0.
    // [RETIRE-WHEN: bf2-picture-native-accessors] Make this virtual after the
    // complete Node suffix is typed and its slots are validated.
    bool setDataForHud(Data*);
protected:
    char* m_name; // retail +54, owned clone; retail destructor does not release it
};
} }
#endif
#endif
