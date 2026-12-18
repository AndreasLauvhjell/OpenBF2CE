// Descriptor-attested class; source path and field names [INFERRED].
#ifndef BFMEME_EDITNODE_H
#define BFMEME_EDITNODE_H
#include "Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary 0x0094BD40 overrides only known Node slots; inherited suffix stops remain.
class EditNode : public Node
{
public:
    EditNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    void paintSelf(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool onEvent1(System*, const Rect*, const NodeState*, int, int, int) override;
    bool onEvent4(System*, const Rect*, const NodeState*, int, int, int) override;
    static TypeDescriptor* getClassType();
protected:
    void updateVisibleStart(System*, const Rect*); // 830160, name [INFERRED]
    Data* m_string;       // +08, borrowed
    FontHandle m_font;    // +0C
    int m_maxCharacters;  // +10, streamed but not enforced by these handlers
    int m_firstVisible;   // +14
    int m_cursor;         // +18
    float m_blinkTime;    // +1C
    bool m_focused;       // +20
};
} }
#endif
#endif
