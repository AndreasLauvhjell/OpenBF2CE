// Descriptor-attested class; source path [INFERRED].
#ifndef BFMEME_ZOOMNODE_H
#define BFMEME_ZOOMNODE_H
#include "Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary 0x0094B9D8 adds no slots to Node; existing suffix boundaries remain.
class ZoomNode : public Node
{
public:
    ZoomNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void visitChildren(System*, NodeState*, const Rect*, NodeVisitor*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool update(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_z; // +08, borrowed, "Z"
};
} }
#endif
#endif
