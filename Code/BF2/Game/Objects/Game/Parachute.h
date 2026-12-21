// Player-controlled parachute with delayed disable and soldier-detachment camera tracking.
// It is also a firearm projectile template; precaching creates a temporary object without allocating network ids.
// [INFERRED] Source placement.

#ifndef GAME_OBJECTS_GAME_PARACHUTE_H     // [INFERRED] guard style
#define GAME_OBJECTS_GAME_PARACHUTE_H

#include "PlayerControlObject.h"

namespace dice {
namespace anim { class RagDoll; }                     // [TEMP] logNeck
namespace hfe {
class SimpleObjectNetworkable;
namespace world {

class ParachuteTemplate;
class Soldier;

class Parachute : public PlayerControlObject
{
public:
    // (C2) / the C1 twin: PlayerControlObject base, revector, m_refCount = 1,
    // m_freeCameraWeak = 0, then reset() - which seeds the timer/message trio.
    explicit Parachute(const ParachuteTemplate* objectTemplate);

    // own quartet, refcount +0x3BC
    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();                         // delete on the 1->0 edge
    virtual void* queryInterface(unsigned int) const;// PCO's four-interface table verbatim
    virtual ~Parachute();                            // (D1) - drops m_freeCameraWeak

    virtual void init();                             // postMessage(32, 1/3s) + PCO::init +
                                                     // the parachute-debug physics-off arm
    virtual void disableCachedObject();              // reset() + chain
    virtual void enableCachedObject();               // postMessage(32, 1/3s) + chain
    virtual void destroy(bool force);                // a pure chain, but an OWN slot in the
                                                     // ELF table; preserved as one
    virtual void handleUpdate(float dt, unsigned int flags);   // the disable countdown

    // player interaction
    virtual bool handleCollision(IObject*, const Vec3&, const Vec3&, const Vec3&,
                                 int, int, CollisionFaceInfo*, CollisionFaceInfo*);
    virtual void handleMessage(TemplateMessage, IPlayer*, bool);
    virtual bool enter(IPlayer*);
    virtual void exit();
    virtual void exitPlayer();

    virtual bool allowEnterOtherVehicle();           // true (the IPlayerControlObject
                                                     // default is false; a parachutist may grab
                                                     // a vehicle mid-air)
    // replaces AnimatedBundle::setTriggerMessage's animation-system forward - the override does
    // NOT chain. 29 B: previous <- current, current <- message.
    virtual void setTriggerMessage(int message);

    /// Detaches a dead soldier that still hangs in the harness and turns it into a ragdoll.
    /// Does nothing when the chute holds no dead soldier. [CHOSEN, not recovered] A network client
    /// calls it before destroying the chute, which would otherwise destroy the body with it.
    void releaseDeadSoldier();

    /// [CHOSEN, not recovered] A projectile moving from start to start + sweep near this chute. If it
    /// crosses the canopy surface a client shows cloth dust and the server damages the canopy.
    void handleCanopyPass(IObject* projectile, const Vec3& start, const Vec3& sweep);

    /// [CHOSEN, not recovered] 0 = whole canopy, 1 = failed. More damage means a faster sink.
    void setCanopyDamageFraction(float fraction);

private:
    // The replicator snapshots the current trigger directly (ELF +0x3C4).
    friend class ::dice::hfe::SimpleObjectNetworkable;
    // Non-virtual helpers, both TU-local in retail:
    void reset();      // timer -1.0f, both messages 0, drop + null the weak block
    void disable();    // server-only: kick the occupant, updateFlags(0, 0x102),
                       // postMessage(33, 0.1s). Reached from handleUpdate's timer expiry.
    void updateAnimationState();   // altitude/timer trigger selection + child propagation
    void detachSoldier();          // unparent, re-enable physics, ragdoll, camera trace

    // [CHOSEN, not recovered] A dead soldier in the harness.
    Soldier* getDeadSoldier();     // null for an empty chute or a living occupant
    void hangDeadSoldier(Soldier* soldier);   // unparent, ragdoll, hold the shoulders at the harness
    void logNeck(const anim::RagDoll& ragDoll, const char* state, float clearance);   // [TEMP]
    void releaseHungBody(bool landing = false);   // let go of the shoulders; landing = soften the speed
    void damageCanopy(IObject* projectile, const Vec3& point);   // server
    void applyCanopySink(float dt);               // faster sink with damage, server and rider
    void loopDeathAnimation();                    // seat "die" animation as the active trigger
    void parkPhysics();                           // a landed chute leaves the physics
    void settleOnGround(float dt);                // server lowers and tips the landed chute
    void rollDeathSpin();                         // server, at a death in the chute
    void applyDeathSpin(float dt);                // server drives the chute

    /* 0x3BC */ int   m_refCount;
    /* 0x3C0 */ float m_disableTimer;
    /* 0x3C4 */ int   m_triggerMessage;
    /* 0x3C8 */ int   m_prevTriggerMessage;
    /* 0x3CC */ int*  m_freeCameraWeak;               // raw WeakPtr<IObject>::Ctrl (+0 count/+4 target)
    // [CHOSEN, not recovered] Not part of the retail layout.
    float m_deadHangTime;                             // seconds a dead soldier has hung here
    bool  m_bodyHung;                                 // the dead soldier is a ragdoll held by the harness
    bool  m_bodyLanded;                               // hung on the joint, and the chute has landed
    int   m_landState;                                // 0 flying, 1 touched ground, 2 on the ground
    float m_touchTime;                                // seconds since an object contact, -1 none
    float m_touchHeight;                              // height of the chute at that contact
    float m_canopyDamage;                             // damage points taken (server)
    float m_canopyFraction;                           // 0 whole .. 1 failed
    bool  m_canopyFailed;
    int   m_spinDirection;                            // death spiral: 0 none, -1 or 1
    float m_spinRate;                                 // degrees per second
    float m_spinBank;                                 // degrees
    float m_spinSink;                                 // metres per second
    float m_spinTime;                                 // seconds since the spiral began
    float m_spinYaw;                                  // heading in degrees
    bool  m_deadAnim;                                 // the dead soldier sits and plays the animation
    bool  m_physicsParked;                            // physics off after landing
    float m_settleTime;                               // seconds the landed chute has been sinking
};

/// [CHOSEN, not recovered] A client received the canopy state of the parachute with this networkable id.
void clientSetParachuteCanopy(unsigned short chuteNetworkId, float damageFraction);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_PARACHUTE_H
