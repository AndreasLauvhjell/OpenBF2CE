// [INFERRED] path: see header. These empty bodies are retail behavior, not scaffolding.
#include "ExplosionEffectMolotovCocktail.h"
#include "CObjectTickManager.h"
namespace dice { namespace hfe { namespace world {
// ELF 0x0812CE10: player and zero float, inserted before the heap header (end).
// 0x0812CE36 loads that header; 0x0812CFDF..0x0812CFF4 links the new last node.
// [INFERRED] void return: no caller and eax is not materialized after list::insert.
void CObjectTickManager::add(IPlayer* player)
{
    const SObjectTick tick = {player, 0.0f};
    ticks.push_back(tick);
}
// ELF 0x0812CE60 / 0x0812CE70: out-of-line copy, only installs the derived vptr.
CExplosionEffectMolotovCocktail::CExplosionEffectMolotovCocktail(const CExplosionEffectMolotovCocktail&) = default;
// ELF 812CE90 / PE 621200: installs the vptr; neither argument is used.
// BF2.exe 0x0067CBF0 likewise only installs table 0x00908B38.
CExplosionEffectMolotovCocktail::CExplosionEffectMolotovCocktail(const Vec3&, const IProjectileObject*) {}
// ELF destructor pair / PE shared deleting destructor 620750: base destruction only.
CExplosionEffectMolotovCocktail::~CExplosionEffectMolotovCocktail() {}
// ELF 812CEE0 / PE 6211C0: returns without reading either parameter.
void CExplosionEffectMolotovCocktail::handleImmediateEffect(IPlayer*, const IProjectileObject*) {}
// ELF 812CEF0 / PE 6211D0: returns without reading the parameter.
void CExplosionEffectMolotovCocktail::handlePersistentEffect(IPlayer*) {}
// ELF 812CF00 / PE 6211E0: always false, so the manager deletes it on its next update.
bool CExplosionEffectMolotovCocktail::updateAndCull(float) { return false; }
} } }

