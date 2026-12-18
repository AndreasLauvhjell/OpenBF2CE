// Descriptor-attested class; source path [INFERRED].
#ifndef BFMEME_DISABLENODE_H
#define BFMEME_DISABLENODE_H
#include "Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary 0x0094BAE8 retains Node's prefix and inherited suffix boundaries.
class DisableNode : public Node
{
public:
    DisableNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool visit0x34(System*, Stream*) override;
    void visitChildren(System*, NodeState*, const Rect*, NodeVisitor*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool update(System*, const NodeState*, const Rect*, float) override;
    NodeState* getState() override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_disableData; // +08, borrowed
    bool m_enabled;     // +0C, name [INFERRED] from sample-zero transition
    NodeState m_state;  // +10
};
} }
#endif
#endif
