#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../../Platform/NumericPolicyCheck.h"
#endif

// Client-instantiated physics debris; original source path is attested and also holds ParticleTemplate.
// [PLATFORM] Follows client relative-sign draw order and unguarded collision-mesh access.
// Geometry setup is client-only. Preserve NaN lifetime handling and fatal checks for invalid lifetime,
// unsupported light-source attachment, rejected mesh attachment and invalid geometry part.

#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
#include "../../../Platform/X87Compat.h" // [CHOSEN, not recovered] x87 conversion results, including invalid inputs.
#endif
#include "../../../Geom/IScaleable.h"
#include "Particle.h"
#include "../../../Core/RandomSample.h"
#include "DroppedGear.h"                           // falling weapon and headwear rules
#include "ParticleTemplate.h"
#include "Emitter.h"                               // fx2_emitter's world::Emitter (playParticleCollisionSound)
#include "../ObjectLayoutAccess.h"                 // the falling weapon's collision mesh
#include "../GeometryPartAccess.h"                 // geometry_part::count / setTransform / slot
#include "../../IGameLogic.h"                      // gameLogic->playCollisionEffect (+0x110)
#include "../../Main/Game.h"                       // isDedicated() - the falling weapon rest
#include "../../../Physics/IResponsePhysics.h"     // setEnabled - the falling weapon rest
#include "../../../Physics/HeightmapCluster.h"     // the terrain height under a dropped object
#include "../../../Core/TempFallWeaponLog.h"       // [TEMP] falling weapon log
#include "../../../Core/ClassManager.h"
#include "../../../Core/ConsoleObjectMacro.h"      // openbf2.drop.*
#include "../../../Core/Debug.h"
#include "../../../Core/Ids.h"
#include "../../../Core/Random.h"                  // Rand, RandomDistribution
#include "../../../Core/System.h"                  // WorldPref::getTickCount (head impact ticks)
#include "../../../Core/TempHelmetLog.h"           // [TEMP] helmet drop log
#include "../../../Geom/GeometryInstanceData.h"    // the two opacity factors + setOpacity
#include "../../../Physics/CollisionManager.h"     // ICollisionManager::getCollisionMeshPart
#include "../../../Physics/ICollisionMesh.h"       // ICollisionMesh::createMaterialMapping
#include "../../../Physics/IPhysicsNode.h"         // setGravityModifier (+0xF8) / setDrag (+0xC0)
#include "../../../Scene/Object/ObjectManager.h"   // objectManager: postMessage, the id registry
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include <cmath>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <cctype>
#include <string>
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

namespace dice {
namespace hfe {

extern ClassManager* classManager;                 // declared per TU, as SimpleObject.cpp does
#if !DEDICATED
// Game/Main/BF2Render.cpp defines it at exactly this scope (BF2.exe ds:0x9A5578), published after
// RendDX9's initDll. Declared here, as SimpleObject.cpp declares it, rather than through the
// client-side BF2ClientSeams.h, because this translation unit is shared by both images.
extern IBase* g_geometryTemplateManager;
#endif

namespace world {

#if !DEDICATED
extern IBase* heightmapCluster;                    // Core/Globals.cpp
#endif

int Particle::mNoParticlesDebug = 0;

#if !DEDICATED
namespace {

float s_droppedWeaponTime = 15.0f;                          // openbf2.drop.weaponTime
float s_headwearSpin = 8.0f;                                // openbf2.drop.headwearSpin
float s_headwearSpinYaw = 6.0f;                             // openbf2.drop.headwearSpinYaw
float s_headwearSpinMax = 20.0f;                            // openbf2.drop.headwearSpinMax
int s_parachuteWeaponDrop = 1;                              // openbf2.drop.parachuteWeaponDropOnDeath
int s_parachuteHeadwearDrop = 1;                            // openbf2.drop.parachuteHeadwearDropOnDeath
float s_hatFloatHeight = -0.01f;                            // openbf2.drop.hatFloatHeight
int s_gearFullCollision = 1;                                // openbf2.drop.fullCollision
int s_gearSettleDamping = 1;                                // openbf2.drop.settleDamping
float s_weaponSpinDamping = 4.0f;                           // openbf2.drop.settleSpinDamping, per second
float s_weaponSlideDamping = 3.0f;                          // openbf2.drop.settleSlideDamping, per second
int s_gearObjectRest = 1;                                   // openbf2.drop.objectRest
float s_objectRestSeconds = 1.0f;                           // openbf2.drop.objectRestSeconds
float s_objectRestMove = 0.1f;                              // openbf2.drop.objectRestMove, metres
int s_headwearRest = 1;                                     // openbf2.drop.headwearRest
int s_weaponOnDeath = 1;                                    // openbf2.drop.weaponOnDeath
int s_headwearOnDeath = 1;                                  // openbf2.drop.headwearOnDeath
int s_kitGhostOn = 1;                                       // openbf2.drop.kitGhost
int s_removeOnKitTake = 1;                                  // openbf2.drop.removeOnKitTake
int s_removeHeadwearOnKitTake = 1;                          // openbf2.drop.removeHeadwearOnKitTake
struct KitGear                                              // what the body of a dropped kit left; 0 = nothing
{
    unsigned int soldier;
    unsigned int weapon;
    unsigned int headwear;
};
std::map<unsigned int, KitGear> s_kitGear;                  // dropped kit id -> the gear of its body
int s_restFlat = 1;                                         // openbf2.drop.restFlat (0, 1, 2)
float s_sleepMaxTurn = 0.0f;                                // openbf2.drop.sleepMaxTurn, degrees; 0 = off
int s_restBlendByAngle = 1;                                 // openbf2.drop.restBlendByAngle
float s_restBlendSeconds = 0.3f;                            // openbf2.drop.restBlendSeconds
int s_bipodStand = 1;                                       // openbf2.drop.bipodStand
// openbf2.drop.bipodWeapons: the weapons that can rest standing on bipod and stock (those with bipod data).
std::string s_bipodWeapons = "chlmg_type95,eurif_hk21,rulmg_pkm,rulmg_rpk74,sasrif_mg36,uslmg_m249saw,"
                             "chsni_type88,gbrif_l96a1,usrif_m24,ussni_m82a1,ussni_m95_barret";
std::set<unsigned int> s_bipodDrop;                         // falling weapons of such a weapon
std::set<unsigned int> s_weaponLanded;                      // falling weapons that have touched down

struct HeadImpact
{
    Vec3 point;
    int  tick;                                              // WorldPref tick, 30 per second
};
std::map<unsigned int, HeadImpact> s_headImpact;            // root object id -> last local head impact
const int kHeadImpactTicks = 45;                            // 1.5 s at 30 Hz
std::set<unsigned int> s_heldHeadwear;                      // object ids of headwear that does not expire

struct GearContact
{
    float age;                                              // the particle's age at its last contact
    Vec3  normal;                                           // that contact's surface normal
};
std::map<unsigned int, GearContact> s_gearContact;          // dropped gear: object id -> last contact
struct GearStill
{
    Vec3  at;                                               // where the gear was when it was last seen to move
    float age;                                              // the particle's age then
};
std::map<unsigned int, GearStill> s_gearStill;              // dropped gear: object id -> where it holds still

// True once the object has stayed within openbf2.drop.objectRestMove of one spot for objectRestSeconds. A
// larger move starts the count again at the new spot.
bool gearHeldStill(unsigned int objectId, const Vec3& here, float age)
{
    const std::map<unsigned int, GearStill>::const_iterator still = s_gearStill.find(objectId);
    if (still != s_gearStill.end())
    {
        const float x = here.x - still->second.at.x;
        const float y = here.y - still->second.at.y;
        const float z = here.z - still->second.at.z;
        if (x * x + y * y + z * z <= s_objectRestMove * s_objectRestMove)
            return age - still->second.age >= s_objectRestSeconds;
    }
    const GearStill spot = { here, age };
    s_gearStill[objectId] = spot;
    return false;
}
std::map<unsigned int, int> s_hatSide;                      // soft hat: object id -> +1 crown up, -1 crown down
std::map<unsigned int, float> s_gearGrounded;               // object id -> age at first ground or object contact
std::map<unsigned int, float> s_hatInWater;                 // soft hat: object id -> age when it reached water
const float kClothFloatSeconds = 2.0f;                      // a hat on water lies still after this

const float kGearFreeSeconds = 5.0f;                        // nothing rests earlier
const float kWeaponLaySeconds = 7.0f;                       // a weapon is laid flat at the latest now
const float kGearSunkMetres = 0.5f;                         // a deeper step through the terrain rests at once
const float kWeaponFlatEnough = 0.978f;                     // cosine of 12 degrees: flat enough to rest early
const float kClothFreeSeconds = 0.6f;                       // soft hats: the shot flip and first bounce are free
const float kClothLaySeconds = 2.0f;                        // soft hats lie still at the latest now
const float kClothFlatEnough = 0.94f;                       // cosine of 20 degrees
const float kClothSpinDamping = 8.0f;                       // per second, while a soft hat touches something
const float kClothSlideDamping = 3.0f;

// [CHOSEN, not recovered] Soft hats (boonie, cap, beret, beanie). Their collision mesh is the stock helmet's,
// squeezed into the hat's bounding box: a round shape that keeps rolling. They get a shorter rest rule.
bool isClothHeadwearName(const std::string& templateName)
{
    static const char* const kSoft[] = { "boonie", "_cap", "beret", "beanie" };
    for (size_t i = 0; i < sizeof(kSoft) / sizeof(kSoft[0]); ++i)
        if (templateName.find(kSoft[i]) != std::string::npos)
            return true;
    return templateName == "ch_helmet_medic";               // the Chinese medic wears a boonie hat
}

bool isDroppedGear(unsigned int objectId, const std::string& templateName)
{
    return templateName == "fallingWeapon" || s_heldHeadwear.count(objectId) != 0;
}

float dotProduct(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 scaled(const Vec3& v, float s)
{
    const Vec3 out = { v.x * s, v.y * s, v.z * s };
    return out;
}

Vec3 crossProduct(const Vec3& a, const Vec3& b)
{
    const Vec3 out = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
    return out;
}

// A point in the frame of `transform` (rows are the axes, the last row the position).
Vec3 toWorld(const Mat4& transform, const Vec3& v)
{
    const float* const m = transform.m;
    const Vec3 out = { v.x * m[0] + v.y * m[4] + v.z * m[8] + m[12],
                       v.x * m[1] + v.y * m[5] + v.z * m[9] + m[13],
                       v.x * m[2] + v.y * m[6] + v.z * m[10] + m[14] };
    return out;
}

// How far the mesh stays above the terrain (negative: some of it is under) and its lowest height.
struct GroundFit
{
    float clearance;
    float lowest;
};

GroundFit fitToGround(IHeightmapCluster* terrain, const Mat4& transform, const Vec3* vertices, unsigned int count)
{
    GroundFit fit = { 1e9f, 1e9f };
    for (unsigned int i = 0; i < count; ++i)
    {
        const Vec3 at = toWorld(transform, vertices[i]);
        const float clearance = at.y - terrain->getHeightInWorldCoords(at.x, at.z);
        if (clearance < fit.clearance)
            fit.clearance = clearance;
        if (at.y < fit.lowest)
            fit.lowest = at.y;
    }
    return fit;
}

// The side a mesh lies on best: the world direction of its thinnest local axis, turned to the side of `up`.
Vec3 flatSideDirection(const Mat4& transform, const Vec3* vertices, unsigned int count, Vec3& centre,
                       const Vec3& up, int forcedAxis = -1, int forcedSign = 0)
{
    Vec3 low = vertices[0];
    Vec3 high = vertices[0];
    for (unsigned int i = 1; i < count; ++i)
    {
        const Vec3& v = vertices[i];
        if (v.x < low.x) low.x = v.x;
        if (v.y < low.y) low.y = v.y;
        if (v.z < low.z) low.z = v.z;
        if (v.x > high.x) high.x = v.x;
        if (v.y > high.y) high.y = v.y;
        if (v.z > high.z) high.z = v.z;
    }
    const Vec3 middle = { (low.x + high.x) * 0.5f, (low.y + high.y) * 0.5f, (low.z + high.z) * 0.5f };
    centre = toWorld(transform, middle);
    const float size[3] = { high.x - low.x, high.y - low.y, high.z - low.z };
    int axis = size[1] < size[0] ? 1 : 0;
    if (size[2] < size[axis])
        axis = 2;
    if (forcedAxis >= 0)                                    // a hat lies on its crown or its opening, not on edge
        axis = forcedAxis;
    Vec3 side = { transform.m[4 * axis], transform.m[4 * axis + 1], transform.m[4 * axis + 2] };
    const float length = sqrtf(dotProduct(side, side));
    if (length > 0.0001f)
        side = scaled(side, 1.0f / length);
    if (forcedSign)                                         // a side chosen earlier, even if it now faces down
        return forcedSign < 0 ? scaled(side, -1.0f) : side;
    return dotProduct(side, up) < 0.0f ? scaled(side, -1.0f) : side;
}

// [CHOSEN, not recovered] The world direction that points up when a weapon mesh stands on its bipod and stock.
// In the side view (length z, height y) it rests on the edge of its lower convex hull that lies under its
// middle: the bipod feet and the stock, or a magazine that reaches below that line.
// With `upper` it is the upper edge instead: the weapon lies upside down on its sights.
bool bipodUpDirection(const Mat4& transform, const Vec3* vertices, unsigned int count, Vec3& out,
                      bool upper = false)
{
    std::vector<std::pair<float, float> > points;               // (z, y)
    for (unsigned int i = 0; i < count; ++i)
        points.push_back(std::make_pair(vertices[i].z, upper ? -vertices[i].y : vertices[i].y));
    std::sort(points.begin(), points.end());
    std::vector<std::pair<float, float> > hull;
    for (unsigned int i = 0; i < points.size(); ++i)
    {
        while (hull.size() > 1
               && (hull.back().first - hull[hull.size() - 2].first) * (points[i].second - hull[hull.size() - 2].second)
                      - (hull.back().second - hull[hull.size() - 2].second)
                            * (points[i].first - hull[hull.size() - 2].first) <= 0.0f)
            hull.pop_back();
        hull.push_back(points[i]);
    }
    if (hull.size() < 2)
        return false;
    const float middle = (points.front().first + points.back().first) * 0.5f;
    unsigned int edge = 0;
    while (edge + 2 < hull.size() && hull[edge + 1].first < middle)
        ++edge;
    const float dz = hull[edge + 1].first - hull[edge].first;
    const float dy = hull[edge + 1].second - hull[edge].second;
    const float length = sqrtf(dz * dz + dy * dy);
    if (length < 0.05f)
        return false;
    const float localY = upper ? -dz / length : dz / length;    // the edge normal, pointing up through the weapon
    const float localZ = -dy / length;
    out.x = localY * transform.m[4] + localZ * transform.m[8];
    out.y = localY * transform.m[5] + localZ * transform.m[9];
    out.z = localY * transform.m[6] + localZ * transform.m[10];
    const float world = sqrtf(dotProduct(out, out));
    if (world < 0.0001f)
        return false;
    out = scaled(out, 1.0f / world);
    return true;
}

// Turns `transform` about `pivot` by the shortest rotation that takes the unit vector `from` to `to`.
Mat4 turnedAbout(const Mat4& transform, const Vec3& pivot, const Vec3& from, const Vec3& to)
{
    const Vec3 normal = crossProduct(from, to);
    const float sine = sqrtf(dotProduct(normal, normal));
    if (sine < 0.0001f)
        return transform;
    const Vec3 axis = scaled(normal, 1.0f / sine);
    const float cosine = dotProduct(from, to);
    Mat4 out = transform;
    for (int row = 0; row < 4; ++row)
    {
        Vec3 v = { transform.m[4 * row], transform.m[4 * row + 1], transform.m[4 * row + 2] };
        if (row == 3)
        {
            v.x -= pivot.x;
            v.y -= pivot.y;
            v.z -= pivot.z;
        }
        const Vec3 side = crossProduct(axis, v);
        const float along = dotProduct(axis, v) * (1.0f - cosine);
        Vec3 r = { v.x * cosine + side.x * sine + axis.x * along,
                   v.y * cosine + side.y * sine + axis.y * along,
                   v.z * cosine + side.z * sine + axis.z * along };
        if (row == 3)
        {
            r.x += pivot.x;
            r.y += pivot.y;
            r.z += pivot.z;
        }
        out.m[4 * row] = r.x;
        out.m[4 * row + 1] = r.y;
        out.m[4 * row + 2] = r.z;
    }
    return out;
}

// [CHOSEN, not recovered] The direction of the weapon's own mesh that points up when it rests. The nearest of its
// sides; with openbf2.drop.bipodStand a bipod weapon may stand on bipod and stock; with openbf2.drop.restFlat 2
// every weapon may also lie on its underside edge or its top edge, so no turn is larger than about 45 degrees.
Vec3 weaponRestSide(const Mat4& transform, const Vec3* vertices, unsigned int count, Vec3& centre, const Vec3& up,
                    bool bipod)
{
    Vec3 side = flatSideDirection(transform, vertices, count, centre, up);
    Vec3 other;
    if ((bipod ? s_bipodStand != 0 : s_restFlat == 2) && bipodUpDirection(transform, vertices, count, other)
        && ((bipod && s_bipodStand == 2) || dotProduct(other, up) > dotProduct(side, up)))
        side = other;
    if (s_restFlat == 2 && bipodUpDirection(transform, vertices, count, other, true)
        && dotProduct(other, up) > dotProduct(side, up))
        side = other;
    return side;
}

// [CHOSEN, not recovered] A resting object turns into its pose over openbf2.drop.restBlendSeconds.
struct RestBlend
{
    Mat4 before;
    Vec3 centre;
    Vec3 from;                                              // the side of the mesh that goes to `to`
    Vec3 to;
    float shift;                                            // height change
    float elapsed;
    float seconds;
};
std::map<unsigned int, RestBlend> s_restBlend;

Mat4 blendedPose(const RestBlend& blend, float part)
{
    const float smooth = part * part * (3.0f - 2.0f * part);
    Vec3 way = { blend.from.x + (blend.to.x - blend.from.x) * smooth,
                 blend.from.y + (blend.to.y - blend.from.y) * smooth,
                 blend.from.z + (blend.to.z - blend.from.z) * smooth };
    const float length = sqrtf(dotProduct(way, way));
    Mat4 pose = blend.before;
    if (length > 0.0001f)
        pose = turnedAbout(blend.before, blend.centre, blend.from, scaled(way, 1.0f / length));
    pose.m[13] += blend.shift * smooth;
    return pose;
}

// [TEMP] [RETIRE-WHEN: falling-weapon-verified] How each dropped weapon type falls and settles.
struct TempSettle
{
    std::string weapon;
    Vec3 start;                                             // world height of the local x, y and z axes
    float startY;
    float firstContact;                                     // age, -1 = none yet
    float maxFall;                                          // fastest downward speed, m/s
    int updates;
};
std::map<unsigned int, TempSettle> s_tempSettle;

// A soldier (a corpse or a living one) or a parachute, or a part of one.
bool isBodyOrParachute(IObject* object)
{
    for (; object; object = object->getParent())
    {
        const unsigned int cid = object->getTemplate()->getClassID();
        if (cid == CID_SoldierTemplate || cid == CID_ParachuteTemplate)
            return true;
    }
    return false;
}

} // anonymous namespace

float droppedWeaponTime() { return s_droppedWeaponTime; }

void setDroppedWeaponTime(float seconds) {
    s_droppedWeaponTime = seconds >= 1.0f ? seconds : 1.0f;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.weaponTime value=%g", static_cast<double>(droppedWeaponTime()));
}

float droppedHeadwearSpin() { return s_headwearSpin; }
void  setDroppedHeadwearSpin(float value) {
    s_headwearSpin = value > 0.0f ? value : 0.0f;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.headwearSpin value=%g", static_cast<double>(droppedHeadwearSpin()));
}
float droppedHeadwearSpinYaw() { return s_headwearSpinYaw; }
void  setDroppedHeadwearSpinYaw(float value) {
    s_headwearSpinYaw = value > 0.0f ? value : 0.0f;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.headwearSpinYaw value=%g", static_cast<double>(droppedHeadwearSpinYaw()));
}
float droppedHeadwearSpinMax() { return s_headwearSpinMax; }
void  setDroppedHeadwearSpinMax(float value) {
    s_headwearSpinMax = value > 1.0f ? value : 1.0f;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.headwearSpinMax value=%g", static_cast<double>(droppedHeadwearSpinMax()));
}
int   parachuteWeaponDropOnDeath() { return s_parachuteWeaponDrop; }
void  setParachuteWeaponDropOnDeath(int value) {
    s_parachuteWeaponDrop = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.parachuteWeaponDropOnDeath value=%g", static_cast<double>(parachuteWeaponDropOnDeath()));
}
int   parachuteHeadwearDropOnDeath() { return s_parachuteHeadwearDrop; }
void  setParachuteHeadwearDropOnDeath(int value) {
    s_parachuteHeadwearDrop = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.parachuteHeadwearDropOnDeath value=%g", static_cast<double>(parachuteHeadwearDropOnDeath()));
}
float droppedHatFloatHeight() { return s_hatFloatHeight; }
void  setDroppedHatFloatHeight(float value)
{
    s_hatFloatHeight = value < -0.5f ? -0.5f : (value > 0.5f ? 0.5f : value);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.hatFloatHeight value=%g", static_cast<double>(droppedHatFloatHeight()));
}
int   droppedGearFullCollision() { return s_gearFullCollision; }
void  setDroppedGearFullCollision(int value) {
    s_gearFullCollision = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.fullCollision value=%g", static_cast<double>(droppedGearFullCollision()));
}
int   droppedGearSettleDamping() { return s_gearSettleDamping; }
void  setDroppedGearSettleDamping(int value) {
    s_gearSettleDamping = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.settleDamping value=%g", static_cast<double>(droppedGearSettleDamping()));
}
namespace {
float limited(float value, float low, float high) { return value < low ? low : (value > high ? high : value); }
}
float droppedWeaponSpinDamping() { return s_weaponSpinDamping; }
void  setDroppedWeaponSpinDamping(float value) {
    s_weaponSpinDamping = limited(value, 0.0f, 50.0f);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.settleSpinDamping value=%g", static_cast<double>(droppedWeaponSpinDamping()));
}
float droppedWeaponSlideDamping() { return s_weaponSlideDamping; }
void  setDroppedWeaponSlideDamping(float value) {
    s_weaponSlideDamping = limited(value, 0.0f, 50.0f);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.settleSlideDamping value=%g", static_cast<double>(droppedWeaponSlideDamping()));
}
int   droppedGearObjectRest() { return s_gearObjectRest; }
void  setDroppedGearObjectRest(int value) {
    s_gearObjectRest = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.objectRest value=%g", static_cast<double>(droppedGearObjectRest()));
}
float droppedGearObjectRestSeconds() { return s_objectRestSeconds; }
void  setDroppedGearObjectRestSeconds(float value) {
    s_objectRestSeconds = limited(value, 0.1f, 10.0f);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.objectRestSeconds value=%g", static_cast<double>(droppedGearObjectRestSeconds()));
}
float droppedGearObjectRestMove() { return s_objectRestMove; }
void  setDroppedGearObjectRestMove(float value) {
    s_objectRestMove = limited(value, 0.005f, 1.0f);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.objectRestMove value=%g", static_cast<double>(droppedGearObjectRestMove()));
}
int   droppedHeadwearRest() { return s_headwearRest; }
void  setDroppedHeadwearRest(int value) {
    s_headwearRest = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.headwearRest value=%g", static_cast<double>(droppedHeadwearRest()));
}
int   droppedWeaponOnDeath() { return s_weaponOnDeath; }
void  setDroppedWeaponOnDeath(int value) {
    s_weaponOnDeath = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.weaponOnDeath value=%g", static_cast<double>(droppedWeaponOnDeath()));
}
int   droppedHeadwearOnDeath() { return s_headwearOnDeath; }
void  setDroppedHeadwearOnDeath(int value) {
    s_headwearOnDeath = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.headwearOnDeath value=%g", static_cast<double>(droppedHeadwearOnDeath()));
}
int   droppedWeaponRemoveOnKitTake() { return s_removeOnKitTake; }
void  setDroppedWeaponRemoveOnKitTake(int value) {
    s_removeOnKitTake = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.removeOnKitTake value=%d", s_removeOnKitTake);
}
int   droppedHeadwearRemoveOnKitTake() { return s_removeHeadwearOnKitTake; }
void  setDroppedHeadwearRemoveOnKitTake(int value) {
    s_removeHeadwearOnKitTake = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.removeHeadwearOnKitTake value=%d", s_removeHeadwearOnKitTake);
}
void noteKitGear(unsigned int kitObjectId, unsigned int soldierObjectId, unsigned int weaponObjectId,
                 unsigned int headwearObjectId)
{
    const KitGear gear = { soldierObjectId, weaponObjectId, headwearObjectId };
    s_kitGear[kitObjectId] = gear;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("kit-gear note kit=%u soldier=%u falling=%u headwear=%u", kitObjectId,
                              soldierObjectId, weaponObjectId, headwearObjectId);
}
void forgetKitGear(unsigned int kitObjectId) { s_kitGear.erase(kitObjectId); }
namespace {
// True when the object with this id was removed. Held headwear is checked by id, as its template names vary.
bool removeGear(unsigned int objectId, bool weapon)
{
    IObject* const object = objectId ? objectManager->getObjectFromGrid(objectId) : 0;
    if (!object || !(weapon ? object->getTemplate()->getName() == "fallingWeapon"
                            : s_heldHeadwear.count(objectId) != 0))
        return false;
    object->destroy(true);
    return true;
}
}
void takeKitGear(unsigned int kitObjectId)
{
    const std::map<unsigned int, KitGear>::iterator it = s_kitGear.find(kitObjectId);
    if (it == s_kitGear.end())
        return;
    const KitGear gear = it->second;
    s_kitGear.erase(it);
    const bool weapon = s_removeOnKitTake && removeGear(gear.weapon, true);
    const bool headwear = s_removeHeadwearOnKitTake && removeGear(gear.headwear, false);
    // The body still holds the ids, and ids are reused: its revive must not destroy a later object.
    if (weapon)
        forgetSoldierDroppedGear(gear.soldier, gear.weapon);
    if (headwear)
        forgetSoldierDroppedGear(gear.soldier, gear.headwear);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("kit-gear take kit=%u falling=%u headwear=%u removedWeapon=%d removedHeadwear=%d",
                              kitObjectId, gear.weapon, gear.headwear, weapon ? 1 : 0, headwear ? 1 : 0);
}
float droppedGearRestBlendSeconds() { return s_restBlendSeconds; }
void  setDroppedGearRestBlendSeconds(float value) {
    s_restBlendSeconds = value < 0.0f ? 0.0f : (value > 3.0f ? 3.0f : value);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.restBlendSeconds value=%g",
                              static_cast<double>(s_restBlendSeconds));
}
float droppedGearSleepMaxTurn() { return s_sleepMaxTurn; }
void  setDroppedGearSleepMaxTurn(float value) {
    s_sleepMaxTurn = value < 0.0f ? 0.0f : (value > 90.0f ? 90.0f : value);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.sleepMaxTurn value=%g", static_cast<double>(s_sleepMaxTurn));
}
int   droppedGearRestBlendByAngle() { return s_restBlendByAngle; }
void  setDroppedGearRestBlendByAngle(int value) {
    s_restBlendByAngle = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.restBlendByAngle value=%d", s_restBlendByAngle);
}
int   droppedWeaponRestFlat() { return s_restFlat; }
void  setDroppedWeaponRestFlat(int value) {
    s_restFlat = value < 0 ? 0 : (value > 2 ? 2 : value);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.restFlat value=%g", static_cast<double>(droppedWeaponRestFlat()));
}
int   droppedWeaponBipodStand() { return s_bipodStand; }
void  setDroppedWeaponBipodStand(int value) {
    s_bipodStand = value < 0 ? 0 : (value > 2 ? 2 : value);
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.bipodStand value=%g", static_cast<double>(droppedWeaponBipodStand()));
}
std::string droppedBipodWeapons() { return s_bipodWeapons; }
void  setDroppedBipodWeapons(const std::string& value) {
    s_bipodWeapons = value;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.bipodWeapons value=%s", droppedBipodWeapons().c_str());
}
void noteDroppedWeapon(unsigned int objectId, const std::string& weaponName)
{
    std::string name = "," + weaponName + ",";
    std::string list = "," + s_bipodWeapons + ",";
    for (size_t i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    for (size_t i = 0; i < list.size(); ++i)
        list[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(list[i])));
    if (list.find(name) != std::string::npos)
        s_bipodDrop.insert(objectId);
    else
        s_bipodDrop.erase(objectId);
    if (tempfallweapon::on())                       // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
    {
        TempSettle settle;
        settle.weapon = weaponName;
        settle.start.x = settle.start.y = settle.start.z = 0.0f;
        settle.startY = 0.0f;
        settle.firstContact = -1.0f;
        settle.maxFall = 0.0f;
        settle.updates = 0;
        s_tempSettle[objectId] = settle;
    }
    if (tempfallweapon::on())                       // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("drop falling=%u weapon=%s bipod=%d", objectId, weaponName.c_str(),
                              static_cast<int>(s_bipodDrop.count(objectId)));
}
int   droppedKitGhost() { return s_kitGhostOn; }
void  setDroppedKitGhost(int value) {
    s_kitGhostOn = value ? 1 : 0;
    if (tempfallweapon::on())              // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        tempfallweapon::write("set property=drop.kitGhost value=%g", static_cast<double>(droppedKitGhost()));
}

bool droppedGearNeedsCollision(const IObject* object)
{
    if (!s_gearFullCollision || !object)
        return false;
    const IObjectTemplate* const objectTemplate = object->getTemplate();
    return objectTemplate && objectTemplate->getClassID() == CID_ParticleTemplate
           && isDroppedGear(object->getObjectId(), objectTemplate->getName());
}

void recordHeadImpact(unsigned int rootObjectId, const Vec3& point)
{
    const int now = WorldPref::getTickCount();
    // Old entries go when a new one comes, so the map stays as small as the number of recent head hits.
    for (std::map<unsigned int, HeadImpact>::iterator it = s_headImpact.begin(); it != s_headImpact.end();)
    {
        if (now - it->second.tick > kHeadImpactTicks)
            s_headImpact.erase(it++);
        else
            ++it;
    }
    HeadImpact impact = { point, now };
    s_headImpact[rootObjectId] = impact;
    if (temphelmet::on())                            // [TEMP] [RETIRE-WHEN: headwear-spin-verified]
        temphelmet::write("head-impact root=%u at=%.2f/%.2f/%.2f tick=%d", rootObjectId, point.x, point.y, point.z,
                          now);
}

bool findHeadImpact(unsigned int rootObjectId, Vec3& point)
{
    const std::map<unsigned int, HeadImpact>::const_iterator it = s_headImpact.find(rootObjectId);
    if (it == s_headImpact.end() || WorldPref::getTickCount() - it->second.tick > kHeadImpactTicks)
        return false;
    point = it->second.point;
    return true;
}

void holdDroppedHeadwear(IObject* headwear)
{
    if (headwear && headwear->getTemplate()->getClassID() == CID_ParticleTemplate)
        s_heldHeadwear.insert(headwear->getObjectId());
}

void releaseDroppedHeadwear(int objectId)
{
    if (!s_heldHeadwear.erase(static_cast<unsigned int>(objectId)))
        return;
    IObject* const headwear = objectManager->getObjectFromGrid(static_cast<unsigned int>(objectId));
    if (headwear)
        headwear->destroy(true);
}
#endif

namespace {

// The RandomDistribution sampler, with each image's sign-draw order.
// BF2.exe 0x5E74B0 (121 B) on the process-global Random (ds:977F88; the ELF's Rand 0x8ABBCB0, this
// tree's Rand): when `relative` is set it draws the sign first - u <= 0.5 (compared as a double
// 0.5) gives -1 - and only then 0x5E7450 draws the value; the product is the result. [PLATFORM] The
// ELF constructor inlines the same distribution five times with the draws the other way round
// (value first, sign second: e.g. 0x82060BC after the arm at 0x8207000). Both use the global
// Random, never the one embedded in the distribution.
float unitRandom()
{
    // / 0x5E7360 / 0x5E74B0: `(raw | 0x80) sar 7, + 1` - equal to `((raw >> 7) | 1) + 1`
    // for every raw the Lehmer state can produce (< 2^31) - then * 2^-24.
    return static_cast<float>(static_cast<int>(((Rand.getRaw() >> 7) | 1u) + 1u))
         * 0.000000059604645f;
}

RandomSample sampleDistribution(const RandomDistribution& distribution)
{
#if !DEDICATED || defined(_MSC_VER)
    const float sign = (distribution.relative && unitRandom() <= 0.5f) ? -1.0f : 1.0f;
#endif
    RandomSample value;
    switch (distribution.distribution)                 // `cmp eax, 3; ja` -> 0.0
    {
    case CRD_NONE:
        value = distribution.value;
        break;
    case CRD_UNIFORM:                                  // (variation - value) * u + value
#if DEDICATED
        // ELF C2 0x0820708C..0x082070D3: no store before the relative arm.
        value = bf2x87::add(bf2x87::mul(
            bf2x87::sub(bf2x87::wide(distribution.variation), bf2x87::wide(distribution.value)),
            bf2x87::wide(unitRandom())), bf2x87::wide(distribution.value));
#else
        value = (distribution.variation - distribution.value) * unitRandom() + distribution.value;
#endif
        break;
    case CRD_EXPONENTIAL:                              // -(ln u * value), fyl2x in x87
#if DEDICATED && !defined(_MSC_VER)
        // ELF C2 0x08207059..0x0820706A: log(double) spills, product stays extended.
        value = bf2x87::mul(bf2x87::wide(bf2x87::store(bf2x87::libLog(static_cast<double>(unitRandom())))), // ELF calls 08206784 / 0820689F / 0820697B / 08206A9C / 08206B78 / 08206C93 / 08206D6F / 08206E8C / 08207059 / 08207182 / 082079B4 / 08207ACF / 08207BAB / 08207CCC / 08207DA8 / 08207EC3 / 08207F9F / 082080BC / 08208289 / 082083B2 / 0820883E / 08208969
                            bf2x87::wide(-distribution.value));
#elif DEDICATED
        value = -std::log(static_cast<double>(unitRandom())) * distribution.value;
#else
        value = static_cast<float>(-(std::log(static_cast<double>(unitRandom()))
                                     * distribution.value));
#endif
        break;
    case CRD_NORMAL:                                   // (getNormal) * variation + value
#if DEDICATED
        value = normalSample(Rand, distribution.value, distribution.variation);
#else
        value = Rand.getNormal() * distribution.variation + distribution.value;
#endif
        break;
    default:
        value = 0.0f;
        break;
    }
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082060B6..0x0820612C (C1 +0x1230): store before the relative sign draw.
    if (distribution.relative)
    {
        const float rounded = bf2x87::store(value);
        return bf2x87::wide(unitRandom() <= 0.5f ? -rounded : rounded);
    }
    return value;
#else
    return value * sign;
#endif
}

// the transparency graph
// BF2.exe 0x649C40 (59 B): a thiscall method on the template's Vec4 at PE +0x828 - so in dice's
// source the graph is a small class of its own whose name is [UNRESOLVED]; this free helper is
// [CHOSEN]. It evaluates the cubic x*t^3 + y*t^2 + z*t + w and clamps it through the shared
// (upper bound first, then the lower - so a NaN comes out as the lower bound 0).
// [PLATFORM] The ELF inlines it (0x82090B2..0x8209122) summing ((x t^3 + y t^2) + z t) + w and
// clamping lower first then upper with fcmov, which lets a NaN through unchanged.
float evaluateTransparencyGraph(const Vec4& graph, float t)
{
    const float t2 = t * t;
    const float t3 = t * t2;
    float value = t3 * graph.x + (t2 * graph.y + t * graph.z) + graph.w;
    if (value >= 1.0f)
        value = 1.0f;
    if (!(value >= 0.0f))                              // fcmovb: taken for NaN as well
        value = 0.0f;
    return value;
}

// the renderer geometry instance seams (the interface is not modelled on the host)
// Both slots are the same in the two images for the whole-geometry transform (+0x50) and one apart
// for the chain link (PE +0xCC / ELF +0xD0) - the RendDX9 BundledMesh table 0x1021B350 names them
// setGeometryTransformation (0x10103DB0, keeps the pointer) and getNextGeometry (0x101071C0).
#if defined(_MSC_VER) && defined(_M_IX86)
#define BF2_PARTICLE_GEOMETRY_CALL __thiscall
#else
#define BF2_PARTICLE_GEOMETRY_CALL
#endif

void setGeometryTransformation(void* geometry, const Mat4* transform)
{
    typedef void (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*, const Mat4*);
    geometry_part::slot<Function>(geometry, 0x50, 0x50)(geometry, transform);
}

void* getNextGeometry(void* geometry)
{
    typedef void* (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*);
    return geometry_part::slot<Function>(geometry, 0xCC, 0xD0)(geometry);
}

#if !DEDICATED
// the renderer geometry template seams, client only (PE offsets; no ELF counterpart)
// GeometryTemplateManager +0x18 getTemplate(name) and IGeometryTemplate +0x24 createInstance are
// the two SimpleObject.cpp's setGeometry already reaches this way. +0x48/+0x4C are the template's
// one-flag setter/getter pair (MeshTemplate base: nullsub 0x100E13B0 / `return 0` 0x10083AF0;
// BundledMeshTemplate 0x100E76E0 / 0x100E76F0 store/test its byte +0x125). [INFERRED] from the
// only caller, this one, which feeds them the particle template's usedOnTransparentSurface.
IBase* geometryTemplateManagerGetTemplate(IBase* manager, const std::string& name)
{
    typedef IBase* (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*, const std::string&);
    return geometry_part::slot<Function>(manager, 0x18, 0x18)(manager, name);
}

IBase* geometryTemplateCreateInstance(IBase* geometryTemplate)
{
    typedef IBase* (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*);
    return geometry_part::slot<Function>(geometryTemplate, 0x24, 0x24)(geometryTemplate);
}

void geometryTemplateSetUsedOnTransparentSurface(IBase* geometryTemplate, bool value)
{
    // BF2.exe pushes the whole dword it reloaded from a one-byte store (0x64A37F `mov edx,
    // [ebp-8]`), so the upper three bytes are stack garbage; every receiver reads the low byte.
    typedef void (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*, int);
    geometry_part::slot<Function>(geometryTemplate, 0x48, 0x48)(geometryTemplate, value ? 1 : 0);
}

bool geometryTemplateGetUsedOnTransparentSurface(IBase* geometryTemplate)
{
    typedef bool (BF2_PARTICLE_GEOMETRY_CALL* Function)(void*);
    return geometry_part::slot<Function>(geometryTemplate, 0x4C, 0x4C)(geometryTemplate);
}
#endif

#undef BF2_PARTICLE_GEOMETRY_CALL

const char* const kParticleFile = "Game/Objects/Fx/Particle.cpp";   // BF2.exe passes dice's full
                                                                    // build path (0x9014A0)
} // anonymous namespace

// Particle::Particle - ELF C2 0x8205FC0 (C1 0x82071F0 is an identical clone), 4,643 B; BF2.exe
// . The size gap is entirely the five RandomDistribution samplers the ELF inlines
// (each ~700 B with its relative and plain arms) where BF2.exe calls 0x5E74B0; the statement
// sequence is the same in both, read in full:
// members -> ++mNoParticlesDebug -> an unused local string -> the five samples (with the
// negative-lifetime report) -> flags 0x2808 -> the physics-node binder -> OFHasCollision on or
// off -> the response binder -> the "_lightSource" probe -> the timed self-destroy message.
Particle::Particle(const ParticleTemplate* objectTemplate)
    : Object(objectTemplate),
      m_refCount(1),                               // +0x130 +0x148
      m_scaleable(0),                              // +0x134 +0x14C
      m_age(0.0f),                                 // +0x138 +0x150
      m_frameUpdated(0),                           // +0x150 +0x168
      m_lightSource(0),                            // +0x154 +0x16C
      m_emitterId(0xFFFFFFFFu),                    // +0x158 +0x170
      m_geometryPart(-1),                          // +0x15C +0x174
      m_assignedGeometryPart(-1),                  // +0x160 +0x178
      m_randomizeGeomPart(false)                   // +0x164 +0x17C
{
    ++mNoParticlesDebug;

    // [UNRESOLVED] A default-constructed local string lives for the whole body in both images
    // (ELF [ebp-28h], built at 0x8206062 and released at 0x820667E; PE [ebp-70h], 0x649D24 /
    // ) and nothing ever writes or reads it. Kept: the shipped body has it.
    std::string unused;

    const RandomSample lifetime = sampleDistribution(objectTemplate->m_timeToLive);
#if DEDICATED
    const bool negativeLifetime = bf2x87::quietLess(lifetime, bf2x87::wide(0.0f));
    m_timeToLive = bf2x87::store(lifetime); // ELF 0x08206134/36: compare, then store.
    if (negativeLifetime)
#else
    m_timeToLive = lifetime;
    if (m_timeToLive < 0.0f)
#endif
    {
        // Debug type 6 - aborts in this tree. See the file header: unreachable with stock content.
        Debug(DebugTypeError, kParticleFile, 79, "")
            << "mTimeToLive should be positive for particles";
        m_timeToLive = 0.5f;
    }
#if !DEDICATED
    // [CHOSEN, not recovered] A falling weapon stays openbf2.drop.weaponTime seconds; retail's template says 10.
    if (objectTemplate->getName() == "fallingWeapon")
        m_timeToLive = s_droppedWeaponTime;
#endif
#if DEDICATED && !defined(_MSC_VER)
    m_size            = bf2x87::store(sampleDistribution(objectTemplate->m_size)); // ELF 08206201 / 08207431
    m_transparency    = bf2x87::store(sampleDistribution(objectTemplate->m_transparency)); // ELF 082062C6 / 082074F6
    m_gravityModifier = bf2x87::store(sampleDistribution(objectTemplate->m_gravityModifier)); // ELF 0820638B / 082075BB
    m_drag            = bf2x87::store(sampleDistribution(objectTemplate->m_drag)); // ELF 08206457 / 08207687
#else
    m_size            = static_cast<float>(sampleDistribution(objectTemplate->m_size));
    m_transparency    = static_cast<float>(sampleDistribution(objectTemplate->m_transparency));
    m_gravityModifier = static_cast<float>(sampleDistribution(objectTemplate->m_gravityModifier));
    m_drag            = static_cast<float>(sampleDistribution(objectTemplate->m_drag));
#endif

    // OFHasMobilePhysics | OFHasUpdates | OFHasFrameUpdates. Both images call Object::updateFlags
    // directly (ELF 0x8206468, PE 0x649E19 -> 0x71D680), not through the table.
    Object::updateFlags(0x2808u, 0u);
    objectTemplate->setPhysicsNodeComponent(this);                      // ELF +0x80 / PE +0x7C
    if (objectTemplate->m_hasCollisionPhysics)                          // +0x44 PE +0xA4
        Object::updateFlags(0x100u, 0u);                                // OFHasCollision on
    else
        Object::updateFlags(0u, 0x100u);                                // ... or off
    objectTemplate->setResponsePhysicsComponent(this);                  // ELF +0x88 / PE +0x84

    // The name is a temporary of the call: both images destroy it straight after the lookup (ELF
    // PE 0x649E9F), before the branch below. ELF +0x28 / PE +0x30 is this overload.
    IObjectTemplate* const lightTemplate = objectTemplateManager->getTemplate(
        m_template->getName() + "_lightSource", CID_LightSourceTemplate);
    if (lightTemplate)
    {
        // Debug type 6 - aborts in this tree, so the light below is never built here. The message
        // is literally "mats" in both images (ELF 0x88AC1E4, PE 0x901458). Unreachable with stock
        // content (see the file header).
        Debug(DebugTypeError, kParticleFile, 103, "") << "mats";
        m_lightSource = lightTemplate->createObject();                  // ELF +0x54 / PE +0x50
        // Direct, non-virtual call in both images (ELF 0x8206611 -> 0x830B5D0, PE 0x649F22 ->
        // ); the light's own slots are virtual.
        m_lightSource->setAbsoluteTransformation(Object::getVisualAbsoluteTransformation());
        m_lightSource->init();
    }

    // The self-destruct: message 29 after the lifetime plus one 30 Hz tick (0.033333335f, ELF
    // ds:0x88A2CCC / PE ds:0x89D7C8). handleMessage turns it into destroy(true).
    objectManager->postMessage(this, static_cast<TemplateMessage>(29),
                               m_timeToLive + tickrate::tickSeconds());           // +0xD0 in both images
}

// ~Particle - ELF D2 0x8208C90 (D1 0x8208D20 / D0 0x8208DB0 are clones + delete); BF2.exe deleting
// destructor 0x649F80 -> body 0x649B20. The template's two component removers run in the reverse
// of the constructor's binder order - response first, then the node - as SimpleObject's do.
Particle::~Particle()
{
#if !DEDICATED
    // [TEMP] [RETIRE-WHEN: falling-weapon-verified] When dropped gear goes, and whether it ever rested.
    if (tempfallweapon::on() && m_template && isDroppedGear(getObjectId(), m_template->getName()))
    {
        const Vec3 p = getAbsolutePosition();
        Mat4 camera = Mat4::getIdentity();
        float fov = 0.0f;
        objectManager->getCameraInfo(&camera, 0, &fov);
        const float cx = p.x - camera.m[12], cy = p.y - camera.m[13], cz = p.z - camera.m[14];
        const std::map<unsigned int, GearContact>::const_iterator contact = s_gearContact.find(getObjectId());
        tempfallweapon::write("removed falling=%u object=%s age=%.2f life=%.1f rested=%d updating=%d cam=%.1f "
                              "contactAge=%.2f at=%.2f/%.2f/%.2f",
                              getObjectId(), m_template->getName().c_str(), m_age, m_timeToLive,
                              (getFlags() & OFHasCollision) ? 0 : 1, m_frameUpdated ? 1 : 0,
                              sqrtf(cx * cx + cy * cy + cz * cz),
                              contact != s_gearContact.end() ? contact->second.age : -1.0f, p.x, p.y, p.z);
    }
    s_heldHeadwear.erase(getObjectId());           // [CHOSEN, not recovered] object ids are reused
    s_gearContact.erase(getObjectId());
    s_gearGrounded.erase(getObjectId());
    s_gearStill.erase(getObjectId());
    s_bipodDrop.erase(getObjectId());
    s_weaponLanded.erase(getObjectId());
    s_restBlend.erase(getObjectId());
    s_tempSettle.erase(getObjectId());             // [TEMP]
    // Object ids are reused: gear that is gone must not stay tied to a kit.
    for (std::map<unsigned int, KitGear>::iterator it = s_kitGear.begin(); it != s_kitGear.end(); ++it)
    {
        if (it->second.weapon == getObjectId())
            it->second.weapon = 0;
        if (it->second.headwear == getObjectId())
            it->second.headwear = 0;
    }
    s_hatInWater.erase(getObjectId());
    s_hatSide.erase(getObjectId());
#endif
    if (m_lightSource)
        m_lightSource->destroy(true);                                   // ELF +0x34 / PE +0x30
    --mNoParticlesDebug;
    const IObjectTemplate* const objectTemplate = m_template;
    objectTemplate->removeResponsePhysicsComponent(this);               // ELF +0x8C / PE +0x88
    objectTemplate->removePhysicsNodeComponent(this);                   // ELF +0x84 / PE +0x80
}

// the IBase quartet: the refcount at +0x130 (PE +0x148), NOT Object's +0x84
void Particle::addRef() { ++m_refCount; }         // (shared body)
int  Particle::getRef() { return m_refCount; }    // (shared body)

int Particle::release()
{
    const int count = --m_refCount;
    if (count == 0)
        delete this;                               // ELF D0 via +0x18 / PE scalar-deleting +0x14
    return count;
}

// (39 B) / PE 0x649B80 (43 B): two answers only.
// NOT IID_IObject, NOT IID_IConsoleSaveable - Object's own answers are not chained, so a particle
// asked for either returns null. Shipped; kept.
void* Particle::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)
        return const_cast<Particle*>(this);
    if (iid == IID_IParticle)
        return static_cast<IParticle*>(const_cast<Particle*>(this));   // this + 0x12C / PE + 0x144
    return 0;
}

// Resolves the default geometry part, creates client geometry, randomizes the part, attaches collision and calls Object::init.
// An unresolved client geometry name returns before collision setup and base initialization.
void Particle::init()
{
    const ParticleTemplate* const objectTemplate = static_cast<const ParticleTemplate*>(m_template);
    if (m_geometryPart == -1)
        m_geometryPart = objectTemplate->m_geometryPart;               // +0x5C PE +0xBC

#if !DEDICATED
    // [TEMP] [RETIRE-WHEN: helmet-drop-verified] Why a dropped helmet gets no geometry: the template's names,
    // the lookup by that name, and two kit geometries as a control that the lookup itself works.
    const bool helmetLog = objectTemplate->getName().find("helmet") != std::string::npos && temphelmet::on();
    if (helmetLog)
    {
        temphelmet::write("particle-init template=%s geometry=\"%s\" collisionMesh=\"%s\" collisionPhysics=%d "
                          "manager=%p cachedGeometryTemplate=%p",
                          objectTemplate->getName().c_str(), objectTemplate->m_geometry.c_str(),
                          objectTemplate->m_collisionMesh.c_str(), objectTemplate->m_hasCollisionPhysics ? 1 : 0,
                          static_cast<void*>(g_geometryTemplateManager),
                          static_cast<void*>(objectTemplate->m_geometryTemplate));
        if (g_geometryTemplateManager)
        {
            const char* const names[] = { "helmet", "mec_helmet", "US_Kits", "MEC_Kits" };
            for (int i = 0; i < 4; ++i)
                temphelmet::write("particle-init lookup name=%s result=%p", names[i], static_cast<void*>(
                    geometryTemplateManagerGetTemplate(g_geometryTemplateManager, std::string(names[i]))));
        }
    }

    // [PLATFORM] BF2.exe 0x64A336..0x64A3B6; absent from the ELF, which has no renderer.
    if (g_geometryTemplateManager && !objectTemplate->m_geometry.empty())
    {
        // The shipped body writes the lazy cache through the object's const template pointer.
        ParticleTemplate* const cache = const_cast<ParticleTemplate*>(objectTemplate);
        if (!cache->m_geometryTemplate)                                 // PE +0x84 (ELF +0x3C)
        {
            cache->m_geometryTemplate =
                geometryTemplateManagerGetTemplate(g_geometryTemplateManager, cache->m_geometry);
            if (!cache->m_geometryTemplate)
            {
                if (helmetLog)                     // [TEMP]
                    temphelmet::write("particle-init template=%s result=no-geometry-template (init stops here)",
                                      objectTemplate->getName().c_str());
                return;                            // no collision mesh, no Object::init
            }
            if (cache->m_usedOnTransparentSurface)                      // PE +0xFD (ELF +0x9D)
            {
                const bool flag = cache->m_usedOnTransparentSurface;
                if (geometryTemplateGetUsedOnTransparentSurface(cache->m_geometryTemplate) != flag)
                    geometryTemplateSetUsedOnTransparentSurface(cache->m_geometryTemplate, flag);
            }
        }
        IBase* const geometry = geometryTemplateCreateInstance(cache->m_geometryTemplate);
        if (helmetLog)                             // [TEMP]
            temphelmet::write("particle-init template=%s geometryTemplate=%p instance=%p",
                              objectTemplate->getName().c_str(), static_cast<void*>(cache->m_geometryTemplate),
                              static_cast<void*>(geometry));
        if (geometry)
        {
            // The result is ignored here (PE 0x64A3AF) and the instance is never handed its owner
            // (SimpleObject's setGeometry makes a +0x9C call this path does not).
            setComponent(geom::IID_IGeometry, geometry);                // PE +0x54
            geometry->release();
        }
    }
#endif

    if (m_geometry && m_randomizeGeomPart)                              // IObject +0x38; +0x164
    {
        // A local uniform [0, 1) distribution, built field by field in both images (ELF
        // .., PE 0x64A3CB..): CRD_UNIFORM, value 0, variation 1, relative false, the
        // default Random seed (0x759DC150) - which the sampler never reads.
        RandomDistribution partDistribution;
        partDistribution.distribution = CRD_UNIFORM;
        partDistribution.value = 0.0f;
        partDistribution.variation = 1.0f;
        partDistribution.relative = false;
        const int partCount = geometry_part::count(m_geometry);        // ELF +0x60 / PE +0x5C
        if (partCount != -1)
        {
            // [PLATFORM] BF2.exe multiplies the x87 sample by the count (fimul), floors it as a
            // double (msvcr71 floor) and truncates; the ELF uses floorf on the float product.
#if DEDICATED && defined(_MSC_VER)
            // Dedicated PE 0x00601AAF..0x00601AB8: integer count,
            // double store of the product, then floor(double).
            const double product = static_cast<double>(sampleDistribution(partDistribution) * partCount);
            const int part = bf2x87::toIntTruncate(std::floor(product));
#elif DEDICATED
            // ELF 0x08208782..0x0820879E: CVTSI2SS rounds the count before
            // multiplying ST(0); store the product for floorf, then truncate.
            const float product = bf2x87::store(bf2x87::mul(
                sampleDistribution(partDistribution), bf2x87::wide(static_cast<float>(partCount))));
            const int part = bf2x87::toIntTruncate(bf2x87::wide(std::floor(product)));
#else
            const float sample = sampleDistribution(partDistribution);
#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
            const int part = bf2x87::toIntTruncate(std::floor(static_cast<double>(sample)
                                                         * static_cast<double>(partCount)));
#else
            const int part = static_cast<int>(std::floor(static_cast<double>(sample)
                                                         * static_cast<double>(partCount)));
#endif
#endif
            m_geometryPart = part;
            m_assignedGeometryPart = part;
        }
    }

    if (!objectTemplate->m_collisionMesh.empty())                       // +0x40 PE +0x88
    {
        ICollisionManager* const manager = static_cast<ICollisionManager*>(
            classManager->getSingleton(std::string("CollisionManager")));   // ELF +0x4C / PE +0x48
        ICollisionMesh* const mesh = manager->getCollisionMeshPart(
            objectTemplate->getCollisionMesh(), objectTemplate->m_collisionPart);   // +0x2C +0x28
        // NO NULL guard before this call in either image. [PLATFORM] The ELF then tests the mesh
        // for null (skipping setComponent and the release) - dead, since a null mesh has already
        // crashed here; BF2.exe has no test at all and is what is written.
        mesh->createMaterialMapping(objectTemplate);                    // ELF +0x28 / PE +0x24
        if (!setComponent(IID_ICollisionMesh, mesh))
        {
            // Debug type 6 - aborts in this tree. The missing closing quote is shipped.
            Debug(DebugTypeError, kParticleFile, 184, "")
                << "Couldn't create collision mesh \"" << objectTemplate->m_collisionMesh
                << "\" when creating object of template \"" << objectTemplate->getName();
        }
        mesh->release();
    }

    Object::init();
#if !DEDICATED
    if (helmetLog)                                 // [TEMP]
        temphelmet::write("particle-init template=%s result=done geometry=%p collision=%d",
                          objectTemplate->getName().c_str(), static_cast<void*>(m_geometry),
                          objectTemplate->m_collisionMesh.empty() ? 0 : 1);
#endif
}

// message 29 - the constructor's timed post - destroys the particle.
void Particle::handleMessage(TemplateMessage message, IPlayer*, bool)
{
    if (message == static_cast<TemplateMessage>(29))
    {
#if !DEDICATED
        if (s_heldHeadwear.count(getObjectId()))   // [CHOSEN, not recovered] stays as long as its soldier
            return;
#endif
        destroy(true);                             // ELF +0x34 / PE +0x30
    }
}

// updateGeometry - ELF 0x8208A20 (621 B) / BF2.exe 0x64A560 (399 B).
// part -1: the whole geometry, and every geometry chained behind it, follows the visual transform;
// part  n: part n follows it and every other part is collapsed to the zero matrix (hidden).
// The comparison with the part count is signed in both images (ELF `jge`, PE `jl`) while the zero
// loop's is unsigned (`jae` / `jb`), and the count is re-read on every iteration.
void Particle::updateGeometry()
{
    if (!m_geometry)
        return;
    int geometryPart = m_geometryPart;             // a local copy: the member is never rewritten
    const IObjectTemplate* const objectTemplate = m_template;
    if (geometryPart == -1)
    {
        setGeometryTransformation(m_geometry, &getVisualAbsoluteTransformation());
        for (void* next = getNextGeometry(m_geometry); next; next = getNextGeometry(next))
            setGeometryTransformation(next, &getVisualAbsoluteTransformation());
        return;
    }

    if (geometryPart >= geometry_part::count(m_geometry))
    {
        // Debug type 6 - aborts in this tree. The count is re-queried for the message and printed
        // unsigned in both images (ELF _ZNSolsEm, PE `??6...@I@Z`); the part as an int.
        Debug(DebugTypeError, kParticleFile, 223, "")
            << objectTemplate->getName() << "::geomPart " << geometryPart << " > partCount "
            << static_cast<unsigned int>(geometry_part::count(m_geometry));
        geometryPart = 0;
    }
    // Both calls hand the renderer a pointer it keeps (BundledMesh 0x10104940): the object's own
    // visual transform and the process-wide zero matrix are both stable storage.
    geometry_part::setTransform(m_geometry, &getVisualAbsoluteTransformation(), geometryPart);
    for (unsigned int part = 0;
         part < static_cast<unsigned int>(geometry_part::count(m_geometry)); ++part)
    {
        if (part != static_cast<unsigned int>(geometryPart))
            geometry_part::setTransform(m_geometry, &Mat4::getZero(), static_cast<int>(part));
    }
}

// the latch handleUpdate's ageing waits for. Never cleared.
void Particle::handleFrameUpdate(float)
{
    m_frameUpdated = 1;
}

// Updates gravity/drag and geometry scale from clamped lifetime curves, opacity from the unclamped fraction.
// Lifetime -1 uses fraction zero. Flag 0x02000000 skips scale/opacity; its name remains [UNRESOLVED].
// Age starts after the first frame update and stops on destruction.
void Particle::handleUpdate(float deltaTime, unsigned int)
{
    const ParticleTemplate* const objectTemplate = static_cast<const ParticleTemplate*>(m_template);

    float lifeFraction = 0.0f;                     // unclamped - it feeds the transparency graph
    int sample;
    float blend;
    if (m_timeToLive == -1.0f)                     // PE compares the bit pattern 0xBF800000
    {
        sample = 0;
        blend = 0.0f;
    }
    else
    {
        lifeFraction = m_age / m_timeToLive;
#if !DEDICATED
        // [CHOSEN, not recovered] Held headwear keeps its mid-life look and never fades out.
        if (lifeFraction > 0.5f && s_heldHeadwear.count(getObjectId()))
            lifeFraction = 0.5f;
#endif
        float clamped = lifeFraction;
        if (clamped > 1.0f)                        // PE `test ah, 41h; jne` / ELF fcmovnbe
            clamped = 1.0f;
        const float scaled = clamped * 100.0f;     // 101 curve positions, 0..100
#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
        sample = bf2x87::toIntTruncate(scaled);         // truncation (PE fistp under a chop control word)
#else
        sample = static_cast<int>(scaled);         // truncation (PE fistp under a chop control word)
#endif
        blend = scaled - static_cast<float>(sample);
    }

    IPhysicsNode* const node = static_cast<IPhysicsNode*>(m_physicsNode);   // IObject +0x44
    if (node)
    {
        const float inverse = 1.0f - blend;
        node->setGravityModifier(                                       // ELF +0xF8 / PE +0xF4
            (blend * objectTemplate->m_gravityModifierOverTime.m_samples[sample + 1]
             + inverse * objectTemplate->m_gravityModifierOverTime.m_samples[sample])
            * m_gravityModifier);
        node->setDrag(                                                  // ELF +0xC0 / PE +0xBC
            (blend * objectTemplate->m_dragOverTime.m_samples[sample + 1]
             + inverse * objectTemplate->m_dragOverTime.m_samples[sample])
            * m_drag);
    }

    if (!(m_flags & 0x02000000u))
    {
        const Vec3& sizeModifier = objectTemplate->m_sizeModifier;       // +0xA8 PE +0x108
        if (sizeModifier.x != 0.0f || sizeModifier.y != 0.0f || sizeModifier.z != 0.0f)
        {
            const float size = ((1.0f - blend) * objectTemplate->m_sizeOverTime.m_samples[sample]
                                + blend * objectTemplate->m_sizeOverTime.m_samples[sample + 1])
                               * m_size;
            if (!m_scaleable && m_geometry)
                m_scaleable = static_cast<IBase*>(m_geometry)->queryInterface(geom::IID_IScaleable);
            if (m_scaleable)
            {
                Vec3 scale;
                scale.x = 1.0f;
                scale.y = 1.0f;
                scale.z = 1.0f;
                if (sizeModifier.x > 0.0f)
                    scale.x = size * sizeModifier.x;
                if (sizeModifier.y > 0.0f)
                    scale.y = size * sizeModifier.y;
                if (sizeModifier.z > 0.0f)
                    scale.z = size * sizeModifier.z;
                // ELF 0x82090A4 / PE 0x64A1B1: IBase quartet, then setScale (+0x10).
                static_cast<geom::IScaleable*>(m_scaleable)->setScale(scale);
            }
        }

        if (m_geometry)
        {
            const float alpha = evaluateTransparencyGraph(objectTemplate->m_transparencyGraph,
                                                          lifeFraction)
                              * (1.0f - m_transparency);
            // A direct field write into the renderer's instance, then the opacity slot - the same
            // two-factor form ArmorGLComp's destruction fade uses (PE +0x28 / +0x2C, slot +0xF4).
            geom::GeometryInstanceData* const instance =
                static_cast<geom::GeometryInstanceData*>(m_geometry);
            instance->m_float28 = alpha;
            instance->setOpacity(alpha * instance->m_float2C);
        }
    }

    if (m_lightSource)                             // virtual getVisualAbsoluteTransformation here
        m_lightSource->setAbsoluteTransformation(getVisualAbsoluteTransformation());

#if !DEDICATED
    // [CHOSEN, not recovered] A dropped weapon or headwear comes to rest: no more physics and no more contacts,
    // so it lies still and silent. Nothing rests in its first five seconds. "Lying" means that it either
    // touched something in the last half second or is at terrain height (a weapon also: it has stopped dead
    // after a contact).
    // A weapon never goes through the terrain: each update it is lifted until no vertex of its collision mesh
    // is below. From five to seven seconds it rests as soon as it lies slow with its flattest side within 12
    // degrees of the surface; from seven seconds it rests as soon as it lies at all. Resting, it is turned flat
    // onto that side.
    // Headwear rests once it lies and moves slower than 1 m/s. Headwear that gets no ground contact would fall
    // through the terrain: it is put on the terrain and rests there at once.
    const std::map<unsigned int, RestBlend>::iterator blending = s_restBlend.find(getObjectId());
    if (blending != s_restBlend.end())
    {
        blending->second.elapsed += deltaTime;
        const float part = blending->second.elapsed / blending->second.seconds;
        setAbsoluteTransformation(blendedPose(blending->second, part < 1.0f ? part : 1.0f));
        if (part >= 1.0f)
            s_restBlend.erase(blending);
    }
    if (node && (getFlags() & OFHasCollision) && !isDedicated()
        && isDroppedGear(getObjectId(), objectTemplate->getName()))
    {
        IHeightmapCluster* const terrain = static_cast<IHeightmapCluster*>(heightmapCluster);
        const bool weapon = objectTemplate->getName() == "fallingWeapon";
        const bool cloth = !weapon && isClothHeadwearName(objectTemplate->getName());
        const float freeSeconds = cloth ? kClothFreeSeconds : kGearFreeSeconds;
        const float laySeconds = cloth ? kClothLaySeconds : kWeaponLaySeconds;
        ICollisionMesh* const mesh =
            (weapon || cloth) ? static_cast<ICollisionMesh*>(object_detail::LayoutAccess::collisionMesh(this)) : 0;
        const Vec3* const vertices = mesh ? static_cast<const Vec3*>(mesh->getVertexVector(1)) : 0;
        const unsigned int count = vertices ? mesh->getVertexCount(1) : 0;
        const Vec3 speed = node->getPositionalSpeed();
        // [TEMP] [RETIRE-WHEN: falling-weapon-verified] Position and velocity of dropped gear until it rests:
        // twice a second of its age, and every update while it moves up faster than 3 m/s.
        if (tempfallweapon::on())
        {
            static std::map<unsigned int, float> traced;
            float& last = traced[getObjectId()];
            if (m_age < last || m_age - last >= 0.5f || speed.y > 3.0f)
            {
                last = m_age;
                const Vec3 p = getAbsolutePosition();
                // Camera distance shows whether the engine culler would have skipped this object (over 25 m).
                Mat4 camera = Mat4::getIdentity();
                float fov = 0.0f;
                objectManager->getCameraInfo(&camera, 0, &fov);
                const float cx = p.x - camera.m[12], cy = p.y - camera.m[13], cz = p.z - camera.m[14];
                const Vec3 turning = node->getRotationalSpeed();
                tempfallweapon::write("trace falling=%u age=%.2f at=%.2f/%.2f/%.2f speed=%.2f/%.2f/%.2f object=%s "
                                      "spin=%.2f cam=%.1f full=%d settle=%d",
                                      getObjectId(), m_age, p.x, p.y, p.z, speed.x, speed.y, speed.z,
                                      objectTemplate->getName().c_str(), sqrtf(dotProduct(turning, turning)),
                                      sqrtf(cx * cx + cy * cy + cz * cz), s_gearFullCollision, s_gearSettleDamping);
            }
        }
        const bool slow = speed.x * speed.x + speed.y * speed.y + speed.z * speed.z < 1.0f;
        const std::map<unsigned int, GearContact>::const_iterator contact = s_gearContact.find(getObjectId());
        const bool touching = contact != s_gearContact.end() && m_age - contact->second.age <= 0.5f;
        if (tempfallweapon::on())                   // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
        {
            const std::map<unsigned int, TempSettle>::iterator settle = s_tempSettle.find(getObjectId());
            if (settle != s_tempSettle.end())
            {
                TempSettle& t = settle->second;
                if (!t.updates++)
                {
                    const Mat4& now = getAbsoluteTransformation();
                    t.start.x = now.m[1];
                    t.start.y = now.m[5];
                    t.start.z = now.m[9];
                    t.startY = now.m[13];
                }
                if (-speed.y > t.maxFall)
                    t.maxFall = -speed.y;
                if (t.firstContact < 0.0f && contact != s_gearContact.end())
                    t.firstContact = m_age;
            }
        }

        const char* reason = 0;
        float flatness = 0.0f;
        float lifted = 0.0f;
        bool sunk = false;      // [CHOSEN, not recovered] fell far through the terrain: rest it there at once
        // [CHOSEN, not recovered] Dropped gear sleeps (openbf2.drop.objectRest for weapons, headwearRest for hats
        // and helmets): once it has touched something, or is near the terrain, and holds still, it rests. On an
        // object the engine's support lets the fall speed build up and kicks it again, so speed does not show that
        // it lies still; the position does. Gear in free fall cannot hold still that long.
        bool asleep = false;
        if ((weapon ? s_gearObjectRest : s_headwearRest) && !s_hatInWater.count(getObjectId()))
        {
            const Vec3 spot = getAbsolutePosition();
            if (contact != s_gearContact.end() || spot.y - terrain->getHeightInWorldCoords(spot.x, spot.z) < 0.3f)
                asleep = gearHeldStill(getObjectId(), spot, m_age);
            // [CHOSEN, not recovered] openbf2.drop.sleepMaxTurn: a weapon that still has to turn more than this
            // to its resting pose does not sleep yet; the physics may tip it further.
            if (asleep && weapon && s_sleepMaxTurn > 0.0f && s_restFlat && count && vertices)
            {
                Vec3 want = { 0.0f, 1.0f, 0.0f };
                if (contact != s_gearContact.end())
                {
                    want = contact->second.normal;
                    if (want.y < 0.0f)
                        want = scaled(want, -1.0f);
                }
                else
                {
                    terrain->getNormalInWorldCoords(spot.x, spot.z, want);
                }
                const float wantLength = sqrtf(dotProduct(want, want));
                want = wantLength > 0.0001f ? scaled(want, 1.0f / wantLength) : Vec3();
                if (want.y < 0.5f)
                {
                    want.x = 0.0f;
                    want.y = 1.0f;
                    want.z = 0.0f;
                }
                Vec3 middle;
                const Vec3 target = weaponRestSide(getAbsoluteTransformation(), vertices, count, middle, want,
                                                   s_bipodDrop.count(getObjectId()) != 0);
                const float cosine = dotProduct(target, want);
                const float turn = acosf(cosine > 1.0f ? 1.0f : (cosine < -1.0f ? -1.0f : cosine))
                                   * 57.29578f;
                if (turn > s_sleepMaxTurn)
                {
                    asleep = false;
                    if (tempfallweapon::on())   // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
                    {
                        static std::map<unsigned int, int> waits;
                        if (++waits[getObjectId()] <= 3)
                            tempfallweapon::write("sleep-wait falling=%u age=%.2f turn=%.1f limit=%.1f",
                                                  getObjectId(), m_age, turn, s_sleepMaxTurn);
                    }
                }
            }
        }
        // [CHOSEN, not recovered] Soft hats float, as the ragdoll keeps a body at the surface (RagDoll.cpp):
        // drift up until the lowest point is openbf2.drop.hatFloatHeight above the water, no sinking, and lie flat
        // there after kClothFloatSeconds. The origin can then be above the water, so a hat in the water stays so.
        const Vec3 here = getAbsolutePosition();
        const float water = cloth ? terrain->getWaterLevelInWorldCoords(here.x, here.z) : 0.0f;
        const bool afloat = cloth && count && water > terrain->getHeightInWorldCoords(here.x, here.z)
                            && (here.y <= water + 0.02f || s_hatInWater.count(getObjectId()) != 0);
        if (afloat)
        {
            if (!s_hatInWater.count(getObjectId()))
            {
                s_hatInWater[getObjectId()] = m_age;
                const Mat4& now = getAbsoluteTransformation();
                if (!s_hatSide.count(getObjectId()))
                    s_hatSide[getObjectId()] = now.m[5] < 0.0f ? -1 : 1;
            }
            Vec3 at = here;
            const float rise = 4.0f * deltaTime;
            const float lowest = fitToGround(terrain, getAbsoluteTransformation(), vertices, count).lowest;
            at.y += (water + s_hatFloatHeight - lowest) * (rise < 1.0f ? rise : 1.0f);
            setAbsolutePosition(at);
            node->setGravityModifier(0.0f);
            const float keep = expf(-kClothSlideDamping * deltaTime);
            const Vec3 drift = { speed.x * keep, 0.0f, speed.z * keep };
            node->setPositionalSpeed(drift);
            const Vec3 spin = node->getRotationalSpeed();
            const float spinKeep = expf(-kClothSpinDamping * deltaTime);
            const Vec3 slower = { spin.x * spinKeep, spin.y * spinKeep, spin.z * spinKeep };
            node->setRotationalSpeed(slower);
            if (m_age - s_hatInWater[getObjectId()] >= kClothFloatSeconds)
            {
                const Mat4 before = getAbsoluteTransformation();
                const Vec3 up = { 0.0f, 1.0f, 0.0f };
                Vec3 centre;
                const Vec3 side = flatSideDirection(before, vertices, count, centre, up, 1,
                                                    s_hatSide[getObjectId()]);
                node->setEnabled(false);
                Mat4 resting = turnedAbout(before, centre, side, up);
                resting.m[13] += water + s_hatFloatHeight - fitToGround(terrain, resting, vertices, count).lowest;
                setAbsoluteTransformation(resting);
                if (tempfallweapon::on())           // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
                    tempfallweapon::write("float falling=%u lowestAboveWater=%.3f originAboveWater=%.3f "
                                          "height=%.3f object=%s", getObjectId(),
                                          fitToGround(terrain, resting, vertices, count).lowest - water,
                                          resting.m[13] - water, s_hatFloatHeight, objectTemplate->getName().c_str());
                flatness = 1.0f;
                reason = "floating";
            }
        }
        else if (count)
        {
            GroundFit fit = fitToGround(terrain, getAbsoluteTransformation(), vertices, count);
            if (fit.clearance < -0.01f)
            {
                lifted = -fit.clearance;
                sunk = lifted > kGearSunkMetres;
                if (sunk && tempfallweapon::on())   // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
                {
                    const Vec3 from = getAbsolutePosition();
                    tempfallweapon::write("sunk falling=%u age=%.2f by=%.3f at=%.2f/%.2f/%.2f speed=%.2f/%.2f/%.2f",
                                          getObjectId(), m_age, lifted, from.x, from.y, from.z, speed.x, speed.y,
                                          speed.z);
                }
                Vec3 at = getAbsolutePosition();
                at.y += lifted;
                setAbsolutePosition(at);
                if (speed.y < 0.0f)
                {
                    const Vec3 level = { speed.x, 0.0f, speed.z };
                    node->setPositionalSpeed(level);
                }
                if (tempfallweapon::on())           // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
                {
                    static std::map<unsigned int, int> lifts;
                    if (++lifts[getObjectId()] <= 20)
                        tempfallweapon::write("lift falling=%u n=%d age=%.2f by=%.3f speedY=%.2f", getObjectId(),
                                              lifts[getObjectId()], m_age, lifted, speed.y);
                }
                fit.lowest += lifted;
                fit.clearance = 0.0f;
            }
            const bool onTerrain = fit.clearance < 0.05f;
            // [CHOSEN, not recovered] The rest timers run from the first contact with the ground or an object
            // that is not a body or a parachute, so a long fall (a paratrooper's gear) rests only after landing.
            if (onTerrain && !s_gearGrounded.count(getObjectId()))
                s_gearGrounded[getObjectId()] = m_age;
            const std::map<unsigned int, float>::const_iterator grounded = s_gearGrounded.find(getObjectId());
            const float restAge = grounded != s_gearGrounded.end() ? m_age - grounded->second : 0.0f;
            // A weapon that has stopped dead on something may report no more contacts.
            const bool stopped = contact != s_gearContact.end()
                                 && speed.x * speed.x + speed.y * speed.y + speed.z * speed.z < 0.01f;
            // [CHOSEN, not recovered] Coin toss: a soft hat lies crown up or crown down, as it was when it
            // first touched the ground or an object. It spins freely in the air before that.
            if (cloth && (touching || onTerrain) && !s_hatSide.count(getObjectId()))
            {
                const Mat4& now = getAbsoluteTransformation();
                s_hatSide[getObjectId()] = now.m[5] < 0.0f ? -1 : 1;    // world height of the local up axis
            }
            if (cloth && (touching || onTerrain) && restAge < laySeconds)
            {
                // The round mesh would roll for seconds: bleed off spin and sliding while it touches.
                const Vec3 spin = node->getRotationalSpeed();
                const float spinKeep = expf(-kClothSpinDamping * deltaTime);
                const Vec3 slower = { spin.x * spinKeep, spin.y * spinKeep, spin.z * spinKeep };
                node->setRotationalSpeed(slower);
                const float slideKeep = expf(-kClothSlideDamping * deltaTime);
                const Vec3 slide = { speed.x * slideKeep, speed.y, speed.z * slideKeep };
                node->setPositionalSpeed(slide);
            }
            // [CHOSEN, not recovered] A falling weapon settles: bleed off spin and sliding while it touches.
            if (weapon && s_gearSettleDamping && (touching || onTerrain))
            {
                const Vec3 spin = node->getRotationalSpeed();
                const float spinKeep = expf(-s_weaponSpinDamping * deltaTime);
                const Vec3 slower = { spin.x * spinKeep, spin.y * spinKeep, spin.z * spinKeep };
                node->setRotationalSpeed(slower);
                const Vec3 moving = node->getPositionalSpeed();   // the lift above may have changed it
                const float slideKeep = expf(-s_weaponSlideDamping * deltaTime);
                const Vec3 slide = { moving.x * slideKeep, moving.y, moving.z * slideKeep };
                node->setPositionalSpeed(slide);
            }
            // [CHOSEN, not recovered] A weapon that touches down upright stays standing on bipod and stock: the
            // physics would tip it onto a side long before the rest timers.
            bool caught = false;
            if (weapon && (touching || onTerrain) && s_weaponLanded.insert(getObjectId()).second && s_restFlat
                && s_bipodStand && s_bipodDrop.count(getObjectId()) && speed.x * speed.x + speed.z * speed.z < 4.0f)
            {
                const Mat4& now = getAbsoluteTransformation();
                const Vec3 straightUp = { 0.0f, 1.0f, 0.0f };
                Vec3 centre;
                Vec3 stand;
                const Vec3 side = flatSideDirection(now, vertices, count, centre, straightUp);
                caught = bipodUpDirection(now, vertices, count, stand)
                         && (s_bipodStand == 2 || stand.y > side.y);
            }
            if (sunk || asleep || caught || (restAge >= freeSeconds && (touching || onTerrain || stopped)))
            {
                const Mat4 before = getAbsoluteTransformation();
                const Vec3 straightUp = { 0.0f, 1.0f, 0.0f };
                Vec3 up = straightUp;
                if (onTerrain)
                {
                    terrain->getNormalInWorldCoords(getAbsolutePosition().x, getAbsolutePosition().z, up);
                }
                else if (contact != s_gearContact.end())
                {
                    up = contact->second.normal;
                    if (up.y < 0.0f)
                        up = scaled(up, -1.0f);
                }
                const float length = sqrtf(dotProduct(up, up));
                up = length > 0.0001f ? scaled(up, 1.0f / length) : straightUp;
                if (up.y < 0.5f)                    // against a wall: lie level, not along the wall
                    up = straightUp;
                Vec3 centre;
                const std::map<unsigned int, int>::const_iterator toss = s_hatSide.find(getObjectId());
                Vec3 side = flatSideDirection(before, vertices, count, centre, up, cloth ? 1 : -1,
                                              cloth && toss != s_hatSide.end() ? toss->second : 0);
                // [CHOSEN, not recovered] A weapon takes the nearest of its resting poses (weaponRestSide).
                if (weapon)
                    side = weaponRestSide(before, vertices, count, centre, up, s_bipodDrop.count(getObjectId()) != 0);
                flatness = dotProduct(side, up);
                if (sunk)
                    reason = "sunk";
                else if (asleep)
                    reason = "sleep";
                else if (caught)
                    reason = "stand";
                else if (slow && flatness >= (cloth ? kClothFlatEnough : kWeaponFlatEnough))
                    reason = "flat";
                else if (restAge >= laySeconds)
                    reason = "laid";
                if (reason)
                {
                    // Stop the physics before the weapon is moved to its resting place.
                    node->setEnabled(false);
                    // openbf2.drop.restFlat 0: a weapon keeps the pose it has.
                    Mat4 resting = weapon && !s_restFlat ? before : turnedAbout(before, centre, side, up);
                    const GroundFit turned = fitToGround(terrain, resting, vertices, count);
                    // On the terrain the mesh touches it. On an object it keeps its lowest height, and the
                    // terrain below still lifts it.
                    float shift = onTerrain ? -turned.clearance : fit.lowest - turned.lowest;
                    if (turned.clearance + shift < 0.0f)
                        shift = -turned.clearance;
                    resting.m[13] += shift;
                    setAbsoluteTransformation(resting);
                    // A turn of more than about 170 degrees has no clear path: it stays instant.
                    const bool kept = weapon && !s_restFlat;
                    if (s_restBlendSeconds > 0.0f && dotProduct(side, up) > -0.98f)
                    {
                        // openbf2.drop.restBlendByAngle: restBlendSeconds is the time for a turn of 90 degrees.
                        float seconds = s_restBlendSeconds;
                        if (s_restBlendByAngle)
                        {
                            const float cosine = kept ? 1.0f : (flatness > 1.0f ? 1.0f : flatness);
                            const float part = acosf(cosine) / 1.5707964f;
                            seconds *= part > 0.35f ? part : 0.35f;
                        }
                        const RestBlend blend = { before, centre, kept ? up : side, up, shift, 0.0f, seconds };
                        s_restBlend[getObjectId()] = blend;
                    }
                }
            }
        }
        else
        {
            const Vec3 at = getAbsolutePosition();
            const float ground = terrain->getHeightInWorldCoords(at.x, at.z);
            if (at.y < ground - 0.3f)
            {
                const Vec3 onGround = { at.x, ground + 0.05f, at.z };
                setAbsolutePosition(onGround);
                reason = "under-terrain";
            }
            else if (asleep)
            {
                reason = "sleep";
            }
            else if ((touching || at.y - ground < 0.3f) && !s_gearGrounded.count(getObjectId()))
            {
                s_gearGrounded[getObjectId()] = m_age;
            }
            else if (s_gearGrounded.count(getObjectId()) && m_age - s_gearGrounded[getObjectId()] >= kGearFreeSeconds
                     && slow && (touching || at.y - ground < 0.3f))
            {
                reason = touching ? "touching" : "on-terrain";
            }
        }
        if (reason)
        {
            if (asleep && tempfallweapon::on())     // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            {
                const Vec3 p = getAbsolutePosition();
                Mat4 camera = Mat4::getIdentity();
                float fov = 0.0f;
                objectManager->getCameraInfo(&camera, 0, &fov);
                const float cx = p.x - camera.m[12], cy = p.y - camera.m[13], cz = p.z - camera.m[14];
                tempfallweapon::write("sleep falling=%u object=%s kind=%s age=%.2f at=%.2f/%.2f/%.2f touching=%d "
                                      "speedY=%.2f aboveTerrain=%.2f reason=%s cam=%.1f contactAge=%.2f",
                                      getObjectId(), objectTemplate->getName().c_str(),
                                      weapon ? "weapon" : (cloth ? "hat" : "helmet"), m_age, p.x, p.y, p.z,
                                      touching ? 1 : 0, speed.y, p.y - terrain->getHeightInWorldCoords(p.x, p.z),
                                      reason, sqrtf(cx * cx + cy * cy + cz * cz),
                                      contact != s_gearContact.end() ? contact->second.age : -1.0f);
            }
            if (weapon && count && tempfallweapon::on())    // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            {
                const Mat4& now = getAbsoluteTransformation();
                Vec3 stand = { 0.0f, 0.0f, 0.0f };
                const bool has = bipodUpDirection(now, vertices, count, stand);
                // World height of the mesh's sideways axis and of its standing direction, after resting.
                tempfallweapon::write("pose falling=%u bipod=%d restFlat=%d bipodStand=%d side=%.3f stand=%.3f "
                                      "reason=%s", getObjectId(), static_cast<int>(s_bipodDrop.count(getObjectId())),
                                      s_restFlat, s_bipodStand, now.m[1], has ? stand.y : 0.0f, reason);
            }
            if (tempfallweapon::on())               // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            {
                const Vec3 spin = node->getRotationalSpeed();
                const Vec3 at = getAbsolutePosition();
                tempfallweapon::write("rest falling=%u age=%.2f speed=%.2f/%.2f/%.2f at=%.2f/%.2f/%.2f "
                                      "object=%s reason=%s spin=%.2f/%.2f/%.2f ground=%.2f flatness=%.3f "
                                      "vertices=%u clearanceAfter=%.3f life=%.1f hatSide=%d",
                                      getObjectId(), m_age, speed.x, speed.y, speed.z, at.x, at.y, at.z,
                                      objectTemplate->getName().c_str(), reason, spin.x, spin.y, spin.z,
                                      terrain->getHeightInWorldCoords(at.x, at.z), flatness, count,
                                      count ? fitToGround(terrain, getAbsoluteTransformation(), vertices,
                                                          count).clearance : 0.0f,
                                      m_timeToLive,
                                      s_hatSide.count(getObjectId()) ? s_hatSide[getObjectId()] : 0);
            }
            if (tempfallweapon::on())               // [TEMP] [RETIRE-WHEN: falling-weapon-verified]
            {
                const std::map<unsigned int, TempSettle>::const_iterator settle = s_tempSettle.find(getObjectId());
                if (settle != s_tempSettle.end())
                {
                    const TempSettle& t = settle->second;
                    const Mat4& end = getAbsoluteTransformation();
                    tempfallweapon::write("settle falling=%u weapon=%s start=%.2f/%.2f/%.2f end=%.2f/%.2f/%.2f "
                                          "drop=%.2f firstContact=%.2f maxFall=%.2f restAge=%.2f updates=%d reason=%s "
                                          "turn=%.1f restFlat=%d",
                                          getObjectId(), t.weapon.c_str(), t.start.x, t.start.y, t.start.z,
                                          end.m[1], end.m[5], end.m[9], t.startY - end.m[13], t.firstContact,
                                          t.maxFall, m_age, t.updates, reason,
                                          acosf(flatness > 1.0f ? 1.0f : (flatness < -1.0f ? -1.0f : flatness))
                                              * 57.29578f,
                                          s_restFlat);
                }
            }
            // The logs above saw the final pose; the blend starts from the pose the object had.
            const std::map<unsigned int, RestBlend>::const_iterator starting = s_restBlend.find(getObjectId());
            if (starting != s_restBlend.end())
                setAbsoluteTransformation(starting->second.before);
            const Vec3 zero = { 0.0f, 0.0f, 0.0f };
            node->setPositionalSpeed(zero);
            node->setRotationalSpeed(zero);
            node->setEnabled(false);
            if (m_responsePhysics)
                static_cast<IResponsePhysics*>(m_responsePhysics)->setEnabled(false);
            updateFlags(0u, OFHasCollision);
        }
    }
#endif

    if (m_frameUpdated)
    {
        m_age = deltaTime + m_age;
        // BF2.exe 0x64A218..0x64A232: fld dt / fadd age / fst age / fcomp ttl / `test ah, 1; jne`. C0
        // is set for "less" AND for unordered, so the destroy runs only for an ordered sum >= ttl: a
        // NaN age or ttl never destroys. The ELF's fucomi + `jae` (0x820914F..0x820916A) is the same.
        // Both compare the unrounded x87 sum - a last-bit difference from this float compare.
        if (m_age >= m_timeToLive)
        {
#if !DEDICATED
            if (s_heldHeadwear.count(getObjectId()))   // [CHOSEN, not recovered] held headwear does not expire
                return;
#endif
            destroy(true);
        }
    }
}

// handleCollision - ELF 0x8209210 (485 B) / BF2.exe 0x64B490 (423 B). Both arms return true.
// 1. the emitter's collision sound, once per particle: the emitter is looked up by its object id
// in the object manager's registry (it may be gone), a hit on another Particle is silent, and
// the id is cleared after the first sound;
// 2. the template's collisionEffectName: the effect plays at the contact point and the particle
// destroys itself (the 16 stock "e_shardshatter" window shards take this path).
bool Particle::handleCollision(IObject* other, const Vec3&, const Vec3& normal, const Vec3& contact,
                               int firstMaterial, int secondMaterial, CollisionFaceInfo*,
                               CollisionFaceInfo*)
{
#if !DEDICATED
    if (isDroppedGear(getObjectId(), m_template->getName()) && !isBodyOrParachute(other))   // rest rule
    {
        // [CHOSEN, not recovered] A corpse or a parachute on the way down is not a landing.
        const GearContact touch = { m_age, normal };
        s_gearContact[getObjectId()] = touch;
        s_gearGrounded.insert(std::make_pair(getObjectId(), m_age));
    }
    // [TEMP] [RETIRE-WHEN: falling-weapon-verified] The first 40 contacts of each falling weapon: they show
    // how long it keeps rattling and that nothing touches it after it has come to rest.
    if (tempfallweapon::on() && m_template->getName() == "fallingWeapon")
    {
        static std::map<unsigned int, int> contacts;
        const int count = ++contacts[getObjectId()];
        if (count <= 40)
        {
            const IPhysicsNode* const node = static_cast<const IPhysicsNode*>(m_physicsNode);
            const Vec3& at = getAbsolutePosition();
            tempfallweapon::write("hit falling=%u n=%d age=%.2f materials=%d/%d speed2=%.3f at=%.2f/%.2f/%.2f",
                                  getObjectId(), count, m_age, firstMaterial, secondMaterial,
                                  node ? node->getPositionalSpeed().x * node->getPositionalSpeed().x
                                      + node->getPositionalSpeed().y * node->getPositionalSpeed().y
                                      + node->getPositionalSpeed().z * node->getPositionalSpeed().z : -1.0f, at.x, at.y, at.z);
        }
    }
#endif
    if (m_emitterId != 0xFFFFFFFFu)
    {
        const std::map<unsigned int, IObject*>& objects =
            objectManager->getAllRegisteredObjects();                   // +0xB4 in both images
        const std::map<unsigned int, IObject*>::const_iterator found = objects.find(m_emitterId);
        if (found != objects.end())
        {
            IObject* const emitter = found->second;
            if (!other || other->getTemplate()->getClassID() != CID_ParticleTemplate)
            {
                // The sound sits 5 cm along the collision normal from the contact point.
                const Vec3& position = getAbsolutePosition();           // ELF +0x6C / PE +0x68
                Vec3 soundPosition;
                soundPosition.x = (contact.x + position.x) + normal.x * 0.05f;
                soundPosition.y = (contact.y + position.y) + normal.y * 0.05f;
                soundPosition.z = (contact.z + position.z) + normal.z * 0.05f;
                // The registry's IObject* is passed through unadjusted as the Emitter.
                static_cast<Emitter*>(emitter)->playParticleCollisionSound(
                    soundPosition, firstMaterial, secondMaterial);
                m_emitterId = 0xFFFFFFFFu;
            }
        }
    }

    const ParticleTemplate* const objectTemplate = static_cast<const ParticleTemplate*>(m_template);
    if (!objectTemplate->m_collisionEffectName.empty())                  // +0x7E8 PE +0x84C
    {
        // The arguments are built in the shipped order (both images): the transform's third row,
        // the normal copy, the effect template, then the contact position.
        const Mat4& transform = getVisualAbsoluteTransformation();
        Vec3 direction;
        direction.x = transform.m[8];
        direction.y = transform.m[9];
        direction.z = transform.m[10];
        const Vec3 effectNormal = normal;
        const IObjectTemplate* const effect = objectTemplate->getCollisionEffectTemplate();
        const Vec3& position = getAbsolutePosition();
        Vec3 effectPosition;
        effectPosition.x = contact.x + position.x;
        effectPosition.y = contact.y + position.y;
        effectPosition.z = contact.z + position.z;
        gameLogic->playCollisionEffect(effectPosition, effect, effectNormal, direction);   // +0x110
        destroy(true);
    }
    return true;
}

// the emitter's object ID (IObject +0x10), not the pointer.
void Particle::setEmitter(Emitter* emitter)
{
    m_emitterId = emitter->getObjectId();
}

// (a body BF2.exe shares): the template's material.
int Particle::getMaterial() const
{
    return m_template->getMaterial();              // ELF +0xC8 / PE +0xC4
}

} // namespace world

#if !DEDICATED
// [CHOSEN, not recovered] openbf2.drop.* (Game/Objects/Fx/DroppedGear.h).
namespace {
const char* const kDropConsoleTag = "openbf2.drop";
}

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.weaponTime", float, true, world::droppedWeaponTime(), world::setDroppedWeaponTime,
                              kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.headwearSpin", float, true, world::droppedHeadwearSpin(),
                              world::setDroppedHeadwearSpin, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.headwearSpinYaw", float, true, world::droppedHeadwearSpinYaw(),
                              world::setDroppedHeadwearSpinYaw, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.headwearSpinMax", float, true, world::droppedHeadwearSpinMax(),
                              world::setDroppedHeadwearSpinMax, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.parachuteWeaponDropOnDeath", int, true, world::parachuteWeaponDropOnDeath(),
                              world::setParachuteWeaponDropOnDeath, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.parachuteHeadwearDropOnDeath", int, true, world::parachuteHeadwearDropOnDeath(),
                              world::setParachuteHeadwearDropOnDeath, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.hatFloatHeight", float, true, world::droppedHatFloatHeight(),
                              world::setDroppedHatFloatHeight, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.fullCollision", int, true, world::droppedGearFullCollision(),
                              world::setDroppedGearFullCollision, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.settleDamping", int, true, world::droppedGearSettleDamping(),
                              world::setDroppedGearSettleDamping, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.settleSpinDamping", float, true, world::droppedWeaponSpinDamping(),
                              world::setDroppedWeaponSpinDamping, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.settleSlideDamping", float, true, world::droppedWeaponSlideDamping(),
                              world::setDroppedWeaponSlideDamping, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.objectRest", int, true, world::droppedGearObjectRest(),
                              world::setDroppedGearObjectRest, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.objectRestSeconds", float, true, world::droppedGearObjectRestSeconds(),
                              world::setDroppedGearObjectRestSeconds, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.objectRestMove", float, true, world::droppedGearObjectRestMove(),
                              world::setDroppedGearObjectRestMove, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.headwearRest", int, true, world::droppedHeadwearRest(),
                              world::setDroppedHeadwearRest, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.weaponOnDeath", int, true, world::droppedWeaponOnDeath(),
                              world::setDroppedWeaponOnDeath, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.headwearOnDeath", int, true, world::droppedHeadwearOnDeath(),
                              world::setDroppedHeadwearOnDeath, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.removeOnKitTake", int, true, world::droppedWeaponRemoveOnKitTake(),
                              world::setDroppedWeaponRemoveOnKitTake, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.removeHeadwearOnKitTake", int, true, world::droppedHeadwearRemoveOnKitTake(),
                              world::setDroppedHeadwearRemoveOnKitTake, kDropConsoleTag)
// openbf2.drop.weaponRest is the clearer name of objectRest; both set the same value.
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.weaponRest", int, true, world::droppedGearObjectRest(),
                              world::setDroppedGearObjectRest, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.restBlendSeconds", float, true, world::droppedGearRestBlendSeconds(),
                              world::setDroppedGearRestBlendSeconds, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.sleepMaxTurn", float, true, world::droppedGearSleepMaxTurn(),
                              world::setDroppedGearSleepMaxTurn, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.restBlendByAngle", int, true, world::droppedGearRestBlendByAngle(),
                              world::setDroppedGearRestBlendByAngle, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.restFlat", int, true, world::droppedWeaponRestFlat(),
                              world::setDroppedWeaponRestFlat, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.bipodStand", int, true, world::droppedWeaponBipodStand(),
                              world::setDroppedWeaponBipodStand, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.bipodWeapons", std::string, true, world::droppedBipodWeapons(),
                              world::setDroppedBipodWeapons, kDropConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("drop.kitGhost", int, true, world::droppedKitGhost(), world::setDroppedKitGhost,
                              kDropConsoleTag)

std::list<ConsoleObject*>& droppedGearConsoleObjects()
{
    return consoleBindingList(kDropConsoleTag);
}
#endif
} // namespace hfe
} // namespace dice
