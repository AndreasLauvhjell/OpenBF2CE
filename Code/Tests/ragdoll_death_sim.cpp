// [TEMP] [CHOSEN, not recovered] Offline testbed for the ragdoll death model: the real RagDoll solver,
// the retail constraint script and a flat ground, no game, no map, no network. It prints particle
// positions, which ragdoll_death_sim.py draws. Built and run by that script.
#include <algorithm>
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
#include "../BF2/IO/BitStream.h"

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

// Ground as a height field: what a heightmap can express (walls and objects it cannot).
int terrain = 0;                // 0 flat, 1 up, 2 down, 3 kerb, 4 drop, 5 side slope
float heightAt(float x, float z)
{
    switch (terrain)
    {
    case 1: return 0.36f * z;                       // 20 degrees
    case 2: return -0.36f * z;
    // ramps, not steps: a height field has no vertical face
    case 3: return 0.35f * std::min(1.0f, std::max(0.0f, (z - 0.35f) / 0.3f));
    case 4: return -0.6f * std::min(1.0f, std::max(0.0f, (z - 0.35f) / 0.6f));
    case 5: return 0.36f * x;
    default: return 0.0f;
    }
}
Vec3 normalAt(float x, float z)
{
    static const float e = 0.01f;
    const float dx = (heightAt(x + e, z) - heightAt(x - e, z)) / (2.0f * e);
    const float dz = (heightAt(x, z + e) - heightAt(x, z - e)) / (2.0f * e);
    const float n = 1.0f / sqrtf(1.0f + dx * dx + dz * dz);
    return make(-dx * n, n, -dz * n);
}

class FlatGround : public dice::hfe::world::IHeightmapCluster
{
public:
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 0; }
    void* queryInterface(unsigned int) const override { return 0; }
#include "ragdoll_death_sim_heightmap.inc"
    float getHeightInWorldCoords(float x, float z) const override { return heightAt(x, z); }
    float getHeightInWorldCoords(const Vec3& at) const override { return heightAt(at.x, at.z); }
    float getWaterLevelInWorldCoords(float, float) const override { return -1000.0f; }
    float getWaterLevelInWorldCoords(const Vec3&) const override { return -1000.0f; }
    bool intersectRayInWorldCoords(const Vec3&, const Vec3& to, Vec3& hitPoint, float& hitFraction,
                                   Vec3& hitNormal, unsigned char& material, bool) const override
    {
        const float depth = to.y - heightAt(to.x, to.z);
        if (depth >= 0.0f)
            return false;
        hitNormal = normalAt(to.x, to.z);
        hitFraction = depth * hitNormal.y;       // the solver takes rayEnd - normal * this
        hitPoint = make(to.x - hitNormal.x * hitFraction, to.y - hitNormal.y * hitFraction,
                        to.z - hitNormal.z * hitFraction);
        material = 0;
        return true;
    }
};

// Third person soldier, metres, facing +z. Bone names as in 3p_setup.ske: 1/2/4/15/16/19 are the LEFT side, at x-.
// Segment lengths are those of 3p_setup.ske.
struct Joint { int bone; float x, y, z; };
const Joint kStand[] = {
    { 1, -0.105f, 0.918f, -0.001f }, { 2, -0.113f, 0.544f, 0.025f }, { 4, -0.124f, 0.090f, -0.007f },
    { 6, 0.105f, 0.918f, -0.001f }, { 7, 0.113f, 0.544f, 0.025f }, { 9, 0.124f, 0.090f, -0.007f },
    { 15, -0.075f, 1.418f, -0.000f }, { 16, -0.129f, 1.224f, 0.062f }, { 19, 0.035f, 1.147f, 0.275f },
    { 31, 0.075f, 1.418f, -0.000f }, { 32, 0.121f, 1.217f, 0.039f }, { 34, -0.051f, 1.226f, 0.259f },
    { 47, 0.000f, 1.572f, 0.015f } };
const Joint kCrouch[] = {
    { 1, -0.105f, 0.531f, -0.120f }, { 2, -0.140f, 0.531f, 0.253f }, { 4, -0.140f, 0.090f, 0.141f },
    { 6, 0.105f, 0.531f, -0.120f }, { 7, 0.136f, 0.198f, 0.050f }, { 9, 0.136f, 0.198f, -0.405f },
    { 15, -0.075f, 1.011f, 0.020f }, { 16, -0.130f, 0.831f, 0.113f }, { 19, 0.048f, 0.804f, 0.328f },
    { 31, 0.075f, 1.011f, 0.020f }, { 32, 0.121f, 0.816f, 0.083f }, { 34, -0.044f, 0.862f, 0.304f },
    { 47, 0.000f, 1.159f, 0.065f } };
const Joint kProne[] = {
    { 1, -0.105f, 0.169f, -0.050f }, { 2, -0.157f, 0.117f, -0.418f }, { 4, -0.199f, 0.117f, -0.871f },
    { 6, 0.105f, 0.169f, -0.050f }, { 7, 0.157f, 0.117f, -0.418f }, { 9, 0.199f, 0.117f, -0.871f },
    { 15, -0.075f, 0.304f, 0.431f }, { 16, -0.174f, 0.139f, 0.515f }, { 19, 0.031f, 0.185f, 0.700f },
    { 31, 0.075f, 0.304f, 0.431f }, { 32, 0.174f, 0.138f, 0.514f }, { 34, -0.030f, 0.185f, 0.700f },
    { 47, 0.000f, 0.384f, 0.564f } };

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
void startDeath(anim::RagDoll& body, int bone, const Vec3& direction, float power)
{
    body.m_headHit = bone == 47;
    if (body.deathModelOn())
    {
        body.startDeath(bone, direction, power);
        return;
    }
    const float length = sqrtf(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
    const float k = length > 0.0f ? anim::ragdoll_settings::tuning().kickSpeed / length : 0.0f;
    body.addDeathKick(bone, make(direction.x * k, direction.y * k, direction.z * k));
}

// One state on its way from the server to the client.
struct Packet { int due; unsigned int bits; std::vector<unsigned char> data; };

void print(const char* who, float t, anim::RagDoll& body)
{
    std::printf("%s%.3f", who, t);
    for (int i = 0; i < 13; ++i)
    {
        Vec3 p = make(0.0f, 0.0f, 0.0f);
        body.getParticlePosition(kStand[i].bone, p);
        std::printf(" %d %.3f %.3f %.3f", kStand[i].bone, p.x, p.y, p.z);
    }
    std::printf("\n");
}

} // namespace

// Arguments: <ragDoll script dir> <stand|crouch|prone> <hit bone> <dir x> <dir y> <dir z> <power>
//            [terrain 0-5] [speed m/s] [move yaw deg] [seconds] [net 0|1] [seed] [body yaw deg]
// Prints "t bone x y z ..." per 1/30 s. With net 1 that is the joined client's body, and lines that
// start with S are the server's.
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
    // SIM_TUNE="name=value ..." sets death model values; deathModel=0 is the behaviour before it.
    if (const char* tune = std::getenv("SIM_TUNE"))
    {
        anim::ragdoll_settings::Tuning& t = anim::ragdoll_settings::tuning();
        const struct { const char* name; float* value; } values[] = {
            { "deathModel", &t.deathModel }, { "deathTime", &t.deathTime }, { "buckleSpeed", &t.buckleSpeed },
            { "buckleTime", &t.buckleTime }, { "armStrength", &t.armStrength }, { "armTorsoWidth", &t.armTorsoWidth }, { "armTorsoDepth", &t.armTorsoDepth },
            { "jointDamping", &t.jointDamping }, { "jointDampingDown", &t.jointDampingDown },
            { "legKickDamping", &t.legKickDamping }, { "kneeRate", &t.kneeRate },
            { "kneeGroundRate", &t.kneeGroundRate }, { "kneeMin", &t.kneeMin }, { "kneeSide", &t.kneeSide },
            { "kneeHyper", &t.kneeHyper }, { "hipRate", &t.hipRate }, { "deathKneeRate", &t.deathKneeRate }, { "kneeLie", &t.kneeLie }, { "kickSpeed", &t.kickSpeed }
        };
        std::istringstream list(tune);
        for (std::string item; list >> item;)
            for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
                if (item.compare(0, item.find('='), values[i].name) == 0)
                    *values[i].value = static_cast<float>(atof(item.substr(item.find('=') + 1).c_str()));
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
    const float power = static_cast<float>(atof(argv[7]));
    terrain = argc > 8 ? atoi(argv[8]) : 0;
    const float speed = argc > 9 ? static_cast<float>(atof(argv[9])) : poseName == "run" ? 6.0f : 0.0f;
    const float moveYaw = (argc > 10 ? static_cast<float>(atof(argv[10])) : 0.0f) * 0.0174533f;
    const float seconds = argc > 11 ? static_cast<float>(atof(argv[11])) : 4.0f;
    const bool net = argc > 12 && atoi(argv[12]) != 0;
    unsigned int seed = argc > 13 ? static_cast<unsigned int>(atoi(argv[13])) : 0u;
    const float yaw = (argc > 14 ? static_cast<float>(atof(argv[14])) : 0.0f) * 0.0174533f;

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
        float jitter[3] = { 0.0f, 0.0f, 0.0f };
        const bool limb = joints[i].bone == 16 || joints[i].bone == 19 || joints[i].bone == 32
                          || joints[i].bone == 34 || joints[i].bone == 47;
        for (int axis = 0; seed && axis < 3; ++axis)
        {
            seed = seed * 1664525u + 1013904223u;
            jitter[axis] = (static_cast<float>(seed >> 16) / 65535.0f - 0.5f) * (limb ? 0.08f : 0.02f);
        }
        transforms[joints[i].bone].m[12] = joints[i].x + jitter[0];
        transforms[joints[i].bone].m[13] = joints[i].y + jitter[1] + heightAt(joints[i].x, joints[i].z);
        transforms[joints[i].bone].m[14] = joints[i].z + jitter[2];
    }
    Mat4 place = Mat4::getIdentity();
    place.m[0] = cosf(yaw);
    place.m[2] = -sinf(yaw);
    place.m[8] = sinf(yaw);
    place.m[10] = cosf(yaw);
    const Vec3 velocity = make(speed * sinf(yaw + moveYaw), 0.0f, speed * cosf(yaw + moveYaw));

    anim::RagDoll* const server = new anim::RagDoll(*t);
    server->m_skeleton = skeleton;
    server->reset(place, velocity);
    startDeath(*server, hitBone, hitDir, power);

    anim::RagDoll* client = 0;
    if (net)
    {
        client = new anim::RagDoll(*t);
        client->m_skeleton = skeleton;
        client->reset(place, velocity);
        client->setIsClient(true);                       // as enableRagDoll does
        startDeath(*client, hitBone, hitDir, power);
    }

    static const int kSendEvery = 4;                     // 30 states a second
    static const int kLatency = 12;                      // 100 ms
    static const int kSendTicks = 120;                   // [assumption] the server sends for 1 s
    std::vector<Packet> wire;
    size_t next = 0;
    int tick = 0;
    for (int frame = 0; frame <= static_cast<int>(seconds * 30.0f); ++frame)
    {
        print("", frame / 30.0f, client ? *client : *server);
        if (client)
            print("S", frame / 30.0f, *server);
        for (int i = 0; i < 4; ++i, ++tick)
        {
            if (client && tick < kSendTicks && tick % kSendEvery == 0)
            {
                static unsigned char buffer[2048];
                dice::hfe::io::BitStream out(buffer, sizeof(buffer));
                server->writeCurrentState(&out);
                Packet packet;
                packet.due = tick + kLatency;
                packet.bits = out.getBitPosition();
                packet.data.assign(buffer, buffer + (packet.bits + 7) / 8);
                wire.push_back(packet);
            }
            while (client && next < wire.size() && wire[next].due <= tick)
            {
                dice::hfe::io::BitStream in(2048u);
                in.writeBits(wire[next].data.data(), wire[next].bits);
                in.setReadMode();
                client->readCurrentState(&in);
                ++next;
            }
            server->update(1.0f / 120.0f);
            if (client)
                client->update(1.0f / 120.0f);
        }
    }
    return 0;
}
