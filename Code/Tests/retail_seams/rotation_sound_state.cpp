// [TEMP] [CHOSEN, not recovered] Access only; sound callbacks use the production interface.
#include "rotation_sound_state.h"
#include "member_access.h"
#include "../../BF2/Game/Utility/Vars.h"
#include <cstring>
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(RotationSoundValue,RotationalBundle,float,m_soundValue)
RETAIL_MEMBER(RotationSoundVelocity,RotationalBundle,int,m_dword190)
RETAIL_MEMBER(RotationSoundPlaying,RotationalBundle,bool,m_byte194)
RETAIL_MEMBER(RotationSoundObserver,RotationalBundle,ISound*,m_rotationSound)
} }
namespace retail_seam {
using namespace access;
RotationSoundState rotationSoundState(const RotationalBundle& n)
{
    RotationSoundState s{n.*member(RotationSoundValue{}),0,n.*member(RotationSoundPlaying{}),n.*member(RotationSoundObserver{})};
    const int bits=n.*member(RotationSoundVelocity{});
    std::memcpy(&s.velocity,&bits,sizeof(bits));
    return s;
}
void setRotationSoundState(RotationalBundle& n,const RotationSoundState& s)
{
    n.*member(RotationSoundValue{})=s.value;
    int bits; std::memcpy(&bits,&s.velocity,sizeof(bits));
    n.*member(RotationSoundVelocity{})=bits;
    n.*member(RotationSoundPlaying{})=s.playing;
    n.*member(RotationSoundObserver{})=s.sound;
}
float exchangeRotationSoundSmoothTime(float value)
{
    float* const slot=Vars::getFloat("rotationalbundle-sound-smooth-time",0.15f);
    const float previous=*slot; *slot=value; return previous;
}
}
