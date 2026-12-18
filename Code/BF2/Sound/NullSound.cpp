// Shared null sound and template instances are constructed before main.

#include "NullSound.h"

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {

// The null engine's zero vector backs all listener getters.
// BF2Audio.dll 0x10009ED0.
NullSoundTemplate::NullSoundTemplate()  { m_zeroVector.x = 0.0f; m_zeroVector.y = 0.0f; m_zeroVector.z = 0.0f; }
#if !defined(BF2_IMAGE_BF2AUDIO)
NullSoundEngine::NullSoundEngine()      { m_zeroVector.x = 0.0f; m_zeroVector.y = 0.0f; m_zeroVector.z = 0.0f; }
#endif

// BF2Audio.dll 0x10009EF0 / 0x10009F00: constant result, no receiver access.
int NullSoundTemplate::addRef()  { return 1; }
int NullSoundTemplate::release() { return 1; }

// The 10/20-byte string readers return empties.
// BF2Audio.dll 0x10009F20.
const char*  NullSoundTemplate::getFilename() const        { return ""; }
// BF2Audio.dll 0x10009F40.
const char** NullSoundTemplate::getFilenames(int* n) const { if (n) *n = 0; return 0; }

// BF2Audio.dll 0x1000A110 / 0x1000A130: both return the receiver's vector.
const Vec3& NullSoundTemplate::getPosition() const  { return m_zeroVector; }
const Vec3& NullSoundTemplate::getDirection() const { return m_zeroVector; }

// 0x83DC3xx, 10 B: `mov eax, ds:8AC0DB0h; ret` - every caller shares the one null template.
#if !defined(BF2_IMAGE_BF2AUDIO)
ISoundTemplate* NullSoundEngine::createTemplate() { return g_nullSoundTemplate; }
#endif

// Returns the owning image's shared null sound/template pair.
// BF2Audio.dll 0x1000A240.
ISound*         NullSoundTemplate::createSound() { return g_nullSound; }
// BF2Audio.dll 0x10009EC0.
ISoundTemplate* NullSound::getTemplate() const   { return g_nullSoundTemplate; }
// Shared fallback instances for images without an audio implementation.
#if !defined(BF2_IMAGE_BF2AUDIO)
ISound*         g_nullSound         = new NullSound;
ISoundTemplate* g_nullSoundTemplate = new NullSoundTemplate;
ISoundEngine*   g_nullSoundEngine   = new NullSoundEngine;
#endif

} // namespace hfe
} // namespace dice
