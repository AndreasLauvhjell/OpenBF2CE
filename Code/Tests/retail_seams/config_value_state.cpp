// [TEMP] [CHOSEN, not recovered] Include one production TU to reach its local value record.
#include "../../BF2/Game/Utility/Vars.cpp"
#include "object_tick_state.h"
namespace retail_seam {
ConfigResult configScalar(const char* text) {
    dice::hfe::ConfigValue value;
    value.myType=dice::hfe::CONFIG_FLOAT;
    const bool valid=value.SetValue(text);
    return {valid,value.myFloat,{0,0,0},value.GetValue()};
}
ConfigResult configVector(const char* text) {
    dice::hfe::ConfigValue value;
    value.myType=dice::hfe::CONFIG_VEC3;
    value.myVec3={7,8,9};
    const bool valid=value.SetValue(text);
    return {valid,0,value.myVec3,value.GetValue()};
}
}
