// [TEMP] [CHOSEN, not recovered] Content-free checks of recovered helper contracts.
#include "Animation/BoneAnimation/AnimationSystem.h"
#include "Animation/BoneAnimation/AnimationManager.h"
#include "Animation/BoneAnimation/Bundle.h"
#include "Animation/BoneAnimation/TriggerManager.h"
#include "Core/System.h"
#include "Core/ClassManager.h"
#include "Core/Ids.h"
#include "Core/Debug.h"
#include "Core/Registry.h"
#include "Core/StringUtil.h"
#include "Game/GameLogic/CombatArea.h"
#include "Game/GameLogic/CombatAreaManager.h"
#include "Game/Objects/Base/Camera.h"
#include "Game/Objects/Fx/EffectProperties.h"
#include "Game/Objects/Fx/ParticleSystemTemplates.h"
#include "Game/Objects/RotationalBundleTemplate.h"
#include "Game/Objects/Game/KitTemplate.h"
#include "Game/Objects/Object.h"
#include "Game/Objects/Base/SimpleObjectTemplate.h"
#include "Game/Utility/Misc.h"
#include "Game/Utility/BuildNrUtil.h"
#include "Game/Persistence/SimpleTokenizer.h"
#include "Game/Python/PythonHost.h"
#include "Scene/Object/WorldObjTemplPortal/PortalEvent.h"
#include "IO/Network/NetworkLayer/Socket/UDPSocket.h"
#include "Sound/BfSound.h"
#include "Physics/PhysicsUtil.h"
#include "Scene/Object/ObjectPredicator.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include <csignal>
#include <cstdlib>

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { extern ClassManager* classManager; } }
namespace dice { namespace hfe { namespace world {
void getRagDollBoneIndex(int, int&, int&);
} } }
namespace {
int checks = 0, failures = 0;
struct FileChanges : io::FileChangeManager
{
    int removals = 0;
    bool removeListener(io::IFileChangeListener*) override { ++removals; return false; }
};
struct ClassManagerScope
{
    ClassManager manager;
    ClassManager* previous;
    ClassManagerScope() : previous(classManager) { classManager = &manager; }
    ~ClassManagerScope() { classManager = previous; }
};
void check(bool value, const char* text)
{
    ++checks;
    if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", text); }
}

void clocks()
{
    WorldPref::setWorldMapSizeX(17.75f);
    WorldPref::setWorldMapSizeZ(-3.5f);
    check(WorldPref::getWorldMapSizeX() == 17.75f && WorldPref::getWorldMapIntSizeX() == 17 &&
          WorldPref::getWorldMapSizeZ() == -3.5f && WorldPref::getWorldMapIntSizeZ() == -3,
          "world dimensions retain fractions and truncate integer copies");
    WorldPref::resetWorldTime(10.0);
    WorldPref::advanceTime(0.25);
    WorldPref::advanceTime(-1.0);
    check(WorldPref::getWorldTime() == 10.25 && WorldPref::getFrameTime() == 0.25,
          "negative interval preserves frame and world time");
    WorldPref::advanceTime(-0.0);
    check(std::signbit(WorldPref::getFrameTime()) && WorldPref::getWorldTime() == 10.25,
          "negative zero is an accepted frame interval");
    WorldPref::advanceTime(std::numeric_limits<double>::quiet_NaN());
    check(std::isnan(WorldPref::getFrameTime()) && std::isnan(WorldPref::getWorldTime()),
          "unordered interval propagates to both clocks");
    WorldPref::resetWorldTime(0);
}

void arithmetic()
{
    const struct { float initial, target, step, expected; } cases[] = {
        { 0, 1, .25f, .25f }, { 0, 1, 2, 1 }, { 1, 0, .25f, .75f },
        { 1, 0, 2, 0 }, { 1, 1, 2, 1 }, { 0, 1, -2, -2 }, { 1, 0, -2, 3 }
    };
    for (const auto& c : cases) {
        float value = c.initial;
        dice::anim::smoothSet(value, c.target, c.step);
        check(value == c.expected, "smoothSet preserves signed-step and overshoot behavior");
    }
    float value = 3;
    dice::anim::smoothSet(value, std::numeric_limits<float>::quiet_NaN(), 1);
    check(value == 3, "unordered target leaves smoothSet value unchanged");
    float position = -9, velocity = -9;
    implicitEulerSpring(position, velocity, .5f, 2, 3, 4, 5);
    check(std::fabs(velocity - (-19.75f / 1.75f)) < .00001f &&
          std::fabs(position - .5f * (5 - 19.75f / 1.75f)) < .00001f,
          "implicit spring uses original coefficients and output ordering");
    CombatAreaManager manager;
    CombatArea area;
    check(manager.calculateCircumferenceSqrs(&area) == -1, "empty circumference is negative one");
    area.m_points.push_back({ 0, 0 });
    check(manager.calculateCircumferenceSqrs(&area) == 0, "one-point circumference is zero");
    area.m_points.push_back({ 3, 4 });
    area.m_points.push_back({ 3, 0 });
    check(manager.calculateCircumferenceSqrs(&area) == 41, "circumference omits implicit closing edge");
    area.m_points.push_back({ 0, 0 });
    check(manager.calculateCircumferenceSqrs(&area) == 50, "repeated first vertex closes circumference");
}

void templates()
{
    ClassManagerScope registry;
    EffectProperties properties;
    check(!properties.effectPropertiesForceUsed(), "effect flags start clear");
    for (int i = 0; i < 6; ++i) {
        properties.m_used[i] = 1;
        check(properties.effectPropertiesForceUsed(), "each explicit-use flag enables force-used");
        properties.m_used[i] = 0;
    }
    RotationalBundleTemplate rotational;
    for (int axis = 0; axis < 3; ++axis) {
        for (int input : { -1, 0, 1, 2, 3, 4, 5, 6, 64 }) {
            rotational.setInputToYaw(io::PINone);
            rotational.setInputToPitch(io::PINone);
            rotational.setInputToRoll(io::PINone);
            const io::PlayerInputMap binding = static_cast<io::PlayerInputMap>(input);
            if (axis == 0) rotational.setInputToYaw(binding);
            if (axis == 1) rotational.setInputToPitch(binding);
            if (axis == 2) rotational.setInputToRoll(binding);
            check(rotational.getPotentiallyMouseControlled() ==
                  (input == 1 || input == 2 || input == 4 || input == 5),
                  "mouse control recognizes four bindings on each axis");
        }
    }
    MeshParticleSystemTemplate mesh;
    ParticleSystemEmitterTemplate emitter;
    NonScreenAlignedParticleSystemTemplate nonscreen;
    SpriteParticleSystemTemplate sprite;
    TrailSystemTemplate trail;
    check(!mesh.ParticleSystemTemplateBase::readBinary(0) &&
          !mesh.ParticleSystemTemplateBase::writeBinary(0), "base particle binary hooks refuse streams");
    check(!mesh.SpriteParticleSystemTemplateBase::readBinary(0) &&
          !mesh.SpriteParticleSystemTemplateBase::writeBinary(0), "sprite base binary hooks refuse streams");
    ObjectTemplate* objects[] = { &mesh, &emitter, &nonscreen, &sprite, &trail };
    for (ObjectTemplate* object : objects)
        check(!object->readBinary(0) && !object->writeBinary(0), "particle binary hooks refuse null streams");
}

void stringsAndManagers()
{
    check(floatToString(1.25f) == "1.250000000000" && floatToString(-0.0f) == "-0.000000000000",
          "float formatting retains twelve places and negative zero");
    check(isCDInTray() && getCDKey("unused").empty() && cryptCDKey("synthetic").empty(),
          "Linux dedicated key and media helpers retain shipped constants");
    for (const char* value : { "", "x9392", "X9392a", "prefix x9392a" })
        check(!isStringCrypted(value), "encrypted prefix requires case-sensitive leading bytes and payload");
    check(isStringCrypted("x9392a") && isStringCrypted(std::string("x9392\0", 6)),
          "encrypted prefix permits an embedded-zero payload");
    check(getRegistryKeyNameFromModName("XPACK") == "Battlefield 2 Special Forces" &&
          getXPackProductID("xPaCk") == 1256 && getXPackProductID("mods/xpack") == -1 &&
          getRegistryKeyNameFromModName("bf2").empty(), "expansion identifiers recognize only bare mod names");
    std::string preserved("unchanged");
    check(!registry->getStringErrorCheck(RegKeyLocalMachine, "unused", &preserved) && preserved == "unchanged",
          "dedicated registry error check preserves output without reading configuration");
    check(!registry->getStringErrorCheck(RegKeyCurrentUser, "unused", 0), "registry refusal accepts null output");
    SimpleTokenizer tokenizer;
    check(tokenizer.mid("abcde", 1, 99) == "bcde" && tokenizer.mid("abc", 3, 1).empty(),
          "substring clips count and permits end position");
    bool threw = false;
    try { tokenizer.mid("abc", 4, 1); } catch (const std::out_of_range&) { threw = true; }
    check(threw, "substring rejects position past end");
    std::vector<std::string> names{ "sentinel" };
    dice::anim::BundleManager bundles(0);
    bundles.createBundle("second");
    bundles.createBundle("first");
    bundles.getBundles(names);
    dice::anim::TriggerManager triggers(0);
    triggers.createTrigger("Trigger", "root");
    triggers.getTriggers(names);
    FileChanges changes;
    io::FileChangeManager* previous = io::fileChangeManager;
    io::fileChangeManager = &changes;
    {
        dice::anim::AnimationManager animations;
        animations.getAnimation("unloaded.baf");
        animations.getAnimations(names);
    }
    io::fileChangeManager = previous;
    check(changes.removals == 1, "animation enumeration retains manager listener ownership");
    check(names == std::vector<std::string>{ "sentinel" }, "manager enumeration preserves caller vector");
    dice::anim::Bundle bundle(0);
    bundle.readBinary(0);
    bundle.writeBinary(0);
    check(bundle.length == 1 && bundle.m_animations.empty(), "bundle binary hooks leave state unchanged");
    check(python::pythonHost()->execute("raise RuntimeError") == "tl: This was only a debug feature!",
          "Python debug hook returns text without interpreter startup");
}

void otherHelpers()
{
    for (int bone = -2; bone <= 49; ++bone) {
        int first = 99, second = 99;
        getRagDollBoneIndex(bone, first, second);
        const int expected[] = { 6,1,2,2,6,6,6,7,7,6,6,15,15,6,6,15,6,16,6,6,6,6,6,6,
                                 6,6,6,6,6,6,6,31,6,32,6,6,6,6,6,6,6,6,6,6,6,6,6,47 };
        check(first == (bone >= 0 && bone < 48 ? expected[bone] : 6) &&
              second == (bone == 11 || bone == 12 ? 31 : -1), "ragdoll index table and defaults");
    }
    int first = 0, second = 0;
    PortalEvent event(PORTAL_EVENT_ENTER_SECTOR, reinterpret_cast<IObject*>(&first),
                      reinterpret_cast<IObject*>(&second), 7);
    check(event.getPassingObject() == reinterpret_cast<IObject*>(&first) &&
          event.getPortalObject() == reinterpret_cast<IObject*>(&second), "portal accessors preserve borrowed pointer identity");
    IBfSound* previous = g_bfSound;
    g_bfSound = 0;
    check(getSoundEngineAccess() == 0, "sound accessor tolerates an absent facade");
    BfSoundNull sound;
    g_bfSound = &sound;
    check(getSoundEngineAccess() == sound.engine(), "sound accessor queries the active facade");
    g_bfSound = previous;
    io::UDPSocket socket;
    std::vector<io::ISocket::Address> addresses;
    turnOffAllDebug(DebugTypeError);
    check(!socket.getNonLocalInterfaceList(addresses), "filtered interface query reports an empty input list");
    addresses.push_back(io::ISocket::Address());
    check(socket.getNonLocalInterfaceList(addresses) && addresses.size() == 1,
          "filtered interface query preserves existing entries");
    turnOnAllDebug(DebugTypeError);
    const pid_t child = fork();
    if (child == 0) {
        const rlimit limit = { 0, 0 }; setrlimit(RLIMIT_CORE, &limit);
        KitTemplate kit;
        kit.makeScript(0);
        std::_Exit(91);
    }
    int status = 0;
    check(child > 0 && waitpid(child, &status, 0) == child && WIFSIGNALED(status) &&
          WTERMSIG(status) == SIGABRT, "dedicated kit serialization keeps the original unconditional abort");
    Py_Initialize();
    check(!python::pythonHost()->exceptionOccured(), "Python exception query starts clear");
    PyErr_SetString(PyExc_RuntimeError, "synthetic exception");
    check(python::pythonHost()->exceptionOccured(), "Python exception query sees a pending exception");
    python::pythonHost()->clearExceptions();
    check(!python::pythonHost()->exceptionOccured(), "Python exception clear removes the pending exception");
    Py_Finalize();
}

struct QueryTemplate : SimpleObjectTemplate
{
    unsigned int id;
    mutable int reads = 0;
    explicit QueryTemplate(unsigned int value) : id(value) {}
    unsigned int getClassID() const override { ++reads; return id; }
};
std::vector<int> queries;
struct QueryObject : Object
{
    int id;
    bool pco = false;
    mutable int interfaceReads = 0;
    QueryObject(QueryTemplate* value, int number) : Object(value), id(number)
    { m_flags = 0x01000100; }
    void link(QueryObject* parent, QueryObject* child, QueryObject* sibling)
    {
        m_parent = parent; m_child = child; m_sibling = sibling; m_cachedRootParent = 0;
        if (parent) m_flags &= ~0x01000000u;
    }
    void* queryInterface(unsigned int iid) const override
    {
        ++interfaceReads;
        if (iid == IID_IPlayerControlObject) return pco ? const_cast<QueryObject*>(this) : 0;
        return Object::queryInterface(iid);
    }
    IBase* queryComponent(unsigned int classId, unsigned int iid) override
    {
        check(classId == IID_IResponsePhysics && iid == IID_IResponsePhysics,
              "flag diagnostics query the original response-physics IDs");
        queries.push_back(id);
        return 0;
    }
};

void predicatesAndTraversal()
{
    // [TEMP] Process-lifetime objects avoid production teardown, which requires ObjectManager registration.
    auto* ordinary = new QueryTemplate(CID_SimpleObjectTemplate);
    auto* soldier = new QueryTemplate(CID_SoldierTemplate);
    auto* root = new QueryObject(ordinary, 0);
    auto* first = new QueryObject(ordinary, 1);
    auto* next = new QueryObject(soldier, 2);
    auto* ignored = new QueryObject(ordinary, 3);
    root->link(0, first, 0);
    first->link(root, 0, next);
    next->link(root, 0, 0);
    IgnorePredicator predicator;
    predicator.m_ignoredRoot = root;
    predicator.m_flags = 0x100;
    predicator.m_ignoreSoldiers = true;
    check(!predicator.predicate(next) && soldier->reads == 0,
          "ignored root rejects before the optional template query");
    predicator.m_ignoredRoot = ignored;
    check(predicator.predicate(first) && !predicator.predicate(next),
          "root filter accepts ordinary descendants and can exclude soldiers");
    predicator.m_ignoreSoldiers = false;
    check(predicator.predicate(next), "soldier filtering is optional");
    predicator.m_flags = 0x101;
    check(!predicator.predicate(first), "root filter requires every requested flag");
    PCOIgnorePredicator pcos;
    pcos.m_ignoredRoot = ignored; pcos.m_flags = 0x100; pcos.m_ignoreSoldiers = false;
    root->pco = true; first->pco = true;
    check(pcos.predicate(root) && !pcos.predicate(first), "PCO ignore filter accepts only root PCOs");
    root->pco = false;
    check(!pcos.predicate(root), "root object still needs the PCO interface");
    queries.clear();
    dumpFlags(root);
    check(queries == std::vector<int>({ 0, 1, 2 }), "flag diagnostics visit root and sibling chains in order");
    dumpObjectHierarchy(root);
    printSpringStates(root);
    check(queries == std::vector<int>({ 0, 1, 2 }), "other diagnostic traversals do not query components");
}
}

int main()
{
    clocks(); arithmetic(); templates(); stringsAndManagers(); otherHelpers(); predicatesAndTraversal();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
