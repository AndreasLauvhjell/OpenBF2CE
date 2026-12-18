// Descriptor-attested menu buttons; source placement and field names [INFERRED].
#ifndef MENU_BFBUTTONNODE_H
#define MENU_BFBUTTONNODE_H
#include "../External/BFMeme/Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Action;
class Data;
class BfButtonNode : public Node
{
public:
    BfButtonNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    TextureHandle m_picture, m_overPicture, m_currentPicture; // +08/+0C/+10
    Action* m_action;                                        // +14
    float m_width, m_height;                                 // +18/+1C
};
// Primary 0x00939400 retains the same Node slots, with a second button block.
class BfNavigationButtonNode : public BfButtonNode
{
public:
    BfNavigationButtonNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    TextureHandle m_picture, m_overPicture, m_clickedPicture, m_currentPicture; // +20..+2C
    Action* m_action;                                        // +30
    float m_width, m_height;                                 // +34/+38
    bool m_overButton;                                       // +3C
    int m_index;                                             // +40
    Data* m_overIndex;                                       // +44
    Data* m_clickedIndex;                                    // +48
    Data* m_overActive;                                      // +4C
    bool m_field50, m_inside;                                // +50/+51
    int m_status;                                           // +54
    bool m_wasOver;                                          // +58
};
// Primary 0x00939538 has the same Node prefix and a smaller duplicate block.
class BfSelectButtonNode : public BfButtonNode
{
public:
    BfSelectButtonNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    TextureHandle m_picture, m_overPicture, m_clickedPicture, m_currentPicture; // +20..+2C
    Action* m_action;                                        // +30
    float m_width, m_height;                                 // +34/+38
    int m_index;                                             // +3C
    Data* m_clickedIndex;                                    // +40
    bool m_field44, m_inside;                                // +44/+45; ctor leaves +45 unset
};
} }
#endif
#endif
