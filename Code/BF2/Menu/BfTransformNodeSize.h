// Descriptor-attested transform with data-driven dimensions; placement [INFERRED].
#ifndef MENU_BFTRANSFORMNODESIZE_H
#define MENU_BFTRANSFORMNODESIZE_H
#include "BfTransformNode.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary 0x00939718 shares BfTransformNode's storage and all other bodies.
class BfTransformNodeSize : public BfTransformNode
{
public:
    BfTransformNodeSize();
    TypeDescriptor* getType() override;
    bool streamProperties(System*, Stream*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
