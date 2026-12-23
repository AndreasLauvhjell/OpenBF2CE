// [CHOSEN, not recovered] Overgrowth receives the dynamic sun shadow (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
// Switch: openbf2.gfx.enhanced.shadowOvergrowth (default 0). Notes: docs/bf2ce/dx12-enhanced.md
//
// Retail's LeafOG/TrunkOG shaders have no shadow receiver and retail's cell draw never writes ShadowProjMat/ShadowTrapMat (checked in Ghidra,
// FUN_100d1050). With the switch OFF nothing here runs: no write, no shader change, the stock path is used as it is.
// With the switch ON (and dynamic shadows on, a sun record present, and the mod's new "LeafOGShadowed"/"TrunkOGShadowed" shaders found) the cell
// gets the real matrices and the shadowed shader for that draw only.
#pragma once
#include "../../Math/Mat4.h"

namespace dice { namespace hfe {
namespace dx9rend { namespace Ra { struct RaObjectParameters; class RaShader; } }
namespace geom {

// `shader` is the draw's stock shader; it is replaced only when the receiver is active. Returns true when it was.
bool overgrowthApplyShadow(dx9rend::Ra::RaObjectParameters& op, const Mat4& world, bool trunk, dx9rend::Ra::RaShader*& shader);

} } } // namespace dice::hfe::geom
