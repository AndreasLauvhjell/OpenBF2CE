// [TEMP] [CHOSEN, not recovered] Typed access; all construction and timer updates are production bodies.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SavedRecoilPosition, WeaponBasedRecoilComp, Vec3, m_savedRelativePosition)
RETAIL_MEMBER(RecoilEnd, WeaponBasedRecoilComp, unsigned int, m_recoilEndTick)
RETAIL_MEMBER(ReturnEnd, WeaponBasedRecoilComp, unsigned int, m_returnEndTick)
RETAIL_MEMBER(RecoilPeriod, WeaponBasedRecoilCompTemplate, float, m_recoilSpeedPeriod)
RETAIL_MEMBER(ReturnPeriod, WeaponBasedRecoilCompTemplate, float, m_recoilSpeedGBPeriod)
RETAIL_MEMBER(CameraMode, Camera, int, m_viewMode)
RETAIL_MEMBER(CameraUpdate, Camera, bool, m_updateCameraRecoil)
RETAIL_MEMBER(CameraSpeed, Camera, float, m_recoilImpulseSpeed)
RETAIL_MEMBER(CameraSize, Camera, float, m_recoilImpulseSize)
RETAIL_MEMBER(CameraHorizontal, Camera, float, m_cameraRecoilX)
RETAIL_MEMBER(GraphFrames, SoldierBasedRecoilCompTemplate, int, m_recoilGraphFrameCount)
RETAIL_MEMBER(GraphExponent, SoldierBasedRecoilCompTemplate, float, m_recoilGraphExponent)
RETAIL_MEMBER(GraphMovement, SoldierBasedRecoilCompTemplate, float, m_recoilGraphTotalMovement)
RETAIL_MEMBER(GraphGoBack, SoldierBasedRecoilCompTemplate, bool, m_goBackOnRecoil)
struct GraphCall {
    using Type = void (SoldierBasedRecoilCompTemplate::*)();
    friend Type member(GraphCall);
};
template struct Expose<GraphCall,&SoldierBasedRecoilCompTemplate::calcRecoilVectors>;
} }
namespace retail_seam {
using namespace access;
void setWeaponRecoilState(WeaponBasedRecoilComp& object, const WeaponRecoilState& state)
{
    object.*member(SavedRecoilPosition{})=state.savedPosition;
    object.*member(RecoilEnd{})=state.recoilEnd;
    object.*member(ReturnEnd{})=state.returnEnd;
}
WeaponRecoilState weaponRecoilState(const WeaponBasedRecoilComp& object)
{
    return {object.*member(SavedRecoilPosition{}),object.*member(RecoilEnd{}),object.*member(ReturnEnd{})};
}
void setWeaponRecoilPeriods(WeaponBasedRecoilCompTemplate& object, float recoil, float returning)
{
    object.*member(RecoilPeriod{})=recoil;
    object.*member(ReturnPeriod{})=returning;
}
void setCameraRecoilState(Camera& object, const CameraRecoilState& state)
{
    object.*member(CameraMode{})=state.viewMode;
    object.*member(CameraUpdate{})=state.update;
    object.*member(CameraSpeed{})=state.speed;
    object.*member(CameraSize{})=state.size;
    object.*member(CameraHorizontal{})=state.horizontal;
}
CameraRecoilState cameraRecoilState(const Camera& object)
{
    return {object.*member(CameraMode{}),object.*member(CameraUpdate{}),
        object.*member(CameraSpeed{}),object.*member(CameraSize{}),
        object.*member(CameraHorizontal{})};
}
void setSoldierRecoilGraph(SoldierBasedRecoilCompTemplate& object,
                           int frames, float exponent, float movement, bool goBack)
{
    object.*member(GraphFrames{})=frames;
    object.*member(GraphExponent{})=exponent;
    object.*member(GraphMovement{})=movement;
    object.*member(GraphGoBack{})=goBack;
}
void calculateSoldierRecoilGraph(SoldierBasedRecoilCompTemplate& object)
{ (object.*member(GraphCall{}))(); }
}
