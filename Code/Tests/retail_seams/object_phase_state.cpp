// [TEMP] [CHOSEN, not recovered] Access only; production methods remain linked.
#include "object_phase_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(CameraPhaseEnabled, Camera, bool, m_updateCameraRecoil)
RETAIL_MEMBER(CameraPhaseSpeed, Camera, float, m_recoilImpulseSpeed)
RETAIL_MEMBER(CameraPhaseSize, Camera, float, m_recoilImpulseSize)
RETAIL_MEMBER(CameraPhasePosition, Camera, float, m_cameraRecoilX)
RETAIL_MEMBER(CameraPhaseValue, Camera, float, m_cameraRecoilY)
RETAIL_MEMBER(SpawnerPhaseDelay, ObjectSpawner, float, m_spawnDelay)
RETAIL_MEMBER(WheelPhaseValue, WheelSound, float, m_value)
RETAIL_MEMBER(WheelPhaseSound, WheelSound, ISound*, m_sound)
RETAIL_MEMBER(SoldierRecoilItem, Soldier, int, m_activeItemIndex)
} using namespace access;
CameraPhaseState cameraPhaseState(const Camera& c)
{ return {c.*member(CameraPhaseEnabled{}), c.*member(CameraPhaseSpeed{}), c.*member(CameraPhaseSize{}), c.*member(CameraPhasePosition{}), c.*member(CameraPhaseValue{})}; }
void setCameraPhaseState(Camera& c, const CameraPhaseState& s)
{
    c.*member(CameraPhaseEnabled{}) = s.enabled; c.*member(CameraPhaseSpeed{}) = s.speed;
    c.*member(CameraPhaseSize{}) = s.size; c.*member(CameraPhasePosition{}) = s.phase;
    c.*member(CameraPhaseValue{}) = s.value;
}
float spawnerDelay(const ObjectSpawner& o) { return o.*member(SpawnerPhaseDelay{}); }
void calculateSpawnerDelay(ObjectSpawner& o) { o.calcSpawnDelay(); }
float wheelValue(const WheelSound& o) { return o.*member(WheelPhaseValue{}); }
ISound* exchangeWheelSound(WheelSound& o, ISound* value)
{ ISound*& slot = o.*member(WheelPhaseSound{}); ISound* old = slot; slot = value; return old; }
void updateWheelSound(WheelSound& o, float dt) { o.update(dt); }
void setSoldierRecoilItem(Soldier& s, int item) { s.*member(SoldierRecoilItem{}) = item; }
bf2x87::Real soldierPitchRecoil(Soldier& s)
{
#if DEDICATED && !defined(_MSC_VER)
    return s.getRecoilExtended(true);
#else
    return static_cast<bf2x87::Real>(s.getPitchRecoil());
#endif
}
}
