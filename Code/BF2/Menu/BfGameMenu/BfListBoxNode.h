// Descriptor-attested list-box base. Header placement [INFERRED] beside the attested source file.
#ifndef MENU_BFLISTBOXNODE_H
#define MENU_BFLISTBOXNODE_H
#include "../../External/BFMeme/Node.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary 0x009364C0 differs from Node only in descriptor and size.
class BfListBoxNode : public Node
{
public:
    BfListBoxNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
