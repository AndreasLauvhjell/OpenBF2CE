// FILE symbol: FrequencyManager.cpp. [INFERRED] Scene/Object placement.
#include "FrequencyManager.h"

namespace dice { namespace hfe { namespace world {

// ELF 0x08306460 / 0x08306470.
FrequencyManager::FrequencyManager() : m_baseFrequency(60.0f) {}

// ELF 0x08306480.
void FrequencyManager::setBaseFrequency(float frequency)
{
    m_baseFrequency = frequency;
}

// ELF 0x08306490.
void FrequencyManager::getUpdateList(float frameTime, std::vector<std::vector<float> >& out)
{
    const float inverseTime = 1.0f / frameTime;
    std::vector<int> counts(10, 0);
    float frequency = m_baseFrequency;
    counts[0] = 1;
    for (int band = 1; band < 10; ++band)
    {
        frequency += frequency;
        counts[band] = 1 << (band - 1);
        while (frequency / 3.0f > static_cast<float>(counts[band]) * inverseTime)
            counts[band] *= 2;
    }

    out.resize(counts[9]);
    std::vector<float> elapsed(10, 0.0f);
    for (int band = 0; band < 10; ++band)
        elapsed[band] = 0.0f;
    for (int tick = counts[9] - 1; tick >= 0; --tick)
    {
        const float step = frameTime / static_cast<float>(counts[9]);
        for (int band = 9; band >= 0; --band)
        {
            elapsed[band] = step + elapsed[band];
            if (tick % (counts[9] / counts[band]) == 0)
            {
                out[tick].push_back(elapsed[band]);
                elapsed[band] = 0.0f;
            }
        }
    }
}

} } }
