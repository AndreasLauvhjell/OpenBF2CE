// [TEMP] [CHOSEN, not recovered] Offline testbed for the ragdoll death model: the real RagDoll solver,
// the retail constraint script and a flat ground, no game, no map, no network. It prints particle
// positions, which ragdoll_death_sim.py draws. Built and run by that script.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../BF2/Animation/BoneAnimation/RagDoll.h"
#include "../BF2/Animation/BoneAnimation/RagDollSettings.h"
#include "../BF2/Animation/BoneAnimation/RagDollTemplate.h"
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Game/Utility/Vars.h"
#include "../BF2/Physics/HeightmapCluster.h"
#include "../BF2/Physics/CollisionStats.h"
#include "../BF2/Core/StringUtil.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>                  // after the engine headers: it defines `small`, `near`, `far`

namespace dice { namespace hfe { namespace world {
IBase* heightmapCluster = 0;                    // the global the solver reads
} } }

// Small stand-ins for engine pieces the testbed does not link.
namespace dice { namespace hfe {
int compareIgnoreCase(const char* a, const char* b) { return _stricmp(a, b); }
int compareIgnoreCase(const char* a, const char* b, int n) { return _strnicmp(a, b, static_cast<size_t>(n)); }
namespace world {
static CollisionStatsData testStats;
CollisionStatsData* collisionStatsData = &testStats;

// The object grid with nothing in it: every slot takes the radius query's four arguments.
class ObjectManager;
static void __fastcall emptyQuery(void*, void*, int, int, int, int) {}
static void* objectManagerSlots[64];
static void* objectManagerObject = objectManagerSlots;
ObjectManager* objectManager = reinterpret_cast<ObjectManager*>(&objectManagerObject);
} } }

using namespace dice::hfe::world;
using dice::hfe::Mat4;
using dice::hfe::Math::Vec3;
namespace anim = dice::anim;

namespace {

Vec3 make(float x, float y, float z)
{
    Vec3 v;
    v.x = x; v.y = y; v.z = z;
    return v;
}

// Flat ground at height 0.
class FlatGround : public dice::hfe::world::IHeightmapCluster
{
public:
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 0; }
    void* queryInterface(unsigned int) const override { return 0; }
#include "ragdoll_death_sim_heightmap.inc"
    float getHeightInWorldCoords(float, float) const override { return 0.0f; }
    float getHeightInWorldCoords(const Vec3&) const override { return 0.0f; }
    float getWaterLevelInWorldCoords(float, float) const override { return -1000.0f; }
    float getWaterLevelInWorldCoords(const Vec3&) const override { return -1000.0f; }
    bool intersectRayInWorldCoords(const Vec3&, const Vec3& to, Vec3& hitPoint, float& hitFraction,
                                   Vec3& hitNormal, unsigned char& material, bool) const override
    {
        if (to.y >= 0.0f)
            return false;
        hitPoint = make(to.x, 0.0f, to.z);
        hitFraction = to.y;                      // the solver takes rayEnd - normal * this
        hitNormal = make(0.0f, 1.0f, 0.0f);
        material = 0;
        return true;
    }
};

// Third person soldier, metres, facing +z. 1/2/4 = right-hand side of the screen is x+.
struct Joint { int bone; float x, y, z; };
const Joint kStand[] = {
    { 1, 0.12f, 0.95f, 0.00f }, { 2, 0.13f, 0.52f, 0.03f }, { 4, 0.14f, 0.09f, 0.00f },
    { 6, -0.12f, 0.95f, 0.00f }, { 7, -0.13f, 0.52f, 0.03f }, { 9, -0.14f, 0.09f, 0.00f },
    { 15, 0.20f, 1.45f, 0.00f }, { 16, 0.27f, 1.20f, 0.08f }, { 19, 0.10f, 1.12f, 0.30f },
    { 31, -0.20f, 1.45f, 0.00f }, { 32, -0.26f, 1.19f, 0.05f }, { 34, -0.08f, 1.20f, 0.28f },
    { 47, 0.00f, 1.66f, 0.02f } };
const Joint kCrouch[] = {
    { 1, 0.120f, 0.520f, -0.120f }, { 2, 0.160f, 0.520f, 0.309f }, { 4, 0.160f, 0.102f, 0.202f },
    { 6, -0.120f, 0.520f, -0.120f }, { 7, -0.156f, 0.137f, 0.076f }, { 9, -0.156f, 0.137f, -0.355f },
    { 15, 0.200f, 1.000f, 0.020f }, { 16, 0.271f, 0.767f, 0.141f }, { 19, 0.087f, 0.739f, 0.363f },
    { 31, -0.200f, 1.000f, 0.020f }, { 32, -0.260f, 0.748f, 0.101f }, { 34, -0.088f, 0.796f, 0.331f },
    { 47, 0.000f, 1.202f, 0.081f } };
const Joint kProne[] = {
    { 1, 0.120f, 0.169f, -0.050f }, { 2, 0.180f, 0.109f, -0.473f }, { 4, 0.220f, 0.109f, -0.902f },
    { 6, -0.120f, 0.169f, -0.050f }, { 7, -0.180f, 0.109f, -0.473f }, { 9, -0.220f, 0.109f, -0.902f },
    { 15, 0.200f, 0.304f, 0.431f }, { 16, 0.328f, 0.090f, 0.539f }, { 19, 0.117f, 0.138f, 0.730f },
    { 31, -0.200f, 0.304f, 0.431f }, { 32, -0.328f, 0.090f, 0.538f }, { 34, -0.115f, 0.139f, 0.732f },
    { 47, 0.000f, 0.413f, 0.612f } };

bool loadScript(anim::RagDollTemplate& t, const std::string& path)
{
    std::ifstream in(path.c_str());
    if (!in)
        return false;
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream s(line);
        std::string cmd;
        s >> cmd;
        for (size_t i = 0; i < cmd.size(); ++i)
            cmd[i] = static_cast<char>(tolower(cmd[i]));
        int a = 0, b = 0, c = 0, d = 0;
        float v = 0.0f;
        if (cmd == "ragdoll.addparticle" && (s >> a >> v))
            t.addParticle(a, v);
        else if (cmd == "ragdoll.addconstraint" && (s >> a >> b))
            t.addDistanceConstraint(a, b);
        else if (cmd == "ragdoll.addangularconstraint" && (s >> a >> b >> c >> v))
            t.addAngularConstraint(a, b, c, v);
        else if (cmd == "ragdoll.adddihedralangleconstraint" && (s >> a >> b >> c >> d >> v))
            t.addDihedralAngleConstraint(a, b, c, d, v);
        else if (cmd == "ragdoll.adddistancelessthanconstraint" && (s >> a >> b >> v))
            t.addDistanceLessThanConstraint(a, b, v);
        else if (cmd == "ragdoll.addcapsulecollision" && (s >> a >> b))
            t.addCapsuleCollision(a, b);
    }
    return true;
}

// The death as triggerDieAnimation starts it.
void ragdollSimDeath(anim::RagDoll& body, int bone, Vec3 direction, int cause, const Vec3&)
{
    body.m_headHit = bone == 47;
    if (body.deathModelOn())
    {
        body.startDeath(bone, direction, cause == 4 ? 1.7f : cause == 1 ? 0.6f : 1.0f);
        return;
    }
    const float length = sqrtf(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    const float k = length > 0.0f ? anim::ragdoll_settings::tuning().kickSpeed / length : 0.0f;
    body.m_headHit = bone == 47;
    body.addDeathKick(bone, make(direction.x * k, direction.y * k, direction.z * k));
}

} // namespace

// Arguments: <ragDoll script dir> <stand|crouch|prone|run> <hit bone> <dir x> <dir y> <dir z> <cause>
// cause: the death model's weapon class number. Prints "t x y z ..." per 1/30 s.
int ragdollSimMain(int argc, char** argv);

LONG WINAPI report(EXCEPTION_POINTERS* e)
{
    std::fprintf(stderr, "crash at %p (module %p), address %p\n", e->ExceptionRecord->ExceptionAddress,
                 static_cast<void*>(GetModuleHandle(0)),
                 reinterpret_cast<void*>(e->ExceptionRecord->ExceptionInformation[1]));
    std::exit(3);
}

int main(int argc, char** argv)
{
    SetUnhandledExceptionFilter(report);
    static FlatGround ground;
    for (int i = 0; i < 64; ++i)
        dice::hfe::world::objectManagerSlots[i] = reinterpret_cast<void*>(&dice::hfe::world::emptyQuery);
    // no objects in the testbed
    *dice::hfe::Vars::getInt("ragdoll_useObjectCollision", 1) = 0;
    *dice::hfe::Vars::getInt("ragdoll_useCapsuleCollision", 1) = 0;
    dice::hfe::world::heightmapCluster = reinterpret_cast<dice::hfe::IBase*>(&ground);
    // SIM_OFF=<switch numbers> turns ragdoll switches off, to find which one causes a behaviour.
    if (const char* off = std::getenv("SIM_OFF"))
    {
        std::istringstream list(off);
        for (int sw = 0; list >> sw;)
            anim::ragdoll_settings::setLocal(static_cast<anim::ragdoll_settings::Switch>(sw), false);
    }
    // SIM_VARS="name=value ..." sets integer cvars of the solver.
    if (const char* vars = std::getenv("SIM_VARS"))
    {
        std::istringstream list(vars);
        for (std::string item; list >> item;)
            if (item.find('.') != std::string::npos && item.find('=') != std::string::npos)
                *dice::hfe::Vars::getFloat(item.substr(0, item.find('=')).c_str(), 0.0f)
                    = static_cast<float>(atof(item.substr(item.find('=') + 1).c_str()));
            else if (item.find('=') != std::string::npos)
                *dice::hfe::Vars::getInt(item.substr(0, item.find('=')).c_str(), 0)
                    = atoi(item.substr(item.find('=') + 1).c_str());
    }
    return ragdollSimMain(argc, argv);
}

int ragdollSimMain(int argc, char** argv)
{
    if (argc < 8)
        return 2;
    const std::string dir = argv[1];
    const std::string poseName = argv[2];
    const int hitBone = atoi(argv[3]);
    const Vec3 hitDir = make(static_cast<float>(atof(argv[4])), static_cast<float>(atof(argv[5])),
                             static_cast<float>(atof(argv[6])));
    const int cause = atoi(argv[7]);

    const Joint* joints = poseName == "crouch" ? kCrouch : poseName == "prone" ? kProne : kStand;

    // The reference skeleton gives the bone lengths: always the standing pose.
    static Mat4 transforms[128];
    for (int i = 0; i < 128; ++i)
        transforms[i] = Mat4::getIdentity();
    for (int i = 0; i < 13; ++i)
    {
        transforms[kStand[i].bone].m[12] = kStand[i].x;
        transforms[kStand[i].bone].m[13] = kStand[i].y;
        transforms[kStand[i].bone].m[14] = kStand[i].z;
    }
    static unsigned char skeletonMemory[4096];
    anim::Skeleton* const skeleton = reinterpret_cast<anim::Skeleton*>(skeletonMemory);
    skeleton->m_transforms = transforms;

    anim::RagDollTemplate* const t = new anim::RagDollTemplate();
    t->m_skeleton = skeleton;
    if (!loadScript(*t, dir + "/ragDollInit.con") || !loadScript(*t, dir + "/ragDollConstraints.inc"))
        return 3;

    for (int i = 0; i < 13; ++i)
    {
        transforms[joints[i].bone].m[12] = joints[i].x;
        transforms[joints[i].bone].m[13] = joints[i].y;
        transforms[joints[i].bone].m[14] = joints[i].z;
    }
    const Vec3 velocity = poseName == "run" ? make(0.0f, 0.0f, 6.0f) : make(0.0f, 0.0f, 0.0f);
    anim::RagDoll* const body = new anim::RagDoll(*t);
    body->m_skeleton = skeleton;
    body->reset(Mat4::getIdentity(), velocity);

    ragdollSimDeath(*body, hitBone, hitDir, cause, velocity);

    for (int frame = 0; frame <= 120; ++frame)
    {
        std::printf("%.3f", frame / 30.0f);
        for (int i = 0; i < 13; ++i)
        {
            Vec3 p = make(0.0f, 0.0f, 0.0f);
            body->getParticlePosition(kStand[i].bone, p);
            std::printf(" %d %.3f %.3f %.3f", kStand[i].bone, p.x, p.y, p.z);
        }
        std::printf("\n");
        for (int tick = 0; tick < 4; ++tick)
            body->update(1.0f / 120.0f);
    }
    return 0;
}
