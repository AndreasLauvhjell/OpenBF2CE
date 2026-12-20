// [TEMP] [CHOSEN, not recovered] Real camera cases with the existing culler setup.
#include <cstdio>
#if !defined(_WIN32)
#include "object_phase_state.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "fixture_blocks.h"
#include "../../BF2/Game/Objects/CameraTemplate.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include <cmath>
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
using namespace retail_seam;
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace world { extern ResponsePhysicsManager* responsePhysicsManager; } } }
namespace {
unsigned checks, failures;
void check(bool value, const char* name)
{ ++checks; if (!value) { ++failures; std::fprintf(stderr, "FAIL %s\n", name); } }
struct Logic : CoolingLogicBoundary { bool isServer() const override { return true; } };
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* old = responsePhysicsManager;
    ResponseScope() { responsePhysicsManager = &responses; }
    ~ResponseScope() { responsePhysicsManager = old; }
};
struct Environment {
    PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor{&anchorTemplate};
    ExitGameQuery query;
    Logic logic;
    IGame* oldGame = game;
    IGameLogic* oldLogic = gameLogic;
    Environment() { game = &query; gameLogic = &logic; }
    ~Environment() { game = oldGame; gameLogic = oldLogic; }
};
struct ReplayCamera : Camera {
    explicit ReplayCamera(const CameraTemplate* t) : Camera(t) {}
    ~ReplayCamera() { Object::destroy(false); }
};
void cameraCases()
{
    Environment environment;
    CameraTemplate objectTemplate;
    ReplayCamera camera(&objectTemplate);
    setCameraPhaseState(camera, {false, 1, 1, 1, 9});
    camera.updateCameraRecoil(0);
    auto state = cameraPhaseState(camera);
    check(!state.enabled && state.phase == 0 && state.value == 0, "081DC255 disabled clears phase/value");
    setCameraPhaseState(camera, {true, 1, 1, 1, 9});
    camera.updateCameraRecoil(0.000000007450580596923828125f);
    state = cameraPhaseState(camera);
    check(!state.enabled && state.phase == 0 && state.value == 0, "081DC1FF live crossing retires impulse");
    setCameraPhaseState(camera, {true, 1, 1, 0, 9});
    camera.updateCameraRecoil(0);
    state = cameraPhaseState(camera);
    check(state.enabled && state.phase == 0 && state.value == 0, "081DC209 equality keeps impulse enabled");
    setCameraPhaseState(camera, {true, 1, 1, std::numeric_limits<float>::quiet_NaN(), 9});
    camera.updateCameraRecoil(0);
    state = cameraPhaseState(camera);
    check(state.enabled && std::isnan(state.phase) && std::isnan(state.value), "081DC209 unordered keeps impulse enabled");
}
}
int main(int argc,char** argv)
{
    return retail_seam::runFixtureBlocks(argc,argv,"object phase fixture",{{"cameraCases",cameraCases}},checks,failures);
}
#else
int main() { std::fputs("object phase fixture requires the native POSIX replay environment\n", stderr); return 77; }
#endif
