// Descriptor-attested picture node; source placement [INFERRED].
#ifndef MENU_VARIABLEPICTURENODE_H
#define MENU_VARIABLEPICTURENODE_H
#include "../External/BFMeme/PictureNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
class VariablePictureNode : public PictureNode
{
public:
    VariablePictureNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_first;  // retail +0C, borrowed filename fragments
    Data* m_middle; // +10
    Data* m_last;   // +14
};
} }
#endif
#endif
