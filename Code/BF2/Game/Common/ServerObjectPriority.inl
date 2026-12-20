// [INFERRED] Source factoring of the ServerConnection.cpp arithmetic.
// ELF 08089007..0808927C: range and distance differences have non-popping
// float copies; their squares and the root remain live.
using namespace bf2x87;
const Real gx = sub(wide(view[12]), wide(objectPosition.x));
const Real gy = sub(wide(view[13]), wide(objectPosition.y));
const Real gz = sub(wide(view[14]), wide(objectPosition.z));
if (!greaterEqual(wide(rangeSq), add(mul(gz,gz),add(mul(gy,gy),mul(gx,gx)))))
    return 0.0f;

const Real dx = sub(wide(objectPosition.x),wide(view[12]));
const Real dy = sub(wide(objectPosition.y),wide(view[13]));
const Real dz = sub(wide(objectPosition.z),wide(view[14]));
const Vec3 delta = {store(dx),store(dy),store(dz)}; // FSTS 0808907B/82/89
Real distance = rootFloat(add(add(mul(dy,dy),mul(dx,dx)),mul(dz,dz))); // ELF calls 08089275
// FUCOMPI epsilon,root / FCMOVBE: equality and unordered select the root.
if (quietGreater(wide(1.1920929e-07f),distance))
    distance = wide(0.001f);
const Real inverse = div(wide(1),distance);
const Real nx = mul(wide(delta.x),inverse);
const Real ny = mul(wide(delta.y),inverse);
const Real nz = mul(wide(delta.z),inverse);
const float falloff = store(sub(wide(1),div(distance,wide(range)))); // FSTPS 080890FB
const Real dot = add(add(mul(ny,wide(view[9])),mul(nx,wide(view[8]))),mul(nz,wide(view[10])));
float cone = greaterEqual(dot,wide(fovThreshold)) ? 1.0f : 0.0f;
if (quietGreater(wide(10),distance)) cone = 1.0f;

Vec3 velocity = {0,0,0};
world::IPhysicsNode* const node = static_cast<world::IPhysicsNode*>(
    world::object_detail::LayoutAccess::physicsNode(root));
if (node) velocity = node->getPositionalSpeed();
const Real vx = wide(velocity.x), vy = wide(velocity.y), vz = wide(velocity.z);
const Real speed = div(add(add(mul(vx,vx),mul(vy,vy)),mul(vz,vz)),wide(1600));
// FCMOVNBE selects speed only for ordered speed < 1; unordered selects 1.
Real priority = add(add(wide(cone),wide(falloff)),
    quietGreater(wide(1),speed) ? speed : wide(1));
if (rawOnly) return store(priority); // FSTS 080891BA, raw return via EAX

float bonus = 0;
if (objEntry->m_object)
{
    // FSTPS 080891DC precedes the interface call; the null arm retains ST0.
    priority = wide(store(priority));
    bonus = objEntry->m_object->queryInterface(world::IID_IProjectileObject) ? 0.30000001f : 0;
}
return store(mul(add(priority,wide(bonus)),wide(networkable->m_basePriority))); // 08089215
