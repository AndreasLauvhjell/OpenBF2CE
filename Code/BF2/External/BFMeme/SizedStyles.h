// Path and field names [INFERRED] beside the attested BFMeme Style.cpp.
#ifndef BFMEME_SIZEDSTYLES_H
#define BFMEME_SIZEDSTYLES_H
#include "Style.h"
#if !DEDICATED
namespace dice { namespace meme {
class SizeStyle : public Style
{
public:
    SizeStyle(const char* name = nullptr, FontHandle font = 0, float size = 1.0f);
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_size; // retail +18
};
class SingleLineSizeStyle : public SizeStyle
{
public:
    SingleLineSizeStyle();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
class RowDistanceStyle : public Style
{
public:
    RowDistanceStyle();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_rowDistance; // retail +18
};
} }
#endif
#endif
