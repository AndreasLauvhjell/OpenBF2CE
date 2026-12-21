// [CHOSEN, not recovered] OpenBF2 client frame cap default. See FrameCapSettings.h.

#include "FrameCapSettings.h"

namespace dice {
namespace hfe {
namespace frame_cap_settings {

namespace {
int s_frameCapMin = 120;
}

int  frameCapMin()            { return s_frameCapMin; }
void setFrameCapMin(int fps)  { s_frameCapMin = fps < 0 ? 0 : (fps > 1000 ? 1000 : fps); }

} // namespace frame_cap_settings
} // namespace hfe
} // namespace dice
