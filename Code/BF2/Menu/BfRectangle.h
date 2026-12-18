// Descriptor-attested border node; individual source placement and helper name [INFERRED].
#ifndef MENU_BFRECTANGLE_H
#define MENU_BFRECTANGLE_H
#include "../External/BFMeme/Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class BfRectangle : public Node
{
public:
    BfRectangle();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_thickness; // retail +08; streamed, but the shipped painter ignores it
};
void paintBorderRectangle(System*, const NodeState*, const Rect*, const Rect*, RenderContext*, float thickness);
} }
#endif
#endif
