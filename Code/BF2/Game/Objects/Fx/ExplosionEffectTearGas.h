// [INFERRED] path: beside PersistentExplosionEffectManager, no __FILE__/anon-ns witness.
// Complete paired ELF/PE lifecycle and virtual methods read.
// Retail allocates only one vptr (4 bytes on x86).
#ifndef GAME_OBJECTS_FX_EXPLOSIONEFFECTTEARGAS_H
#define GAME_OBJECTS_FX_EXPLOSIONEFFECTTEARGAS_H
#include "IExplosionEffect.h"
#include "../../../Math/Vec3.h"
namespace dice { namespace hfe { namespace world {
class CExplosionEffectTearGas : public IExplosionEffect
{
public:
    CExplosionEffectTearGas(const Vec3&, const IProjectileObject*);
    // ELF 0x0812D0B0 / 0x0812D0C0: only installs the derived vptr.
    CExplosionEffectTearGas(const CExplosionEffectTearGas&);
    virtual void handleImmediateEffect(IPlayer*, const IProjectileObject*);
    virtual void handlePersistentEffect(IPlayer*);
    virtual bool updateAndCull(float);
    virtual ~CExplosionEffectTearGas();
};
#if defined(_M_IX86)
static_assert(sizeof(CExplosionEffectTearGas) == 4, "retail effect allocation");
#endif
} } }
#endif
