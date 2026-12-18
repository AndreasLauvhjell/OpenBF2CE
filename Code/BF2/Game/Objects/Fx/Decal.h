// Editable world decal; Decal.cpp is the attested TU and this header placement is [INFERRED].
#ifndef GAME_OBJECTS_FX_DECAL_H
#define GAME_OBJECTS_FX_DECAL_H

#include "../Object.h"

namespace dice { namespace hfe { namespace world {
class DecalTemplate;

class EditableDecal : public Object
{
public:
    explicit EditableDecal(const DecalTemplate* objectTemplate);
    virtual ~EditableDecal();
    virtual void init();
    virtual void destroy(bool force);
    virtual bool makeScript(io::IStream* stream);
    virtual void handleUpdate(float deltaTime, unsigned int flags);
    virtual void handleVisualUpdate(float deltaTime, float interpolation);
    virtual float getVisualBoundingRadius() const;
    virtual void* getDecalObject() const;

protected:
    // ELF +0x12C, immediately after Object; dedicated PE +0x144.
    // [INFERRED] Complete ELF size 0x130: no later field access or allocation site is present.
    // Renderer-owned. destroy releases it; the destructor does not release or clear it.
    void* m_decalObject;
};
} } }
#endif
