// [CHOSEN, not recovered] OpenBF2 client radio message volume. See RadioVolumeSettings.h.

#include "RadioVolumeSettings.h"
#include "../GameLogic/GameLogic.h"
#include "../GameLogic/VoiceMessages.h"
#include "../IGameLogic.h"

namespace dice {
namespace hfe {
namespace radio_volume_settings {

namespace {
int s_percent = 100;
}

int   radioVolume() { return s_percent; }
float radioScale()  { return static_cast<float>(s_percent) / 100.0f; }

void setRadioVolume(int percent)
{
    s_percent = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
    // Re-apply to the live registry. gameLogic is null before a level exists; the next
    // messages.setVolumes call then picks the value up.
    if (gameLogic)
    {
        VoiceMessages* voice = static_cast<GameLogic*>(gameLogic)->getVoiceMessages();
        if (voice)
            voice->reapplyRadioVolume();
    }
}

} // namespace radio_volume_settings
} // namespace hfe
} // namespace dice
