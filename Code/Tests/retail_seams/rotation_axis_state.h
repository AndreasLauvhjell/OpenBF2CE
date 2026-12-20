// [TEMP] [CHOSEN, not recovered] Rotation-model tuning for recorded axis replays.
#pragma once
namespace retail_seam {
struct RotationAxisTuning { int oldModel; float capModifier; }; // ELF 08AAE14C/154 indirections
RotationAxisTuning exchangeRotationAxisTuning(const RotationAxisTuning&);
}
