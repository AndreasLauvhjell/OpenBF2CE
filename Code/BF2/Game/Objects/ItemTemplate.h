// Selectable item identity and team/rank availability settings.
// [INFERRED] source placement.

#ifndef GAME_OBJECTS_ITEMTEMPLATE_H     // [INFERRED] guard style
#define GAME_OBJECTS_ITEMTEMPLATE_H

#include "Base/BundleTemplate.h"
#include "IItemTemplate.h"
#include "Item.h"

namespace dice {
namespace hfe {
namespace world {

class ItemTemplate : public BundleTemplate, public IItemTemplate
{
public:
    ItemTemplate();

    // All template interfaces share the item's reference count.
    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;

    // Identifies ItemTemplate independently of its BundleTemplate base.
    virtual unsigned int getClassID() const;               // +0x10
    virtual void* queryImplementation(unsigned int cid);   // +0x50
    // ELF 0x08183360 / dedicated PE 0x0058F520: creates the carryable item with this template.
    // BF2.exe 0x005F1860; bf2_w32ded.exe 0x0058F520.
    virtual IObject* createObject() const { return new Item(this); }

    virtual void setItemIndex(int itemIndex);
    virtual int getItemIndex() const;
    virtual void setItemType(int itemType);
    virtual int getItemType() const;

    // Primary tail, ELF vtable 0x08899668 +0x150..+0x164.
    virtual void setRank(int rank);
    virtual int getRank() const;
    virtual void setTeam(int team);
    virtual int getTeam();
    virtual void setTeamChange(bool enabled);
    virtual bool getTeamChange();

    // Item reads identity and availability fields directly.
    friend class Item;

protected:
    // layout, offsets 380..407. BundleTemplate occupies 0..379.
    // The IItemTemplate vptr at ELF +380 / PE +0x22C is supplied by the secondary base.
    /* 384 */ int   m_refCount3;

    /* 388 */ int   m_itemIndex;
    /* 392 */ int   m_itemType;
    /* 396 */ int   m_team;
    /* 400 */ int   m_rank;                          // rank gate - the unlock mechanism

    /* 404 */ bool  m_teamChange;
    /* 405 */ bool  _byte195;                        // [UNRESOLVED]
    /* 406 */ bool  _byte196;
    /* 407 */ bool  _byte197;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_ITEMTEMPLATE_H
