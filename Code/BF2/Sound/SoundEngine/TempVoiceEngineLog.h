// [TEMP] [CHOSEN, not recovered] Which sound files the voice log covers (Core/TempVoiceLog.h).
// Read-only. [RETIRE-WHEN: voice-loop-diagnosed]

#ifndef SOUND_SOUNDENGINE_TEMPVOICEENGINELOG_H
#define SOUND_SOUNDENGINE_TEMPVOICEENGINELOG_H

#include "SoundFile.h"
#include "../../Core/TempVoiceLog.h"

#include <string>

namespace dice {
namespace hfe {
namespace tempvoice {

// A voice or radio file, by folder or file name. Engine file names are lower case.
inline bool voiceName(const std::string& name)
{
    return name.find("grunt/") != std::string::npos
        || name.find("squadleader/") != std::string::npos
        || name.find("commander/") != std::string::npos
        || name.find("radio") != std::string::npos
        || name.find("sound/die/") != std::string::npos      // soldier death sounds
        || name.find("sound/cough/") != std::string::npos;   // soldier revive sounds
}

// The background noise under a radio message: its loop count is computed and may be above 1.
inline bool radioFilterName(const std::string& name)
{
    return name.find("radio_filter") != std::string::npos;
}

// Voice files, plus every streamed (.ogg) file so that mods with other folder names are covered.
inline bool watched(const SoundFile* file)
{
    return file && (file->m_type == 2 || voiceName(file->m_name));
}

} // namespace tempvoice
} // namespace hfe
} // namespace dice

#endif // SOUND_SOUNDENGINE_TEMPVOICEENGINELOG_H
