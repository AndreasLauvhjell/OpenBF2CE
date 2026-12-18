// Descriptor-attested node classes; source placement and field names [INFERRED].
#ifndef BFMEME_TRANSLATENODE_H
#define BFMEME_TRANSLATENODE_H
#include "Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary table 0x0094D140 adds no slots to Node.
class TranslateNode : public Node
{
public:
    TranslateNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void visitChildren(System*, NodeState*, const Rect*, NodeVisitor*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool update(System*, const NodeState*, const Rect*, float) override;
    NodeState* getState() override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_x;         // +08, borrowed
    Data* m_y;         // +0C, borrowed
    NodeState m_state; // +10
};
// Primary table 0x0094D360 adds no slots to Node.
class ClipNode : public Node
{
public:
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
