// World-side particle lifecycle. ParticleSystemBase.cpp is an attested TU name;
// its placement beside ParticleSystemTemplates is [INFERRED].
#ifndef GAME_OBJECTS_FX_PARTICLESYSTEMBASE_H
#define GAME_OBJECTS_FX_PARTICLESYSTEMBASE_H

#include "../Object.h"

namespace dice { namespace hfe {
namespace geom { class IParticleSystemInstance; }
namespace world {
class ParticleSystemTemplateBase;

class ParticleSystemBase : public Object
{
public:
    explicit ParticleSystemBase(const ParticleSystemTemplateBase* objectTemplate);
    virtual ~ParticleSystemBase();
    virtual void init();
    virtual void destroy(bool force);
    virtual bool makeScript(io::IStream* stream);
    virtual void handleUpdate(float deltaTime, unsigned int flags);
    virtual void handleMessage(TemplateMessage message, IPlayer* player, bool recursive);
    virtual void handleVisualUpdate(float deltaTime, float interpolation);
    virtual float getVisualBoundingRadius() const;
    // ELF final slot +0x180 in all five world subclass vtables; body 82038C0.
    virtual geom::IParticleSystemInstance* getParticleSystemInstance();

protected:
    // ELF +0x12C, immediately after Object; sizeof(ParticleSystemBase) = 0x130.
    // Renderer-owned: destroy removes it from the parent and manager, without clearing it.
    geom::IParticleSystemInstance* m_instance;
};
} } }
#endif
