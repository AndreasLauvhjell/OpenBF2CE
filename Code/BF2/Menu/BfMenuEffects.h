// Descriptor-attested menu effects. Individual source placement and member names [INFERRED].
#ifndef MENU_BFMENUEFFECTS_H
#define MENU_BFMENUEFFECTS_H
#include "../External/BFMeme/ColorEffect.h"
#include "../External/BFMeme/Node.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary 0x00936EC8 changes only Node's paint and property visitor.
class CullVariableNode : public Node
{
public:
    CullVariableNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    bool streamProperties(System*, Stream*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable; // retail +08, borrowed
    Data* m_data;     // retail +0C, borrowed
};
// Both primary tables retain ColorEffect's complete 21-slot interface.
class BfMultiplyColorEffect : public ColorEffect
{
public:
    BfMultiplyColorEffect();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_red;   // retail +14
    Data* m_green; // retail +18
    Data* m_blue;  // retail +1C
    Data* m_alpha; // retail +20
};
class BfMultiplyColorEffect2 : public ColorEffect
{
public:
    BfMultiplyColorEffect2();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_alpha; // retail +14, borrowed; absent data retains the current alpha
};
} }
#endif
#endif
