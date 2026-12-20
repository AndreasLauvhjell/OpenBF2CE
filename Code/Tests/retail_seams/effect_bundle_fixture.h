// [TEMP] [CHOSEN, not recovered] Content-free ObjectManager environment for replay.
#pragma once
#include "../../BF2/Game/Objects/Fx/EffectBundle.h"
namespace retail_seam {
// Owns a real ObjectManager and its cullers for the lifetime of one real bundle.
// No engine module startup, renderer, sound device, files or sockets are opened.
class EffectBundleFixture
{
public:
    explicit EffectBundleFixture(const dice::hfe::world::EffectBundleTemplate* objectTemplate);
    ~EffectBundleFixture();
    dice::hfe::world::EffectBundle* get() const;
    void speed(const dice::hfe::Vec3& value, bool hasSpeed, float maxAcceleration);
    bool lastPostMessage(dice::hfe::world::IObject*& object, unsigned int& message, float& delay) const;
private:
    struct State;
    State* m_state;
    EffectBundleFixture(const EffectBundleFixture&) = delete;
    EffectBundleFixture& operator=(const EffectBundleFixture&) = delete;
};
}
