// [INFERRED] Placement for the inlined ELF rope collision expressions.
// Included in GrapplingHookRope.cpp's anonymous namespace on native dedicated builds.
// ELF 08178CBF..08178EBD / 081791C2..081793A1.
void reflectRopeParticle(RopeParticle& particle,Vec3& point,const Vec3& normal,
    const Vec3& velocity,float offset,float damping)
{
    using namespace response_arithmetic;
    const Vector shift=times(load(normal),wide(offset));
    stored(shift);
    const Vector moved=plus(load(point),shift);
    point=stored(moved);
    const Vec3 previous=particle.m_previousPosition;
    particle.m_previousPosition=stored(minus(moved,load(velocity)));
    const Real motion=add(add(mul(wide(velocity.x),wide(normal.x)),
        mul(wide(velocity.y),wide(normal.y))),mul(wide(velocity.z),wide(normal.z)));
    const Vector projection=times(load(normal),motion);
    stored(projection);
    const Vector projected=minus(load(point),projection);
    stored(projected);
    const Vector reflected=plus(projected,minus(projected,load(particle.m_previousPosition)));
    particle.m_position=stored(reflected);
    particle.m_previousPosition=previous;
    const Vector delta=difference(particle.m_position,previous);
    stored(delta);
    const Vector damped=times(delta,wide(damping));
    stored(damped);
    particle.m_position=stored(plus(damped,load(previous)));
}
// ELF 08178EE4..08178FBD / 081793BB..08179492: hook Y/Z friction terms spill;
// ordinary particle Y stays live. Position differences stay live for the final norm.
void applyRopeFriction(RopeParticle& particle,const Vec3& normal,float kinetic,float stationary,bool hook)
{
    using namespace response_arithmetic;
    const Vector delta=difference(particle.m_position,particle.m_previousPosition);
    stored(delta);
    const Vector friction=times(delta,wide(kinetic));
    stored(friction);
    Vector shift=times(friction,wide(normal.y));
    const Vec3 saved=stored(shift);
    if (hook) shift.y=wide(saved.y);
    shift.z=wide(saved.z);
    const Vector position=minus(load(particle.m_position),shift);
    particle.m_position=stored(position);
    const Vector motion=minus(position,load(particle.m_previousPosition));
    stored(motion);
    if (greater(wide(stationary),squaredXYZ(motion)))
        particle.m_position=particle.m_previousPosition;
}
