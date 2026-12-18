// [TEMP] [CHOSEN, not recovered] Finite 24-bit arithmetic goldens, with no engine startup.
// Production source: Math/Math.cpp
#define private public
#include "../BF2/Math/Math.h"
#undef private
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
extern "C" int bf2ClientCheckMain(int, char**)
{
    unsigned checks = 0, failures = 0;
    // BF2.exe 6DBE14/18/1B and 6DBE3C/40/43, rounded after each FMUL.
    for (float sign : {1.0f, -1.0f}) {
        float target = 0.0f;
        dice::hfe::PController controller(&target, 0.008804853074252605f);
        target = sign * 3.670417070388794f;
        controller.update(3);
        ++checks;
        if (controller.m_value != sign * 0.09695244580507278f) ++failures;
        controller.m_rate = 2.0f;
        controller.update(1);
        ++checks;
        if (controller.m_value != target) ++failures;
    }
    dice::hfe::PController unbound;
    unbound.update(3);
    ++checks;
    if (unbound.m_value != 0.0f) ++failures;
    std::printf("%u checks, %u failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
