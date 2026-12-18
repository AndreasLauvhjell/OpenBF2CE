// Path and field names [INFERRED] beside the BFMeme ColorEffect family.
#ifndef BFMEME_VERTEXCOLOREFFECT_H
#define BFMEME_VERTEXCOLOREFFECT_H
#include "Effect.h"
#include "Quad.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete inherited 21-slot tables 0x0094DE58 and 0x0094DED8.
class VertexColorEffect : public Effect
{
public:
    VertexColorEffect();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Color m_colors[4]; // +04..+40; top left, top right, bottom right, bottom left
};
class MultiplyVertexColorEffect : public VertexColorEffect
{
public:
    TypeDescriptor* getType() override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
