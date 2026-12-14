// [CHOSEN, not recovered] Key of a recorded HUD paint: equal keys mean the painter would submit the same quads.
#ifndef MENU_PAINTKEY_H
#define MENU_PAINTKEY_H

#include "Bf2ColorEffect.h"
#include "../External/BFMeme/AlphaFadeEffect.h"
#include "../External/BFMeme/BlendFuncEffect.h"
#include "../External/BFMeme/ColorEffect.h"
#include "../External/BFMeme/Effect.h"
#include "../External/BFMeme/Node.h"
#include "../External/BFMeme/TypeDescriptor.h"
#include <cstddef>
#include <string>

namespace dice { namespace meme {

// FNV-1a over raw bytes.
struct PaintKeyHash
{
    unsigned long long value;
    PaintKeyHash() : value(1469598103934665603ULL) {}
    void bytes(const void* data, std::size_t size)
    {
        const unsigned char* p = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i)
        {
            value ^= p[i];
            value *= 1099511628211ULL;
        }
    }
    template<class T> void add(const T& item) { bytes(&item, sizeof(item)); }
    void add(const std::string& text) { add(text.size()); bytes(text.data(), text.size()); }
    void add(const std::wstring& text)
    {
        add(text.size());
        bytes(text.data(), text.size() * sizeof(wchar_t));
    }
};

// Adds the effect chain to the key. False: the chain has an effect whose output does not follow from the hash.
inline bool hashRenderContext(PaintKeyHash& hash, RenderContext* context)
{
    for (const RenderContext* level = context; level; level = level->parent)
    {
        hash.add(level->effect);
        hash.add(level->field08); hash.add(level->field0c); hash.add(level->field10);
        hash.add(level->field14); hash.add(level->field18);
        Effect* const effect = level->effect;
        if (!effect) continue;
        // Only effects whose output follows from what is hashed here are cacheable: the plain
        // ones read their own fields and the context, Bf2ColorEffect also its bound values.
        // Anything else (VariableColorEffect reads Data values, MoveEffect animates) keeps the
        // retail per-frame paint; 0 means "do not cache".
        TypeDescriptor* const type = effect->getType();
        if (type == Bf2ColorEffect::getClassType())
        {
            float bound[4];
            static_cast<Bf2ColorEffect*>(effect)->sampleBindings(bound);
            hash.bytes(bound, sizeof(bound));
        }
        else if (type != Effect::getClassType() && type != ColorEffect::getClassType()
                 && type != AlphaFadeEffect::getClassType()
                 && type != BlendFuncEffect::getClassType())
        {
            return false;
        }
        if (const Color* const color = effect->getColor()) hash.add(*color);
        hash.bytes(effect, effect->getObjectSize());
    }
    return true;
}

} }

#endif
