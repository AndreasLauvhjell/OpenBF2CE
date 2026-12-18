// Descriptor-attested effect-node classes; source path [INFERRED].
#ifndef BFMEME_STATEEFFECTNODES_H
#define BFMEME_STATEEFFECTNODES_H
#include "EffectNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// These primary tables retain Node's existing prefix and inherited suffix boundaries.
// Primary 0x0094ADC8; descriptor base type is EffectNode.
class VariableEffectNode : public EffectNode
{
public:
    VariableEffectNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_level; // +0C, borrowed, "Effect level"
};
// Primary 0x0094A510; descriptor base type is EffectNode.
class TransitionalEffectNode : public EffectNode
{
public:
    TransitionalEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A5D8; descriptor base type is EffectNode.
class TransitionalShowEffectNode : public EffectNode
{
public:
    TransitionalShowEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A6A0; descriptor base type is EffectNode.
class TransitionalHideEffectNode : public EffectNode
{
public:
    TransitionalHideEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A768; descriptor base type is EffectNode.
class NormalToFocusEffectNode : public EffectNode
{
public:
    NormalToFocusEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A830; descriptor base type is EffectNode.
class FocusEffectNode : public EffectNode
{
public:
    FocusEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A8F8; descriptor base type is EffectNode.
class NotFocusEffectNode : public EffectNode
{
public:
    NotFocusEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094A9C0; descriptor base type is NormalToFocusEffectNode.
class ExtendedNormalToFocusEffectNode : public NormalToFocusEffectNode
{
public:
    ExtendedNormalToFocusEffectNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_min; // +0C, "Min value"
    float m_max; // +10, "Max value"
};
// Primary 0x0094AA88; descriptor base type is EffectNode.
class FocusToPressedEffectNode : public EffectNode
{
public:
    FocusToPressedEffectNode();
    TypeDescriptor* getType() override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
// Primary 0x0094AB50; descriptor base type is FocusToPressedEffectNode.
class ExtendedFocusToPressedEffectNode : public FocusToPressedEffectNode
{
public:
    ExtendedFocusToPressedEffectNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void paint(System*, const NodeState*, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_min; // +0C, "Min value"
    float m_max; // +10, "Max value"
};
} }
#endif
#endif
