// [TEMP] [CHOSEN, not recovered] Content-free fixtures for ragdoll debug dispatch.
#include "../BF2/Animation/BoneAnimation/RagDoll.h"
#include "../BF2/Animation/BoneAnimation/RagDollTemplate.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Game/Utility/Vars.h"
#include "../BF2/GeomMisc/DebugRenderer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include <csignal>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace dice::hfe;
using dice::anim::RagDoll;
using dice::anim::RagDollTemplate;

namespace {
int failures;
std::string calls;
void check(bool value, const char* name)
{
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.00001f; }

// Model only the cylinder's attested colour slot. The queried face deliberately
// differs from the acquired IBase pointer, so dispatch must use the query result.
struct CylinderFace
{
    void* const* table;
    void* slots[64] = {};
    Vec4 colour = {};
    unsigned writes = 0;
    CylinderFace() : table(slots)
    {
        for (void*& entry : slots) entry = reinterpret_cast<void*>(&unexpected);
#if defined(_MSC_VER) || defined(BF2_STATIC_PLUGINS)
        slots[62] = reinterpret_cast<void*>(&setColour);
#else
        slots[63] = reinterpret_cast<void*>(&setColour);
#endif
    }
    static void unexpected() { std::abort(); }
    static void setColour(CylinderFace* self, const Vec4& colour)
    {
        calls += 'C'; self->colour = colour; ++self->writes;
    }
};

struct Geometry : IBase
{
    CylinderFace face;
    bool supportsColour = true;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int iid) const override
    {
        calls += 'I';
        check(iid == 80007u, "cylinder IID 80007");
        return supportsColour ? const_cast<CylinderFace*>(&face) : nullptr;
    }
};

struct Renderer : geom::IDebugRenderer
{
    Geometry geometry;
    std::vector<Mat4> segments;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    void flush() override { std::abort(); }
    void queueGeometry(unsigned int cid, const Mat4& matrix, const std::string& technique) override
    {
        calls += 'Q';
        check(cid == 81016u, "queued cylinder template CID 81016");
        check(technique.empty(), "empty technique");
        segments.push_back(matrix);
    }
    void* acquireGeometry(unsigned int cid) override
    {
        calls += 'A';
        check(cid == 81016u, "acquired cylinder template CID 81016");
        return &geometry;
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
        check(name == "DebugRenderer", "named singleton lookup");
        return ClassManager::getSingleton(name);
    }
};

void matrix(const Mat4& actual, const Mat4& expected)
{
    for (unsigned i = 0; i < 16; ++i)
        check(near(actual.m[i], expected.m[i]), "cylinder transform");
}

void faultSignal(int signal) { std::_Exit(64 + signal); }
template<class Function> void requiresRenderer(Function function)
{
    const pid_t child = fork();
    check(child >= 0, "fork absent-renderer check");
    if (child == 0)
    {
        const rlimit noCore = {0, 0};
        setrlimit(RLIMIT_CORE, &noCore);
        std::signal(SIGSEGV, faultSignal);
        std::signal(SIGBUS, faultSignal);
        function();
        std::_Exit(0);
    }
    if (child > 0)
    {
        int status = 0;
        check(waitpid(child, &status, 0) == child, "wait absent-renderer check");
        check(WIFEXITED(status) && (WEXITSTATUS(status) == 64 + SIGSEGV ||
                                   WEXITSTATUS(status) == 64 + SIGBUS),
              "absent renderer faults at use, without a pure virtual abort");
    }
}
}

namespace dice { namespace hfe {
ClassManager* classManager = nullptr;
// Cache defaults without the console or game startup; each handle retains its own value.
int* Vars::getInt(const char* name, int value)
{
    static std::map<std::string, int> values;
    return &values.emplace(name, value).first->second;
}
float* Vars::getFloat(const char* name, float value)
{
    static std::map<std::string, float> values;
    return &values.emplace(name, value).first->second;
}
} }

int main()
{
    Registry registry;
    classManager = &registry;
    Renderer renderer;
    IBase* singleton = &renderer;
    const SingletonRegInfo info = {"DebugRenderer", &singleton, 0, 0, 4};
    registry.registerSingleton(info);
    RagDollTemplate definition;
    check(definition.m_lockedBones.size() == 128 && definition.m_linkModes.size() == 128,
          "ragdoll creates 128 bone-lock and link entries");
    bool defaultIndexes = true;
    for (int i = 0; i < 128; ++i)
        defaultIndexes = defaultIndexes && definition.findParticleIndex(i) == -1
                         && !definition.m_lockedBones[i] && definition.m_linkModes[i] == 0;
    check(defaultIndexes, "ragdoll index accessor reads the initialized array after the registry");
    RagDoll ragdoll(definition);
    const Vec3 from = {2, 3, 4}, to = {2, 3, 10};
    const Vec4 colour = {0.25f, 0.5f, 0.75f, 0.125f};
    calls.clear();
    ragdoll.drawDebugLine(from, to, colour);
    check(calls == "SQAIC", "line lookup, queue, acquire, query, colour order");
    check(renderer.segments.size() == 1, "one debug segment");
    const Mat4 alongZ = {{0.002f,0,0,0, 0,0.002f,0,0, 0,0,6,0, 2,3,7,1}};
    if (renderer.segments.size() == 1) matrix(renderer.segments[0], alongZ);
    const Vec4& actual = renderer.geometry.face.colour;
    check(actual.x == colour.x && actual.y == colour.y && actual.z == colour.z && actual.w == colour.w,
          "caller colour reaches queried cylinder face");
    check(renderer.geometry.face.writes == 1, "one cylinder colour write");

    renderer.geometry.supportsColour = false;
    calls.clear();
    ragdoll.drawDebugLine(from, to, colour);
    check(calls == "SQAI" && renderer.geometry.face.writes == 1, "absent IID skips only colour");
    renderer.geometry.supportsColour = true;

    ragdoll.m_particles.emplace_back(from, 0, 1, 0.1f);
    ragdoll.m_particles.emplace_back(to, 1, 1, 0.1f);
    ragdoll.m_particles.emplace_back(Vec3{2,9,10}, 2, 1, 0.1f);
    definition.m_distanceConstraints.push_back({0, 1, 99});
    definition.m_distanceConstraints.push_back({1, 2, 88});
    renderer.segments.clear(); calls.clear();
    ragdoll.drawConstraints();
    check(calls == "SQAICQAIC", "constraints look up once and submit in list order");
    check(renderer.segments.size() == 2, "two distance constraints");
    if (renderer.segments.size() == 2)
    {
        matrix(renderer.segments[0], alongZ);
        const Mat4 alongY = {{0.002f,0,0,0, 0,0,-0.002f,0, 0,6,0,0, 2,6,10,1}};
        matrix(renderer.segments[1], alongY);
    }
    check(actual.x == 1 && actual.y == 0 && actual.z == 0 && actual.w == 1,
          "constraint colour is opaque red");

    // ELF 0x8343F40 / 0x83458D0 and BF2.exe 0x7E7160 have no renderer null guard.
    registry.unregisterSingleton("DebugRenderer");
    requiresRenderer([&] { ragdoll.drawDebugLine(from, to, colour); });
    requiresRenderer([&] { ragdoll.drawConstraints(); });
    definition.m_distanceConstraints.clear(); calls.clear();
    ragdoll.drawConstraints();
    check(calls == "S", "empty constraints still look up, never dereference absent renderer");
    classManager = nullptr;
    std::printf("ragdoll debug DEDICATED=%d: %d failures\n", DEDICATED, failures);
    return failures ? 1 : 0;
}
