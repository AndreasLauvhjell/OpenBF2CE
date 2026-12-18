// Implementation path attested at RendDX9 10222978. Renderer object declarations
// shared with the world-side EnvMapTemplate and EditableEnvMapObject callers.
// Accessor names except getName are [INFERRED].
#ifndef BF2_REND_ENVMAPOBJECT_H
#define BF2_REND_ENVMAPOBJECT_H
#include <string>
#include "../../Math/Mat4.h"
#include <cstddef>
namespace dice { namespace hfe {
namespace world { class EditableEnvMapObject; }
namespace Rend {
struct EnvMapEntry;
class EnvMapObjectTemplate
{
public:
    explicit EnvMapObjectTemplate(const std::string& name);
    virtual const std::string& getName() const;
    virtual void setSize(float);                           // +04,101C43C0; ELF caller82025F0
    virtual float getSize() const;
    virtual void setIsStatic(bool);                        // +0C,10193820; ELF caller8202650
    virtual bool getIsStatic() const;
    virtual ~EnvMapObjectTemplate();
    void resetDefaults();                                  // PE 0x101C4330, [INFERRED] name; unreachable in 1.50
    float m_size;
    bool m_isStatic;
    unsigned char m_pad09[3];
    std::string m_name;
};
class EnvMapObject
{
public:
    explicit EnvMapObject(world::EditableEnvMapObject* owner);
    virtual void setEnabled(bool);
    virtual bool getEnabled() const;
    virtual bool update(const Mat4&,EnvMapObjectTemplate*,float); // +08,101C4180; ELF8201BA6 passes 1.0f, discarded
    virtual void clear();                                 // +0C,101C4100
    virtual unsigned int getCount() const;
    virtual void release();
    virtual ~EnvMapObject();
    bool m_enabled;                                      // +04
    unsigned char m_pad05[3];
    world::EditableEnvMapObject* m_owner;                 // +08, borrowed; stored by PE 0x101C4150
    EnvMapEntry* m_entry;                                 // +0C
    unsigned int m_value10;                               // +10,ctor1; role unresolved
    unsigned int m_count;                                 // +14
    unsigned int m_limit;                                 // +18,ctor20
};
#if defined(_M_IX86)
static_assert(offsetof(EnvMapObjectTemplate,m_name)==0x0C,"template name offset");
static_assert(sizeof(EnvMapObject)==0x1C,"101C4150 object allocation");
static_assert(offsetof(EnvMapObject,m_entry)==0x0C,"entry pointer offset");
#endif
} } }
#endif
