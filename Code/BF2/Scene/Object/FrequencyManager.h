// Frequency-band update scheduling. [INFERRED] Placement beside the world cullers.
#ifndef SCENE_OBJECT_FREQUENCYMANAGER_H
#define SCENE_OBJECT_FREQUENCYMANAGER_H

#include <vector>

namespace dice { namespace hfe { namespace world {

class FrequencyManager
{
public:
    FrequencyManager();
    void setBaseFrequency(float frequency);
    // Resizes the tick list and appends elapsed times for ten frequency bands, highest first.
    // Existing inner vectors are retained. Requires a finite, nonnegative frame time and
    // frequencies small enough that the signed power-of-two counts do not overflow.
    void getUpdateList(float frameTime, std::vector<std::vector<float> >& out);

private:
    float m_baseFrequency; // ELF +0x00; the complete object is four bytes.
};

static_assert(sizeof(FrequencyManager) == 4, "FrequencyManager stores one float");

} } }
#endif
