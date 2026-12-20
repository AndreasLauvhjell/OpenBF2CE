// Descriptor-attested menu path transitions. Source path and member names are [INFERRED].
#ifndef BFMEME_PATHNODE_H
#define BFMEME_PATHNODE_H
#include "NameNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class PathNode : public NameNode
{
public:
    PathNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool visit0x2c(System*, Stream*) override;
    bool visit0x34(System*, Stream*) override;
    bool visit0x3c(System*, Stream*) override;
    TypeDescriptor* getChildType(int) override;
    void setChild(int, Node*) override;
    void visitChildren(System*, NodeState*, const Rect*, NodeVisitor*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool update(System*, const NodeState*, const Rect*, float) override;
    NodeState* getState() override;
    // Retail +C8; the incomplete Node suffix is not extended with guessed slots.
    bool changePath(Node*, float inTime, float outTime, float activateTime,
                    float deactivateTime, bool outgoingFirst);
    // Retail +A0, reached through the existing native suffix adapter.
    bool resetTransition();
    static TypeDescriptor* getClassType();
protected:
    Node* m_requested;                 // PE +0C; borrowed, same ownership as Node::m_next
    Node* m_outgoing;                  // PE +10; borrowed
    NodeState m_activeState;           // PE +14/+18
    NodeState m_outgoingState;         // PE +1C/+20
    float m_inProgress;                // PE +24
    float m_activateRate, m_inRate;     // PE +28/+2C
    float m_outProgress;               // PE +30
    float m_deactivateRate, m_outRate;  // PE +34/+38
    bool m_outgoingFirst;              // PE +3C
};

// Descriptor-attested stack of borrowed paths; member/helper names are [INFERRED].
class StackPathNode : public PathNode
{
public:
    StackPathNode();
    ~StackPathNode() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool changePath(Node*, float, float, float, float, bool);
    // Retail virtual +CC/+D0; kept outside the incomplete native Node suffix,
    // for the same reason as +C8 below.
    bool pushPath(System*, Node*, float, float, float, float, bool);
    bool popPath(float, float, float, float, bool, int count);
    static TypeDescriptor* getClassType();
private:
    struct Entry {
        Node* node;                    // retail +00, borrowed
        Entry* next;                   // retail +04, owned
        ~Entry();
    };
    Entry* m_stack;                    // retail +40
    static void __fastcall pushEntry(System*, Entry**, Node*);
};

// [CHOSEN, not recovered] Native dispatch for retail +C8 (and direct +CC/+D0
// member calls above) while Node's intervening
// +84/+88 signatures remain unresolved. Only StackPathNode overrides PathNode here.
// [RETIRE-WHEN: node-suffix-call-frontiers] Replace with the typed virtual call
// after the complete Node suffix is established and validated.
bool changeNodePath(PathNode*, Node*, float, float, float, float, bool);
} }
#endif
#endif
