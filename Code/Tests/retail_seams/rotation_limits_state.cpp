// [TEMP] [CHOSEN, not recovered] Real rotational bundle and raw replay state.
#include "../../BF2/Game/Objects/Game/RotationalBundle.cpp"
#include "soldier_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(RotationLimitRotation,RotationalBundle,Vec3,m_currentRotation)
RETAIL_MEMBER(RotationLimitSpeed,RotationalBundle,Vec3,m_currentRotationalSpeed)
RETAIL_MEMBER(RotationLimitInput,RotationalBundle,Vec3,m_rotationInput)
RETAIL_MEMBER(RotationLimitExcess,RotationalBundle,Vec3,m_excessInput)
RETAIL_MEMBER(RotationLimitForward,RotationalBundle,Vec3,m_forwardAxis)
RETAIL_MEMBER(RotationLimitRestore,RotationalBundle,Vec3,m_restoreRotation)
RETAIL_MEMBER(RotationLimitRegulate,RotationalBundle,Vec3,m_regulate)
RETAIL_MEMBER(RotationLimitInitial,RotationalBundle,bool,m_byte188)
RETAIL_MEMBER(RotationLimitSettled,RotationalBundle,bool,m_byte189)
RETAIL_MEMBER(RotationLimitAuto,RotationalBundle,bool,m_autoRotating)
RETAIL_MEMBER(RotationLimitContinuous,RotationalBundle,bool,m_rotatesContinuously)
RETAIL_MEMBER(RotationLimitCountdown,RotationalBundle,float,m_inputRegulateAmount)
RETAIL_MEMBER(RotationLimitOwner,RotationalBundle,IPlayer*,m_inputOwner)
} }
namespace retail_seam {
using namespace access;
RotationLimitState rotationLimitState(const RotationalBundle& n)
{
    return {n.*member(RotationLimitRotation{}),n.*member(RotationLimitSpeed{}),n.*member(RotationLimitInput{}),n.*member(RotationLimitExcess{}),n.*member(RotationLimitForward{}),n.*member(RotationLimitRestore{}),n.*member(RotationLimitRegulate{}),n.*member(RotationLimitInitial{}),n.*member(RotationLimitSettled{}),n.*member(RotationLimitAuto{}),n.*member(RotationLimitContinuous{}),n.*member(RotationLimitCountdown{}),n.*member(RotationLimitOwner{})};
}
void setRotationLimitState(RotationalBundle& n,const RotationLimitState& s)
{
    n.*member(RotationLimitRotation{})=s.rotation;
    n.*member(RotationLimitSpeed{})=s.speed;
    n.*member(RotationLimitInput{})=s.input;
    n.*member(RotationLimitExcess{})=s.excess;
    n.*member(RotationLimitForward{})=s.forward;
    n.*member(RotationLimitRestore{})=s.restore;
    n.*member(RotationLimitRegulate{})=s.regulate;
    n.*member(RotationLimitInitial{})=s.initial;
    n.*member(RotationLimitSettled{})=s.settled;
    n.*member(RotationLimitAuto{})=s.autoRotating;
    n.*member(RotationLimitContinuous{})=s.continuous;
    n.*member(RotationLimitCountdown{})=s.countdown;
    n.*member(RotationLimitOwner{})=s.inputOwner;
}
}

