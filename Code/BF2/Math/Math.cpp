// Math initialization and proportional control.

// static init: ELF 0x49BCF0 (__tcf_0 0x49BD50, _GLOBAL__I 0x49BD80): iostream Init only.
#include <iostream>

#include "Math.h"
#include "ProportionalArithmetic.h"

#include <cmath>

namespace dice {
namespace hfe {

#if !DEDICATED
// BF2.exe 0x00464640; name [INFERRED]. Both branches use signed IDIV.
int signedModulo(int value, int divisor)
{
    return value < 0 ? value % divisor + divisor : value % divisor;
}
#endif

// Initialization succeeds without allocating resources.
// ELF 0x49BAA0; bf2 0x83B7EF0.
bool initMath()
{
    return true;
}


// No resources require shutdown.
// ELF 0x49BAB0; bf2 0x83B7F00.
void closeMath()
{
}

// ELF 0x49BAC0 / 0x49BB00; bf2 0x83B7F10 / 0x83B7F40.
PController::PController() { init(0, 0.0f); }
// ELF 0x49BB40 / 0x49BB80; bf2 0x83B7F70 / 0x83B7F80.
// BF2.exe 0x006DBDB0: initializes the borrowed target, rate and current value inline.
PController::PController(const float* target, float rate) { init(target, rate); }

// ELF 0x49BBC0; bf2 0x83B7F90 / PE 0x68D2E0. Constructors forward this initialization.
void PController::init(const float* target, float rate)
{
    m_target = target;
    m_rate = rate;
    m_value = target ? *target : 0.0f;
}

// Does nothing without a target. Thresholds are strict; the negative clamp selects error for NaN.
// Negative steps and rates are accepted.
// ELF 0x49BC00; bf2 0x83B7FC0. [PLATFORM] The two ELF images spill different
// intermediate values around fabs; the dedicated engine retains its live error below.
// BF2.exe 0x006DBDE0: FILD steps, FMUL rate, FMUL error; dedicated ELF keeps its own ordering.
void PController::update(int steps)
{
#if DEDICATED && !defined(_MSC_VER) && !defined(BF2_IMAGE_AIDLL)
    if (m_target) proportional_arithmetic::step(*m_target,m_rate,steps,m_value);
#else
    if (!m_target)
        return;
    const float error = *m_target - m_value;
    if (std::fabs(error) < 0.0000099999997f)
        return;

    float change;
    if (error > 0.0f)
    {
#if !DEDICATED
        // BF2.exe 0x006DBE14..0x006DBE1B: each client arithmetic result rounds at 24 bits.
        change = static_cast<float>(static_cast<double>(steps) * m_rate) * error;
#elif defined(_WIN32)
        change = static_cast<float>(static_cast<double>(steps) * m_rate * error);
#else
        change = static_cast<float>(steps) * error * m_rate;
#endif
        if (change > error) change = error;
    }
    else if (error < 0.0f)
    {
#if !DEDICATED
        // BF2.exe 0x006DBE3C..0x006DBE43: same multiplication order for negative errors.
        change = static_cast<float>(static_cast<double>(steps) * m_rate) * error;
#elif defined(_WIN32)
        change = static_cast<float>(static_cast<double>(steps) * m_rate * error);
#else
        change = static_cast<float>(steps) * error * m_rate;
#endif
        if (!(error < change)) change = error;
    }
    else
        return;

    m_value += change;
    if (std::fabs(m_value) < 0.000099999997f)
        m_value = 0.0f;
#endif
}

// bf2 ELF 0x83B9710; this helper has no symbol in libaidll.
#if !defined(BF2_IMAGE_AIDLL)
SmoothingResult smooth_in_out(float current, float target, float* velocity, float smoothTime, float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    return smoothing_arithmetic::step(current,target,velocity,smoothTime,dt);
#else
    const float omega = 2.0f / smoothTime;
    const float x = omega * dt;
    const float exp = 1.0f / (1.0f + x + 0.47999999f * x * x + 0.235f * x * x * x);
    float change = current - target;
    if (std::fabs(change) < 0.000099999997f)
        change = 0.0f;
    const float temp = (*velocity + omega * change) * dt;
    *velocity = (*velocity - omega * temp) * exp;
    if (std::fabs(*velocity) < 0.000099999997f)
        *velocity = 0.0f;
    return target + (change + temp) * exp;
#endif
}
#endif

} // namespace hfe
} // namespace dice
