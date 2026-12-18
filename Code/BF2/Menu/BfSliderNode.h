// Slider from the attested Menu/BfGameMenu/BfSliderNode.cpp source family.
// Placement in Menu is [INFERRED], beside BfFixedSliderNode.
#ifndef MENU_BFSLIDERNODE_H
#define MENU_BFSLIDERNODE_H
#include "../External/BFMeme/SliderNode.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary 0x00939CF0 adds no virtual slots to SliderNode.
class BfSliderNode : public SliderNode
{
public:
    BfSliderNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    Node*& getChild(int) override;
    void setChild(int, Node*) override;
    void visitChildren(System*, NodeState*, const Rect*, NodeVisitor*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool update(System*, const NodeState*, const Rect*, float) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    bool onEvent2(System*, const Rect*, const NodeState*, int, int) override;
    bool onEvent3(System*, const Rect*, const NodeState*, int, int) override;
    void syncFromData(System*, const float*);
    static TypeDescriptor* getClassType();
protected:
    // Retail constructs SliderNode's entire storage before this duplicate block.
    float m_grabOffset;       // +2C
    float m_thumbOffset;      // +30
    float m_minimum;          // +34
    float m_maximum;          // +38
    float m_thumbSpan;        // +3C
    Data* m_data;             // +40, borrowed
    Node* m_child1;           // +44, borrowed
    NodeState m_state;        // +48/+4C
    float m_releaseTimer;     // +50
};
} }
#endif
#endif
