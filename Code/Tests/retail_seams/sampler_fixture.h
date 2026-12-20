// [TEMP] [CHOSEN, not recovered] Content-free access to real sampler objects.
#pragma once
#include "../../BF2/Core/Random.h"
#include "../../BF2/Math/Vec3.h"
namespace dice { namespace hfe {
class IGame;
namespace world {
class FireComp;
class FireCompTemplate;
class GenericFireArm;
class GenericFireArmTemplate;
class IObject;
class IPlayer;
class GenericProjectile;
class GenericProjectileTemplate;
class Particle;
class IPhysicsNode;
class MaterialManager;
class SoldierBasedRecoilComp;
} } }
namespace retail_seam {
// Each fixture owns its ObjectManager environment and restores previous globals.
// Construct sequentially; these fixtures, like the retail generators, are not thread-safe.
class FireDelayFixture
{
public:
    FireDelayFixture(int ownerSeed, const dice::hfe::RandomDistribution& distribution);
    ~FireDelayFixture();
    dice::hfe::world::FireComp* get() const;
    void inputs(int ownerSeed, const dice::hfe::RandomDistribution& distribution);
    unsigned int randomState() const;
    dice::hfe::world::GenericFireArm* owner() const;
    dice::hfe::world::GenericFireArmTemplate* ownerTemplate() const;
    dice::hfe::world::FireCompTemplate* componentTemplate() const;
    // Return a borrowed player from the fixture weapon's real getPlayer slot.
    void playerAnswer(dice::hfe::world::IPlayer*);
private:
    struct State;
    State* m_state;
    FireDelayFixture(const FireDelayFixture&) = delete;
    FireDelayFixture& operator=(const FireDelayFixture&) = delete;
};
class ProjectileLifetimeFixture
{
public:
    ProjectileLifetimeFixture(float launchTime, const dice::hfe::RandomDistribution& distribution);
    ~ProjectileLifetimeFixture();
    dice::hfe::world::GenericProjectile* get() const;
    // Also supplies a real point node and material 0 for ricochet/penetration
    // components. Pass get() to makeRicochet/makePenetrate; set WorldPref
    // tick to control their tick % 1023 seed.
    dice::hfe::world::IPhysicsNode* physics() const;
    dice::hfe::world::MaterialManager* materials() const;
    dice::hfe::world::GenericProjectileTemplate* objectTemplate() const;
    // Observe the arguments before the real queue insertion and node clamp/snap.
    bool lastPostMessage(dice::hfe::world::IObject*& object, unsigned int& message, float& delay) const;
    bool lastSpeedArgument(dice::hfe::Vec3& value) const;
    bool lastRotationArgument(dice::hfe::Vec3& value) const;
    void resetSpeedArguments();
    unsigned int speedArgumentCount() const;
    void inputs(float launchTime, const dice::hfe::RandomDistribution& distribution);
    // Optional borrowed answers for the inspected position/material query sequence.
    void positionAnswers(const dice::hfe::Vec3& (*position)(void*), int (*material)(void*), void* context);
private:
    struct State;
    State* m_state;
    ProjectileLifetimeFixture(const ProjectileLifetimeFixture&) = delete;
    ProjectileLifetimeFixture& operator=(const ProjectileLifetimeFixture&) = delete;
};
class ParticleLifetimeFixture
{
public:
    // Other distributions remain the real template defaults. Set Rand.m_seed
    // before construction to control the process-global generator.
    explicit ParticleLifetimeFixture(const dice::hfe::RandomDistribution& distribution);
    ~ParticleLifetimeFixture();
    dice::hfe::world::Particle* get() const;
    float lifetime() const;
private:
    struct State;
    State* m_state;
    ParticleLifetimeFixture(const ParticleLifetimeFixture&) = delete;
    ParticleLifetimeFixture& operator=(const ParticleLifetimeFixture&) = delete;
};
// Construct a real SoldierBasedRecoilComp from its public template constructor.
// source supplies getCurrentInputIndex() (the seed); template setters supply
// both distributions/hasRecoilForce/zoomModifier. This calls the private body,
// bypassing the unrelated shot-history interpolation in getPitch/YawRecoil.
// source may be null only when the template disables random recoil force.
void calculateRecoil(dice::hfe::world::SoldierBasedRecoilComp& object, dice::hfe::IGame* source, bool zoomed);
void recoilSamples(const dice::hfe::world::SoldierBasedRecoilComp& object, float& pitch, float& yaw);
}
