// [TEMP] [CHOSEN, not recovered] Only the voice level predicate is exercised.
// Construction initializes arithmetic state; no session, capture or playback is started.
#include "../BF2/Game/VoipClient/BF2VoipClient.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
struct Voice : dice::hfe::BF2VoipClient {
    void level(bool capturing, double level) { m_capturing = capturing; m_captureLevel = level; }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    Voice voice;
    unsigned checks = 0, failures = 0;
    const double threshold = static_cast<double>(0.95f); // PE double at 89C2B0
    for (double level : {threshold, std::nextafter(threshold, 1.0), 0.949999994, 0.95, 1.0,
                         std::numeric_limits<double>::quiet_NaN()}) {
        for (bool capturing : {false, true}) {
            voice.level(capturing, level);
            ++checks;
            if (voice.isBusy() != (capturing && level > threshold)) {
                ++failures; std::fprintf(stderr, "FAIL capture=%d level=%.17g\n", capturing, level);
            }
        }
    }
    std::printf("%u checks, %u failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
