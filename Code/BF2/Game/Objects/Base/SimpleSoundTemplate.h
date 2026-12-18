// Script-list helper, separate from SoundObjectTemplate. TU basename is attested;
// placement beside SimpleObjectTemplate is [INFERRED]. ELF object size is 8 bytes.
#ifndef GAME_OBJECTS_BASE_SIMPLESOUNDTEMPLATE_H
#define GAME_OBJECTS_BASE_SIMPLESOUNDTEMPLATE_H
#include <list>
#include <string>

namespace dice { namespace hfe {
namespace io { class IStream; }
namespace world {
class SimpleSoundTemplate
{
public:
    SimpleSoundTemplate();
    ~SimpleSoundTemplate();
    void releaseSoundScript();
    void loadSoundScript(const std::string& filename);
    void reloadSoundScript();
    void setAttachToListener(bool attach);
    bool getAttachToListener() const;
    bool makeScript(io::IStream* stream, const std::string& templateName);
protected:
    bool m_attachToListener;                 // ELF +0x00.
    std::list<std::string> m_soundScripts;   // ELF +0x04; names copied in list order by makeScript.
};
} } }
#endif
