// [TEMP] [CHOSEN, not recovered] Content-free node-list ownership for real physics nodes.
#pragma once
#include "../../BF2/Physics/PhysicsNodeManager.h"

namespace dice { namespace hfe { namespace world {
extern PhysicsNodeManager* physicsNodeManager;
} } }

namespace retail_seam {
// Construct before nodes and destroy after them, as in ProjectileLifetimeFixture.
class PhysicsNodeFixture
{
    dice::hfe::world::PhysicsNodeManager* previous;
    dice::hfe::world::PhysicsNodeManager nodes;
public:
    PhysicsNodeFixture() : previous(dice::hfe::world::physicsNodeManager)
    { dice::hfe::world::physicsNodeManager = &nodes; }
    ~PhysicsNodeFixture() { dice::hfe::world::physicsNodeManager = previous; }
    PhysicsNodeFixture(const PhysicsNodeFixture&) = delete;
    PhysicsNodeFixture& operator=(const PhysicsNodeFixture&) = delete;
};
}
