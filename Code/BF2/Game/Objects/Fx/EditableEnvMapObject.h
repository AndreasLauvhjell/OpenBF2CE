// EnvMapObject.cpp is the attested world TU basename. Header placement is [INFERRED].
#ifndef GAME_OBJECTS_FX_EDITABLEENVMAPOBJECT_H
#define GAME_OBJECTS_FX_EDITABLEENVMAPOBJECT_H
#include "../Base/SimpleObject.h"

namespace dice { namespace hfe {
namespace Rend { class EnvMapObject; }
namespace world {
class EnvMapTemplate;
class EditableEnvMapObject : public SimpleObject
{
public:
    explicit EditableEnvMapObject(const EnvMapTemplate* objectTemplate);
    virtual ~EditableEnvMapObject();
    virtual void init();
    virtual void destroy(bool force);
    virtual bool makeScript(io::IStream* stream);
    virtual void handleUpdate(float deltaTime, unsigned int flags);
    virtual void handleVisualUpdate(float deltaTime, float interpolation);
    Rend::EnvMapObject* getEnvMapObject() const;
protected:
    // ELF +0x138, after SimpleObject; complete object size 0x13C.
    // Renderer-owned; destroy queues removal, while the destructor only tears down SimpleObject.
    Rend::EnvMapObject* m_envMapObject;
};
} } }
#endif
