// [CHOSEN, not recovered] PiP scope: what BF2.exe hands to RendDX9 every frame while the lens shows,
// besides the openbf2.renderer.pipScope* bindings (BF2/Game/Main/PipScopeLink.h).

#ifndef RENDDX9ABI_PIPSCOPEABI_H
#define RENDDX9ABI_PIPSCOPEABI_H

namespace renddx9abi {
namespace pipscope {

// Where the first-person weapon's animation has moved the scope, as tangents in the first-person
// view from its place at rest (right and up positive), and its size against that at rest.
const char* const kSettingModelTanX  = "OpenBf2PipScopeModelTanX";
const char* const kSettingModelTanY  = "OpenBf2PipScopeModelTanY";
const char* const kSettingModelScale = "OpenBf2PipScopeModelScale";

// Magnification of the whole view by a held breath (pipScopeHoldBreathZoom 2): the lens grows with it.
const char* const kSettingLensScale  = "OpenBf2PipScopeLensScale";

} // namespace pipscope
} // namespace renddx9abi

#endif // RENDDX9ABI_PIPSCOPEABI_H
