// [TEMP] [CHOSEN, not recovered] Synthetic meshes and a shared debug-renderer provider.
// Exercises Skeleton's ELF 0x0834EFD0 and 0x08350150 without game content.
#include "../../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Game/Utility/Vars.h"
#include "../../BF2/GeomMisc/DebugRenderer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace dice::hfe;
using dice::anim::Skeleton;

namespace {
int failures;
int selectedBone = -1;
std::string calls;
std::vector<std::string> variables;
void check(bool value, const char* name)
{
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.00001f; }

// Only the attested geometry name/colour adapter slots are modeled here.
struct MeshFace
{
    void* const* table;
    void* slots[64] = {};
    std::string name = "initial";
    Vec4 colour = {};
    unsigned writes = 0;
    MeshFace() : table(slots)
    {
        for (void*& slot : slots) slot = reinterpret_cast<void*>(&unexpected);
        slots[0x6C / 4] = reinterpret_cast<void*>(&setName);
        slots[0xFC / 4] = reinterpret_cast<void*>(&setColour);
    }
    static void unexpected() { std::abort(); }
    static void setName(MeshFace* self, const std::string& name)
    { calls += 'N'; self->name = name; }
    static void setColour(MeshFace* self, const Vec4& colour)
    { calls += 'C'; self->colour = colour; ++self->writes; }
};

struct Geometry : IBase
{
    MeshFace face;
    bool supportsColour = true;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int iid) const override
    {
        calls += 'I';
        check(iid == 80007u, "colour interface IID");
        return supportsColour ? const_cast<MeshFace*>(&face) : nullptr;
    }
};

struct Renderer : geom::IDebugRenderer
{
    struct Entry { unsigned int cid; Mat4 matrix; };
    Geometry cylinder;
    MeshFace sphere;
    std::vector<Entry> entries;
    std::vector<unsigned int> acquisitions;
    bool collision = false;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    void flush() override { std::abort(); }
    void queueGeometry(unsigned int cid, const Mat4& matrix, const std::string& technique) override
    {
        calls += 'Q';
        check(cid == 81016u || (collision && cid == 81010u), "queued shape CID");
        check(technique.empty(), "empty queue technique");
        entries.push_back({cid, matrix});
    }
    void* acquireGeometry(unsigned int cid) override
    {
        calls += 'A'; acquisitions.push_back(cid);
        check(cid == 81016u || (collision && cid == 81010u), "acquired shape CID");
        if (!collision) return static_cast<IBase*>(&cylinder);
        return cid == 81016u ? &cylinder.face : &sphere;
    }
    void clear() override { std::abort(); }
    IBase* createGraph() override { std::abort(); }
    void* destroy(unsigned int) override { std::abort(); }
    void queueFrustum(const Frustum&, unsigned int, unsigned char) override { std::abort(); }
};

struct Registry : ClassManager
{
    IBase* getSingleton(const std::string& name) override
    {
        calls += 'S';
        check(name == "DebugRenderer", "renderer singleton name");
        return ClassManager::getSingleton(name);
    }
};

void hierarchy(Skeleton& skeleton, Renderer& renderer)
{
    skeleton.debugDraw(Mat4::getIdentity());
    check(calls == "SQAICQAICQAICQAIC", "hierarchy and parent-axis dispatch order");
    check(renderer.acquisitions == std::vector<unsigned int>(4, 81016u), "four cylinder acquisitions");
    check(renderer.entries.size() == 4, "two bones and two parent axes");
    if (renderer.entries.size() == 4)
    {
        check(near(renderer.entries[0].matrix.m[14], 0.5f) &&
              near(renderer.entries[1].matrix.m[14], 2), "hierarchy cylinder midpoints");
        check(near(renderer.entries[0].matrix.m[0], 0.005f) &&
              near(renderer.entries[2].matrix.m[10], 0.1f), "hierarchy and axis scales");
    }
    check(renderer.cylinder.face.colour.x == 1 && renderer.cylinder.face.colour.y == 1 &&
          renderer.cylinder.face.colour.z == 1 && renderer.cylinder.face.colour.w == 1,
          "parent-axis colour reaches queried face");
    renderer.cylinder.supportsColour = false;
    calls.clear();
    skeleton.debugDraw(Mat4::getIdentity());
    check(calls == "SQAIQAIQAIQAI" && renderer.cylinder.face.writes == 4,
          "missing colour interface skips only colour writes");
    skeleton.m_boneCount = 0; calls.clear();
    skeleton.debugDraw(Mat4::getIdentity());
    check(calls == "S", "empty hierarchy still looks up renderer");
}

void collision(Skeleton& skeleton, Renderer& renderer)
{
    renderer.collision = true;
    skeleton.m_vector24 = {0, 1};
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(calls == "SANANQQQQQQ", "collision acquisition, names and submission order");
    check(renderer.acquisitions == std::vector<unsigned int>({81010u, 81016u}),
          "sphere then cylinder acquisition");
    check(renderer.sphere.name.empty() && renderer.cylinder.face.name.empty(), "geometry names cleared");
    check(variables == std::vector<std::string>({"cskel-len", "cskel-rad", "cskel-ofsx",
          "cskel-ofsy", "cskel-ofsz", "cskel-bone"}), "collision variable order");
    check(renderer.entries.size() == 6, "two capsule submissions");
    if (renderer.entries.size() == 6)
    {
        for (unsigned i = 0; i < 6; ++i)
            check(renderer.entries[i].cid == (i % 3 ? 81010u : 81016u), "capsule shape order");
        check(near(renderer.entries[0].matrix.m[0], 0.25f) &&
              near(renderer.entries[3].matrix.m[0], 0.5f), "capsule radii from metadata");
    }
    renderer.entries.clear(); selectedBone = 1;
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(renderer.entries.size() == 3 && near(renderer.entries[0].matrix.m[0], 0.5f),
          "selected collision bone");
    renderer.entries.clear(); selectedBone = 99;
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(renderer.entries.size() == 6, "out-of-range selection draws all collision bones");
    skeleton.m_vector24.clear(); calls.clear();
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(calls == "SANAN", "empty collision list still acquires and names both meshes");
}
}

namespace dice { namespace hfe {
ClassManager* classManager = nullptr;
int* Vars::getInt(const char* name, int)
{ variables.push_back(name); return &selectedBone; }
float* Vars::getFloat(const char* name, float)
{ static float ignored = 123; variables.push_back(name); return &ignored; }
} }

int main(int argc, char** argv)
{
    if (argc != 2 || (std::string(argv[1]) != "hierarchy" && std::string(argv[1]) != "collision"))
        return 2;
    Registry registry;
    classManager = &registry;
    Renderer renderer;
    IBase* singleton = &renderer;
    const SingletonRegInfo info = {"DebugRenderer", &singleton, 0, 0, 4};
    registry.registerSingleton(info);
    Skeleton skeleton;
    Skeleton::BoneTemplate metadata[2];
    Skeleton::Bone bones[2];
    Mat4 transforms[2] = {Mat4::getIdentity(), Mat4::getIdentity()};
    metadata[0].m_parentIndex = -1; metadata[1].m_parentIndex = 0;
    metadata[0].m_float18 = 2; metadata[0].m_float1C = 0.25f;
    metadata[1].m_float18 = -4; metadata[1].m_float1C = 0.5f;
    transforms[0].m[14] = 1; transforms[1].m[14] = 3;
    skeleton.m_boneTemplates = metadata; skeleton.m_bones = bones;
    skeleton.m_transforms = transforms; skeleton.m_boneCount = 2;
    if (std::string(argv[1]) == "hierarchy") hierarchy(skeleton, renderer);
    else collision(skeleton, renderer);
    skeleton.m_transforms = nullptr; skeleton.m_bones = nullptr; skeleton.m_boneTemplates = nullptr;
    registry.unregisterSingleton("DebugRenderer"); classManager = nullptr;
    std::printf("skeleton debug %s DEDICATED=%d: %d failures\n", argv[1], DEDICATED, failures);
    return failures ? 1 : 0;
}
