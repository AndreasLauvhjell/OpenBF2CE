// [CHOSEN, not recovered] `openbf2.effects.groundblood 0/1/2`: blood on the ground. This is an
// OpenBF2 extension, not recovered Battlefield 2 1.50 behaviour; no retail image defines it. An
// upstream issue that discusses this approach is required before it can be proposed upstream.
//
//   0  off (and removes the blood that is there)
//   1  stains on the terrain when a soldier on foot is hit
//   2  stains, and a growing pool under a body that has come to rest (default)
//
// Client only. Nothing is sent to the server, so it works on vanilla servers.
//
// Settings: the openbf2.effects.groundblood.* console properties below. They belong in the mod's
// Settings/openbf2-clientsettings.con, with the other client settings. Out of range values are
// clamped; the upper limits protect the renderer.
//
// How it works:
//   - The blood is drawn with the renderer's decal system, the one bullet holes use, through its
//     existing calls. The templates are created here and use textures from the retail content.
//   - Blood has its own decal objects, so it never pushes bullet holes out of the ground object.
//   - A stain starts as a static decal, which does not age. When one decal lifetime is left of
//     the blood lifetime, it is replaced by an identical dynamic decal, which the renderer fades
//     out by itself. The templates have no random size, rotation or colour, so the swap does not
//     change the look.
//   - A decal cannot change size after it is added. A pool grows by adding overlapping decals
//     further and further from its centre.
//   - Only terrain gets blood. A trace that meets a static object first (a floor, a bridge, a
//     wall) gives nothing, because a decal on an object needs the collision face.
//   - A static decal object holds at most seven static decals and the renderer does not check
//     that, so kStainsPerObject stays below it. All decals share one pool of 2048 records, which
//     the renderer does not check either, so the number of live blood decals is capped.
//   - The decals need an Effects quality that has decals (the same as bullet holes).

#include "../../../Core/ConsoleObjectMacro.h"
#include "GroundBlood.h"

#if !DEDICATED

#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"
#include "../../../Geom/DecalSystem/DecalObjectAccess.h"
#include "../../../Geom/DecalSystem/IDecalManager.h"
#include "../../../Geom/DecalSystem/IDecalTemplate.h"
#include "../../../IO/Console/Console.h"
#include "../../../IO/File/FileManager.h"
#include "../../../Math/Mat4.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/Material.h"
#include "../../../Physics/MaterialManager.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectPredicator.h"
#include "../IObject.h"
#include "../IObjectTemplate.h"

#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;   // Core/Globals.cpp

namespace world {

extern IBase* materialManager;       // Core/Globals.cpp, a MaterialManager
extern IBase* heightmapCluster;      // Core/Globals.cpp, an IHeightmapCluster

namespace ground_blood {
namespace {

const int kModeOff = 0;
const int kModeStains = 1;
const int kModeStainsAndPools = 2;

const int   kStainsPerObject = 6;            // static decals per decal object (the limit is 7)
const int   kFadeObjects = 3;                // each holds up to 63 fading decals
const float kPoolMaxHeightDifference = 1.0f; // between the body's centre and the terrain
const float kMinGroundNormalY = 0.5f;        // steeper ground gets no blood
const unsigned int kTraceFlags = 0x100u;     // the flag mask GroundEffectBundle traces with

// Upper limits of the settings. A terrain decal covers at most 3 x 3 cells (6 m) and 127 vertices,
// and all decals share one pool of 2048 records that the renderer does not check.
const float kHalfSizeLimit = 2.0f;
const int   kHitStainLimit = 192;
const int   kPoolDecalLimit = 256;

const int kLookSplash = 0;
const int kLookSpray = 1;
const int kLookDrops = 2;
const int kLookCount = 3;

// The renderer template names of a look.
const char* const kStaticTemplateNames[kLookCount] =
    { "openbf2_blood_splash", "openbf2_blood_spray", "openbf2_blood_drops" };
const char* const kFadingTemplateNames[kLookCount] =
    { "openbf2_blood_splash_fade", "openbf2_blood_spray_fade", "openbf2_blood_drops_fade" };

// The looks of a pool's decals, repeated as the pool grows.
const int kPoolLooks[] = { kLookSplash, kLookDrops, kLookSplash, kLookSpray };
const int kPoolLookCount = sizeof(kPoolLooks) / sizeof(kPoolLooks[0]);

// The target materials of a soldier's body, as materialManagerDefine.con names them.
const char* const kSoldierMaterials[] =
    { "Human_body", "Human_bodyarmour", "Human_head", "Human_limbs" };
const char* const kSoldierHeadMaterial = "Human_head";

// One texture with the tint and the half size range in metres it is used at. The shader multiplies
// the texture colour with the tint and the scene lighting.
struct Look
{
    std::string texture;       // without extension
    Vec3        colour;
    float       minHalfSize;
    float       maxHalfSize;
};

// The settings. They keep their values across levels.
struct Settings
{
    float lifetime;            // seconds until a stain or a pool is gone
    float dropHeight;          // how far below a hit a stain may land
    float reachMin;            // horizontal reach of the trace over that drop
    float reachMax;
    float jitter;              // sideways
    float spacing;             // no second stain this close ...
    float spacingSeconds;      // ... within this time
    float headSizeScale;       // a hit on the head leaves a larger stain ...
    float headReachScale;      // ... further behind the soldier
    float maxHalfSize;
    int   poolDecals;          // decals in a full pool
    float poolInterval;        // seconds between two of them
    float poolSpread;          // distance of the outermost decal from the centre
    float restSeconds;         // a body that moves less than restDistance for this long ...
    float restDistance;        // ... has come to rest
    int   maxStains;           // live hit stains
    int   maxPoolDecals;       // live pool decals
    Look  looks[kLookCount];

    Settings()
        : lifetime(60.0f)
        , dropHeight(3.0f)
        , reachMin(1.0f)
        , reachMax(4.0f)
        , jitter(0.6f)
        , spacing(0.35f)
        , spacingSeconds(0.3f)
        , headSizeScale(2.0f)
        , headReachScale(1.4f)
        , maxHalfSize(kHalfSizeLimit)
        , poolDecals(12)
        , poolInterval(1.0f)
        , poolSpread(0.35f)
        , restSeconds(1.5f)
        , restDistance(0.15f)
        , maxStains(96)
        , maxPoolDecals(192)
    {
        // blood1 and blood3 are white shapes. anim_blood is dark red already; its four frames are
        // drawn together, as a group of drops.
        setLook(kLookSplash, "objects\\effects\\textures\\blood\\blood1", 0.20f, 0.008f, 0.008f,
                0.55f, 0.85f);
        setLook(kLookSpray, "objects\\effects\\textures\\blood\\blood3", 0.20f, 0.008f, 0.008f,
                0.50f, 0.80f);
        setLook(kLookDrops, "objects\\effects\\textures\\blood\\anim_blood", 0.50f, 0.50f, 0.50f,
                0.35f, 0.55f);
    }

    void setLook(int index, const char* texture, float red, float green, float blue, float low,
                 float high)
    {
        looks[index].texture = texture;
        looks[index].colour.x = red;
        looks[index].colour.y = green;
        looks[index].colour.z = blue;
        looks[index].minHalfSize = low;
        looks[index].maxHalfSize = high;
    }
};

Settings& config()
{
    static Settings instance;
    return instance;
}

// A decal object that holds static stains of one look, so the renderer can batch them.
struct Holder
{
    void* object;
    int   look;
    int   used;
};

struct Stain
{
    void*        object;       // the holder's decal object
    unsigned int id;           // the static decal's id in it
    int          look;
    bool         pool;
    Mat4         transform;
    float        halfSize;
    double       born;
    double       fadeAt;
};

struct Pool
{
    const void* body;
    Vec3        centre;        // on the terrain
    float       startAngle;
    double      born;
    int         decals;
};

struct Body
{
    Vec3   anchor;             // where the body was when it last moved
    double stillSince;
    bool   done;               // its pool has been started, or found impossible
};

struct State
{
    int                          mode;
    double                       time;
    std::vector<Holder>          holders;
    std::vector<Stain>           stains;         // in the order they were added
    std::vector<Pool>            pools;          // the growing ones
    std::map<const void*, Body>  bodies;
    void*                        fadeObjects[kFadeObjects];
    int                          nextFadeObject;
    geom::IDecalTemplate*        templates[kLookCount][2];
    bool                         lookFailed[kLookCount];
    unsigned int                 seed;

    State()
        : mode(kModeStainsAndPools)
        , time(0.0)
        , nextFadeObject(0)
        , seed(0x2F6B1D35u)
    {
        for (int i = 0; i < kFadeObjects; ++i)
            fadeObjects[i] = 0;
        for (int i = 0; i < kLookCount; ++i)
        {
            templates[i][0] = 0;
            templates[i][1] = 0;
            lookFailed[i] = false;
        }
    }
};

State& state()
{
    static State instance;
    return instance;
}

// [0, 1). Its own generator, so the blood does not disturb the engine's random streams.
float randomUnit()
{
    unsigned int& seed = state().seed;
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return static_cast<float>(seed >> 8) * (1.0f / 16777216.0f);
}

float randomRange(float low, float high)
{
    return low + (high - low) * randomUnit();
}

float randomAngle()
{
    return randomRange(0.0f, 6.2831853f);
}

float horizontalDistance(const Vec3& a, const Vec3& b)
{
    const float x = a.x - b.x;
    const float z = a.z - b.z;
    return std::sqrt(x * x + z * z);
}

geom::IDecalManager* decalManager()
{
    return static_cast<geom::IDecalManager*>(
        classManager->getSingleton(std::string("DecalManager")));
}

// The renderer template of a look, static or fading. Created on first use; null when the texture
// could not be loaded.
geom::IDecalTemplate* bloodTemplate(int look, bool isStatic)
{
    State& s = state();
    if (s.lookFailed[look])
        return 0;
    geom::IDecalTemplate*& slot = s.templates[look][isStatic ? 1 : 0];
    if (slot)
        return slot;
    geom::IDecalManager* const manager = decalManager();
    if (!manager)
        return 0;

    const Look& source = config().looks[look];
    const char* const name = isStatic ? kStaticTemplateNames[look] : kFadingTemplateNames[look];
    geom::IDecalTemplate* const created = manager->addTemplate(std::string(name));
    if (!created)
        return 0;
    created->setSize(1.0f);                          // the half size is passed as the add scale
    created->setRandomSize(0.0f);
    created->setRotation(0.0f);
    created->setRandomRotation(0.0f);
    created->setColor(source.colour);
    created->setRandomColorIntensity(0.0f);
    created->setIsStatic(isStatic);
    created->setUsedOnTransparentMaterials(false);
    created->setAnimationEnable(false);
    created->setAnimationRandomizedStartFrame(false);
    created->setDecalTextureName(source.texture);   // also refreshes the template

    const bool loaded = !created->getDecalTextureName().empty();
    if (!loaded)
    {
        s.lookFailed[look] = true;
        return 0;
    }
    slot = created;
    return slot;
}

// Traces to the terrain. Returns null on success, otherwise why this place gets no blood.
const char* findTerrain(const Vec3& from, const Vec3& direction, Vec3& point, Vec3& normal)
{
    if (!objectManager || !heightmapCluster)
        return "no-world";
    ObjectFlagPredicator predicator(kTraceFlags);
    IObject* hitObject = 0;
    int hitPart = 0;
    // Static objects and the terrain; no dynamic objects, so bodies and vehicles do not count.
    if (!objectManager->intersectLine(hitObject, point, normal, hitPart, from, direction,
                                      &predicator, false, false, true, true, 0u))
        return "no-hit";
    if (hitObject)
        return "object-first";
    if (!(normal.y >= kMinGroundNormalY))
        return "steep";
    if (static_cast<IHeightmapCluster*>(heightmapCluster)->getWaterLevelInWorldCoords(point.x, point.z)
        > point.y)
        return "under-water";
    return 0;
}

// A decal frame on the ground: row 1 is the surface normal, turned by `yaw` about it.
Mat4 placement(const Vec3& point, const Vec3& normal, float yaw)
{
    const float normalLength =
        std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
    const Vec3 up = { normal.x / normalLength, normal.y / normalLength, normal.z / normalLength };

    Vec3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
    const float along = forward.x * up.x + forward.y * up.y + forward.z * up.z;
    forward.x -= up.x * along;
    forward.y -= up.y * along;
    forward.z -= up.z * along;
    // Not zero: up.y is at least kMinGroundNormalY and forward started horizontal.
    const float forwardLength =
        std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
    forward.x /= forwardLength;
    forward.y /= forwardLength;
    forward.z /= forwardLength;

    const Vec3 right = { up.y * forward.z - up.z * forward.y,
                         up.z * forward.x - up.x * forward.z,
                         up.x * forward.y - up.y * forward.x };

    Mat4 transform = Mat4::getIdentity();
    transform.m[0] = right.x;
    transform.m[1] = right.y;
    transform.m[2] = right.z;
    transform.m[4] = up.x;
    transform.m[5] = up.y;
    transform.m[6] = up.z;
    transform.m[8] = forward.x;
    transform.m[9] = forward.y;
    transform.m[10] = forward.z;
    transform.m[12] = point.x;
    transform.m[13] = point.y;
    transform.m[14] = point.z;
    return transform;
}

// Takes a stain's static decal away and lets an identical dynamic decal fade out in its place.
// The caller removes the stain from the list.
void fadeOut(const Stain& stain)
{
    State& s = state();
    geom::decal_object::remove(stain.object, stain.id);
    for (std::size_t i = 0; i < s.holders.size(); ++i)
    {
        if (s.holders[i].object == stain.object)
        {
            --s.holders[i].used;
            break;
        }
    }

    void*& fading = s.fadeObjects[s.nextFadeObject];
    s.nextFadeObject = (s.nextFadeObject + 1) % kFadeObjects;
    if (!fading)
    {
        geom::IDecalManager* const manager = decalManager();
        if (manager)
            fading = manager->createClient(0);
    }
    geom::IDecalTemplate* const decalTemplate = bloodTemplate(stain.look, false);
    if (fading && decalTemplate)
        geom::decal_object::add(fading, &stain.transform, static_cast<void*>(decalTemplate),
                                stain.halfSize, 0, 0);
}

int countStains(bool pool)
{
    const State& s = state();
    int count = 0;
    for (std::size_t i = 0; i < s.stains.size(); ++i)
    {
        if (s.stains[i].pool == pool)
            ++count;
    }
    return count;
}

// Fades the oldest stains of a kind until one more fits under `limit`.
void makeRoom(bool pool, int limit)
{
    State& s = state();
    int count = countStains(pool);
    for (std::size_t i = 0; i < s.stains.size() && count >= limit; )
    {
        if (s.stains[i].pool != pool)
        {
            ++i;
            continue;
        }
        fadeOut(s.stains[i]);
        s.stains.erase(s.stains.begin() + i);
        --count;
    }
}

// Adds one static blood decal. `born` is when its lifetime started (a pool's decals share the
// pool's). Returns false when the renderer refused it.
bool addStain(int look, const Mat4& transform, float halfSize, double born, bool pool)
{
    State& s = state();
    geom::IDecalManager* const manager = decalManager();
    geom::IDecalTemplate* const decalTemplate = bloodTemplate(look, true);
    if (!manager || !decalTemplate)
        return false;

    const int limit = pool ? config().maxPoolDecals : config().maxStains;
    if (limit <= 0)
        return false;
    makeRoom(pool, limit);

    std::size_t index = 0;
    while (index < s.holders.size()
           && !(s.holders[index].look == look && s.holders[index].used < kStainsPerObject))
        ++index;
    if (index == s.holders.size())
    {
        Holder holder;
        holder.object = manager->createClient(0);       // null while decals are disabled
        holder.look = look;
        holder.used = 0;
        if (!holder.object)
            return false;
        s.holders.push_back(holder);
    }

    const unsigned int id = geom::decal_object::add(s.holders[index].object, &transform,
                                                    static_cast<void*>(decalTemplate), halfSize, 0, 0);
    if (!id)
        return false;                                   // decals disabled, or no geometry
    ++s.holders[index].used;

    // The dynamic decal that replaces this one lives for the renderer's decal lifetime.
    const float lead = config().lifetime - manager->getTimeToLive();
    Stain stain;
    stain.object = s.holders[index].object;
    stain.id = id;
    stain.look = look;
    stain.pool = pool;
    stain.transform = transform;
    stain.halfSize = halfSize;
    stain.born = s.time;
    stain.fadeAt = born + (lead > 0.0f ? lead : 0.0f);
    s.stains.push_back(stain);
    return true;
}

const int kNotSoldier = 0;
const int kSoldierBody = 1;
const int kSoldierHead = 2;

// Tells a soldier's head from the rest of the body by the target material; kNotSoldier for any other.
int soldierMaterialKind(int material)
{
    if (!materialManager || material < 0)
        return kNotSoldier;
    Material* const found = static_cast<MaterialManager*>(materialManager)
                                ->getMaterialPtr(static_cast<unsigned int>(material));
    if (!found)
        return kNotSoldier;
    const std::string name = found->getName();
    if (compareIgnoreCase(name, kSoldierHeadMaterial) == 0)
        return kSoldierHead;
    for (std::size_t i = 0; i < sizeof(kSoldierMaterials) / sizeof(kSoldierMaterials[0]); ++i)
    {
        if (compareIgnoreCase(name, kSoldierMaterials[i]) == 0)
            return kSoldierBody;
    }
    return kNotSoldier;
}

void startPool(const void* body, const Vec3& bodyCentre)
{
    State& s = state();
    const Vec3 from = { bodyCentre.x, bodyCentre.y + 0.5f, bodyCentre.z };
    const Vec3 down = { 0.0f, -2.0f, 0.0f };
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    Vec3 normal = { 0.0f, 1.0f, 0.0f };
    const char* reason = findTerrain(from, down, point, normal);
    if (!reason && !(std::fabs(point.y - bodyCentre.y) <= kPoolMaxHeightDifference))
        reason = "ground-too-far";
    if (reason)
        return;

    Pool pool;
    pool.body = body;
    pool.centre = point;
    pool.startAngle = randomAngle();
    pool.born = s.time;
    pool.decals = 0;
    s.pools.push_back(pool);
}

// The next decal of a growing pool: further from the centre and larger than the one before.
void growPool(Pool& pool)
{
    const int step = pool.decals++;
    const int decals = config().poolDecals;
    const float progress =
        decals > 1 ? static_cast<float>(step) / static_cast<float>(decals - 1) : 1.0f;
    const float angle = pool.startAngle + static_cast<float>(step) * 2.3999632f;   // golden angle
    const float radius = config().poolSpread * std::sqrt(progress);
    const Vec3 from = { pool.centre.x + std::cos(angle) * radius, pool.centre.y + 0.6f,
                        pool.centre.z + std::sin(angle) * radius };
    const Vec3 down = { 0.0f, -1.5f, 0.0f };
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    Vec3 normal = { 0.0f, 1.0f, 0.0f };
    const char* const reason = findTerrain(from, down, point, normal);
    const int look = kPoolLooks[step % kPoolLookCount];
    const Look& source = config().looks[look];
    const float low = source.minHalfSize * 0.8f;
    float halfSize = low + (source.maxHalfSize * 1.2f - low) * progress;
    if (halfSize > config().maxHalfSize)
        halfSize = config().maxHalfSize;
    if (!reason)
        addStain(look, placement(point, normal, randomAngle()), halfSize, pool.born, true);
}

// Removes every blood decal at once.
void clearBlood()
{
    State& s = state();
    for (std::size_t i = 0; i < s.holders.size(); ++i)
        geom::decal_object::release(s.holders[i].object);
    for (int i = 0; i < kFadeObjects; ++i)
    {
        if (s.fadeObjects[i])
            geom::decal_object::release(s.fadeObjects[i]);
        s.fadeObjects[i] = 0;
    }
    s.holders.clear();
    s.stains.clear();
    s.pools.clear();
    s.bodies.clear();
    s.nextFadeObject = 0;
}

int getGroundBlood()
{
    return state().mode;
}

void setGroundBlood(int mode)
{
    State& s = state();
    const int clamped = mode < kModeOff ? kModeOff
                      : (mode > kModeStainsAndPools ? kModeStainsAndPools : mode);
    if (clamped == kModeOff)
        clearBlood();
    else if (clamped == kModeStains)
    {
        s.pools.clear();                             // growing pools stop; what is there fades
        s.bodies.clear();
    }
    s.mode = clamped;
}

// Keeps a setting inside its range; a value that is not a number becomes the lower limit.
float limited(float value, float low, float high)
{
    if (!(value >= low))
        return low;
    return value > high ? high : value;
}

int limited(int value, int low, int high)
{
    return value < low ? low : (value > high ? high : value);
}

#define BF2_BLOOD_SETTING(Name, Type, field, low, high)                                            \
    Type get##Name() { return config().field; }                                                    \
    void set##Name(Type value) { config().field = limited(value, low, high); }

BF2_BLOOD_SETTING(Lifetime, float, lifetime, 1.0f, 600.0f)
BF2_BLOOD_SETTING(DropHeight, float, dropHeight, 0.5f, 10.0f)
BF2_BLOOD_SETTING(ReachMin, float, reachMin, 0.0f, 20.0f)
BF2_BLOOD_SETTING(ReachMax, float, reachMax, 0.0f, 20.0f)
BF2_BLOOD_SETTING(Jitter, float, jitter, 0.0f, 3.0f)
BF2_BLOOD_SETTING(Spacing, float, spacing, 0.0f, 5.0f)
BF2_BLOOD_SETTING(SpacingSeconds, float, spacingSeconds, 0.0f, 10.0f)
BF2_BLOOD_SETTING(HeadSizeScale, float, headSizeScale, 0.1f, 5.0f)
BF2_BLOOD_SETTING(HeadReachScale, float, headReachScale, 0.0f, 5.0f)
BF2_BLOOD_SETTING(MaxHalfSize, float, maxHalfSize, 0.05f, kHalfSizeLimit)
BF2_BLOOD_SETTING(PoolDecals, int, poolDecals, 1, 32)
BF2_BLOOD_SETTING(PoolInterval, float, poolInterval, 0.1f, 10.0f)
BF2_BLOOD_SETTING(PoolSpread, float, poolSpread, 0.0f, 1.5f)
BF2_BLOOD_SETTING(RestSeconds, float, restSeconds, 0.1f, 60.0f)
BF2_BLOOD_SETTING(RestDistance, float, restDistance, 0.01f, 2.0f)
BF2_BLOOD_SETTING(MaxStains, int, maxStains, 0, kHitStainLimit)
BF2_BLOOD_SETTING(MaxPoolDecals, int, maxPoolDecals, 0, kPoolDecalLimit)

#undef BF2_BLOOD_SETTING

// Makes the next decal of a look configure its renderer templates again.
void renewTemplates(int look)
{
    State& s = state();
    s.templates[look][0] = 0;
    s.templates[look][1] = 0;
    s.lookFailed[look] = false;
}

void setTexture(int look, const std::string& texture)
{
    if (texture == config().looks[look].texture)
        return;
    // A missing file would be reported as an engine error by the renderer, so it is refused here.
    if (!io::fileManager->fileExists(texture + ".dds"))
    {
        if (io::mainConsole)
            io::mainConsole->output("openbf2.effects.groundblood: texture not found: " + texture);
        return;
    }
    clearBlood();              // live decals still point at the old texture
    config().looks[look].texture = texture;
    renewTemplates(look);
}

// The tint is packed into bytes by the renderer, so it must stay within 0..1.
void setColour(int look, const Vec3& colour)
{
    Vec3& stored = config().looks[look].colour;
    stored.x = limited(colour.x, 0.0f, 1.0f);
    stored.y = limited(colour.y, 0.0f, 1.0f);
    stored.z = limited(colour.z, 0.0f, 1.0f);
    renewTemplates(look);
}

#define BF2_BLOOD_LOOK(index)                                                                      \
    std::string getTexture##index() { return config().looks[index].texture; }                       \
    void setTexture##index(const std::string& value) { setTexture(index, value); }                  \
    Vec3 getColour##index() { return config().looks[index].colour; }                                \
    void setColour##index(const Vec3& value) { setColour(index, value); }                           \
    float getMinHalfSize##index() { return config().looks[index].minHalfSize; }                     \
    void setMinHalfSize##index(float value)                                                        \
    { config().looks[index].minHalfSize = limited(value, 0.05f, kHalfSizeLimit); }                  \
    float getMaxHalfSize##index() { return config().looks[index].maxHalfSize; }                     \
    void setMaxHalfSize##index(float value)                                                        \
    { config().looks[index].maxHalfSize = limited(value, 0.05f, kHalfSizeLimit); }

BF2_BLOOD_LOOK(0)
BF2_BLOOD_LOOK(1)
BF2_BLOOD_LOOK(2)

#undef BF2_BLOOD_LOOK

} // anonymous namespace

void onImpact(int targetMaterial, IObject* target, const Vec3& position, const Vec3& direction)
{
    State& s = state();
    if (s.mode == kModeOff || !target)
        return;
    const int kind = soldierMaterialKind(targetMaterial);
    if (kind == kNotSoldier)
        return;
    // A soldier in a seat has the vehicle as root; the ground below belongs to nobody's feet.
    IObject* const root = getRootParent(target);
    if (!root || !root->getTemplate() || root->getTemplate()->getClassID() != CID_SoldierTemplate)
        return;

    // Carry the horizontal direction of the shot on past the soldier, falling to the ground.
    float x = direction.x;
    float z = direction.z;
    const float length = std::sqrt(x * x + z * z);
    if (length > 0.001f)
    {
        x /= length;
        z /= length;
    }
    else
    {
        x = 0.0f;
        z = 0.0f;
    }
    const bool head = kind == kSoldierHead;
    const Settings& c = config();
    const float reach = randomRange(c.reachMin, c.reachMax) * (head ? c.headReachScale : 1.0f);
    const Vec3 ray = { x * reach + randomRange(-c.jitter, c.jitter),
                       -c.dropHeight,
                       z * reach + randomRange(-c.jitter, c.jitter) };
    Vec3 point = { 0.0f, 0.0f, 0.0f };
    Vec3 normal = { 0.0f, 1.0f, 0.0f };
    const char* reason = findTerrain(position, ray, point, normal);
    if (!reason)
    {
        for (std::size_t i = s.stains.size(); i > 0 && !reason; --i)
        {
            const Stain& other = s.stains[i - 1];
            if (s.time - other.born > c.spacingSeconds)
                break;                               // the list is in the order of born
            const Vec3 at = { other.transform.m[12], other.transform.m[13], other.transform.m[14] };
            if (!other.pool && horizontalDistance(at, point) < c.spacing)
                reason = "too-close";
        }
    }

    const int look = static_cast<int>(randomUnit() * kLookCount) % kLookCount;
    float halfSize = randomRange(c.looks[look].minHalfSize, c.looks[look].maxHalfSize)
                   * (head ? c.headSizeScale : 1.0f);
    if (halfSize > c.maxHalfSize)
        halfSize = c.maxHalfSize;
    if (!reason)
        addStain(look, placement(point, normal, randomAngle()), halfSize, s.time, false);
}

void onSoldierUpdate(const void* soldier, const Vec3* bodyCentre)
{
    State& s = state();
    if (!bodyCentre)
    {
        onSoldierGone(soldier);        // alive, revived, or no longer in the world
        return;
    }
    if (s.mode != kModeStainsAndPools)
        return;

    std::map<const void*, Body>::iterator found = s.bodies.find(soldier);
    if (found == s.bodies.end())
    {
        Body body;
        body.anchor = *bodyCentre;
        body.stillSince = s.time;
        body.done = false;
        s.bodies[soldier] = body;
        return;
    }
    Body& body = found->second;
    if (body.done)
        return;
    const float x = bodyCentre->x - body.anchor.x;
    const float y = bodyCentre->y - body.anchor.y;
    const float z = bodyCentre->z - body.anchor.z;
    if (std::sqrt(x * x + y * y + z * z) > config().restDistance)
    {
        body.anchor = *bodyCentre;
        body.stillSince = s.time;
        return;
    }
    if (s.time - body.stillSince < config().restSeconds)
        return;
    body.done = true;
    startPool(soldier, *bodyCentre);
}

void onSoldierGone(const void* soldier)
{
    State& s = state();
    // Forget the body and stop its pool from growing.
    if (!s.bodies.erase(soldier))
        return;
    for (std::size_t i = 0; i < s.pools.size(); )
    {
        if (s.pools[i].body == soldier)
            s.pools.erase(s.pools.begin() + i);
        else
            ++i;
    }
}

void update(float deltaTime)
{
    State& s = state();
    s.time += deltaTime;
    if (s.mode == kModeOff)
        return;

    for (std::size_t i = 0; i < s.pools.size(); )
    {
        Pool& pool = s.pools[i];
        if (s.time >= pool.born + pool.decals * config().poolInterval)
            growPool(pool);
        if (pool.decals >= config().poolDecals)
            s.pools.erase(s.pools.begin() + i);
        else
            ++i;
    }

    for (std::size_t i = 0; i < s.stains.size(); )
    {
        if (s.time >= s.stains[i].fadeAt)
        {
            fadeOut(s.stains[i]);
            s.stains.erase(s.stains.begin() + i);
        }
        else
            ++i;
    }
}

void reset()
{
    State& s = state();
    clearBlood();
    for (int i = 0; i < kLookCount; ++i)
    {
        s.templates[i][0] = 0;
        s.templates[i][1] = 0;
        s.lookFailed[i] = false;
    }
}

} // namespace ground_blood

// The console list of the particle template bindings in this folder; ModuleWorldObjTemplFx
// registers it.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood", int, true, ground_blood::getGroundBlood(),
                              ground_blood::setGroundBlood, "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.lifetime", float, true,
                              ground_blood::getLifetime(), ground_blood::setLifetime,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.dropHeight", float, true,
                              ground_blood::getDropHeight(), ground_blood::setDropHeight,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.reachMin", float, true,
                              ground_blood::getReachMin(), ground_blood::setReachMin,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.reachMax", float, true,
                              ground_blood::getReachMax(), ground_blood::setReachMax,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.jitter", float, true,
                              ground_blood::getJitter(), ground_blood::setJitter,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.spacing", float, true,
                              ground_blood::getSpacing(), ground_blood::setSpacing,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.stain.spacingSeconds", float, true,
                              ground_blood::getSpacingSeconds(), ground_blood::setSpacingSeconds,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.head.sizeScale", float, true,
                              ground_blood::getHeadSizeScale(), ground_blood::setHeadSizeScale,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.head.reachScale", float, true,
                              ground_blood::getHeadReachScale(), ground_blood::setHeadReachScale,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.maxHalfSize", float, true,
                              ground_blood::getMaxHalfSize(), ground_blood::setMaxHalfSize,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.pool.decals", int, true,
                              ground_blood::getPoolDecals(), ground_blood::setPoolDecals,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.pool.interval", float, true,
                              ground_blood::getPoolInterval(), ground_blood::setPoolInterval,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.pool.spread", float, true,
                              ground_blood::getPoolSpread(), ground_blood::setPoolSpread,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.pool.restSeconds", float, true,
                              ground_blood::getRestSeconds(), ground_blood::setRestSeconds,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.pool.restDistance", float, true,
                              ground_blood::getRestDistance(), ground_blood::setRestDistance,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.maxStains", int, true,
                              ground_blood::getMaxStains(), ground_blood::setMaxStains,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.maxPoolDecals", int, true,
                              ground_blood::getMaxPoolDecals(), ground_blood::setMaxPoolDecals,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look0.texture", std::string, true,
                              ground_blood::getTexture0(), ground_blood::setTexture0,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look0.color", Vec3, true,
                              ground_blood::getColour0(), ground_blood::setColour0,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look0.minHalfSize", float, true,
                              ground_blood::getMinHalfSize0(), ground_blood::setMinHalfSize0,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look0.maxHalfSize", float, true,
                              ground_blood::getMaxHalfSize0(), ground_blood::setMaxHalfSize0,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look1.texture", std::string, true,
                              ground_blood::getTexture1(), ground_blood::setTexture1,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look1.color", Vec3, true,
                              ground_blood::getColour1(), ground_blood::setColour1,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look1.minHalfSize", float, true,
                              ground_blood::getMinHalfSize1(), ground_blood::setMinHalfSize1,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look1.maxHalfSize", float, true,
                              ground_blood::getMaxHalfSize1(), ground_blood::setMaxHalfSize1,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look2.texture", std::string, true,
                              ground_blood::getTexture2(), ground_blood::setTexture2,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look2.color", Vec3, true,
                              ground_blood::getColour2(), ground_blood::setColour2,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look2.minHalfSize", float, true,
                              ground_blood::getMinHalfSize2(), ground_blood::setMinHalfSize2,
                              "world.objTemplFx")
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.groundblood.look2.maxHalfSize", float, true,
                              ground_blood::getMaxHalfSize2(), ground_blood::setMaxHalfSize2,
                              "world.objTemplFx")

} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
