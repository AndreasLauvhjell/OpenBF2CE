// [TEMP] [CHOSEN, not recovered] Observe the overload chosen by production AI
// through compiler entry hooks on the fixture's observed production input object.
#include "../../BF2/IO/Input/PlayerInput.h"
#include <cstdio>
#include <cstdlib>

namespace {
void* booleanSetter=nullptr;
bool captureSetter=false,recordCalls=false;
}
namespace retail_seam { namespace ai_tick {
unsigned booleanInputCalls=0;
void observeBooleanInput(dice::hfe::io::PlayerInput& input)
{
    recordCalls=false;captureSetter=true;
    input.setInput(dice::hfe::io::PIFire,false);
    if(captureSetter || !booleanSetter) {
        std::fputs("AI input observer: production bool setter entry was not instrumented\n",stderr);
        std::fflush(stderr);std::abort();
    }
    booleanInputCalls=0;recordCalls=true;
}
}}
extern "C" __attribute__((no_instrument_function))
void __cyg_profile_func_enter(void* function,void*)
{
    if(captureSetter) {booleanSetter=function;captureSetter=false;}
    else if(recordCalls && function==booleanSetter)
        ++retail_seam::ai_tick::booleanInputCalls;
}
extern "C" __attribute__((no_instrument_function))
void __cyg_profile_func_exit(void*,void*) {}
