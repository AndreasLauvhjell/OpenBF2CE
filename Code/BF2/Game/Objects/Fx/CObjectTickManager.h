// [INFERRED] header placement; add is emitted beside ExplosionEffectMolotovCocktail.cpp.
#ifndef BF2_COBJECTTICKMANAGER_H
#define BF2_COBJECTTICKMANAGER_H
#include <list>
namespace dice { namespace hfe { namespace world {
class IPlayer;
class CObjectTickManager
{
public:
    struct SObjectTick
    {
        IPlayer* player;
        // ELF 0x0812CE2E/33 writes zero through eax, as for UPDATE::time at 0x0824D811.
        // [INFERRED] float spelling from that constant-load idiom; field name is unknown.
        float tick;
    };
    void add(IPlayer* player);
    // ELF 0x0812CE36/0x0812CE3C uses the receiver itself as std::list.
    // [INFERRED] member ownership/name rather than inheritance; no other member exists.
    std::list<SObjectTick> ticks;
};
} } }
#endif
