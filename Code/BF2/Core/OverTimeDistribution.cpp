// Path:     [INFERRED] - beside its header. Contents: recovered from bf2.i64.

#include "OverTimeDistribution.h"
#include "../Platform/X87Compat.h"
#include <ostream>
#include <istream>
#include <cstring>

namespace dice {
namespace hfe {

// BF2.exe 0x0055F1F0.
OverTimeDistribution::OverTimeDistribution(float defaultValue)
{
    std::memcpy(&m_field00, &defaultValue, sizeof(defaultValue));
    for (int i = 0; i != 4; ++i) m_authored[i] = 0;
    for (int i = 0; i <= 101; ++i) m_samples[i] = defaultValue;
}

#if !DEDICATED
// BF2.exe 0x00561F39; names and placement of these two helpers are [INFERRED].
void OverTimeDistribution::reset()
{
    for (int i = 0; i != 4; ++i) m_authored[i] = 0;
    for (int i = 0; i != 102; ++i)
        std::memcpy(&m_samples[i], &m_field00, sizeof(float));
}

// BF2.exe 0x00561F5A; FLD/FSTP precedes the mask update and member call.
void OverTimeDistribution::setKeyAndGenerate(int index, float value)
{
    m_samples[index] = bf2x87::store(bf2x87::wideQuiet(value));
    m_authored[index >> 5] |= 1u << (index & 31);
    generateDistribution();
}
#endif

// Reads authored distribution keys and consumes the terminating character.
// Separators, stream state and sample indices are not validated.
// BF2.exe 0x00561EDD.
std::istream& operator>>(std::istream& stream, OverTimeDistribution& distribution)
{
#if !DEDICATED
    distribution.reset();
#else
    for (int i = 0; i != 4; ++i) distribution.m_authored[i] = 0;
    float defaultValue;
    std::memcpy(&defaultValue, &distribution.m_field00, sizeof(defaultValue));
    for (int i = 0; i <= 101; ++i) distribution.m_samples[i] = defaultValue;
#endif
    int index;
    float value;
    char separator;
    do
    {
        stream >> index >> separator >> value;
#if !DEDICATED
        distribution.setKeyAndGenerate(index, value);
#else
        distribution.setKey(index, value);
        distribution.generateDistribution();
#endif
    } while (stream.get() == '|');
    return stream;
}

// Writes authored samples in increasing index order; an untouched curve writes an empty string.
// BF2.exe 0x00561D80.
std::ostream& operator<<(std::ostream& stream, const OverTimeDistribution& distribution)
{
    bool first = true;
    for (int i = 0; i <= 101; ++i)
    {
        if ((distribution.m_authored[i >> 5] & (1u << (i & 31))) == 0) continue;
        if (!first) stream << '|';
        stream << i << '/' << distribution.m_samples[i];
        first = false;
    }
    return stream;
}

// Interpolates from sample zero, including each segment's endpoints. When the search
// runs out of keys, sample 101 receives the last segment's starting value.
// Original: dedicated ELF 0x082013A0; BF2.exe 0x00561F8A.
// BF2.exe 0x00561F8A.
void OverTimeDistribution::generateDistribution()
{
    int lo = 0;
    for (;;)
    {
        int hi = lo + 1;
        while (hi <= 101)
        {
            if (m_authored[hi >> 5] & (1u << (hi & 31)))
                break;
            ++hi;
        }
        if (hi == 102)
        {
            hi = 101;
            if ((m_authored[3] & 32u) == 0)
                m_samples[101] = m_samples[lo];
        }

        const float span = float(hi - lo);
        for (int j = lo; j <= hi; ++j)
        {
#if !defined(_MSC_VER)
            // [CHOSEN, not recovered] Native numeric representation follows X87Compat:
            // ELF 0x08201415..0x0820142C keeps both products, sum and quotient extended
            // until FSTPS. Reload the endpoints after each sample store, as the original does.
            const auto lowPart = bf2x87::mul(bf2x87::wide(float(hi - j)), bf2x87::wide(m_samples[lo]));
            const auto highPart = bf2x87::mul(bf2x87::wide(float(j - lo)), bf2x87::wide(m_samples[hi]));
            m_samples[j] = bf2x87::store(bf2x87::div(bf2x87::add(lowPart, highPart), bf2x87::wide(span)));
#else
            m_samples[j] = (float(j - lo) * m_samples[hi] +
                            float(hi - j) * m_samples[lo]) / span;
#endif
        }

        lo = hi;
        if (hi > 99)                        // the ELF's back-edge bound
            break;
    }
}

} // namespace hfe
} // namespace dice
