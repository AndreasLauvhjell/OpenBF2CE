// SimpleSoundTemplate.cpp, Linux dedicated 1.50. [INFERRED] directory placement.
#include "SimpleSoundTemplate.h"
#include "../../../IO/Stream/IStream.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include <sstream>

namespace dice { namespace hfe { namespace world {

// ELF 81F31D0 / 81F32B0: list construction precedes the flag store.
SimpleSoundTemplate::SimpleSoundTemplate() { m_attachToListener = false; }
// ELF 81F32E0 / 81F3320: release before the list's implicit destruction.
SimpleSoundTemplate::~SimpleSoundTemplate() { releaseSoundScript(); }

// ELF 81F3360 / 81F3370 / 81F33A0: empty shipped dedicated-server bodies.
void SimpleSoundTemplate::releaseSoundScript() {}
void SimpleSoundTemplate::loadSoundScript(const std::string&) {}
void SimpleSoundTemplate::reloadSoundScript() {}
// ELF 81F3380 / 81F3390.
void SimpleSoundTemplate::setAttachToListener(bool attach) { m_attachToListener = attach; }
bool SimpleSoundTemplate::getAttachToListener() const { return m_attachToListener; }

// ELF 81F33B0: path stripping is by prefix length, without a prefix-content check.
bool SimpleSoundTemplate::makeScript(io::IStream* stream, const std::string& templateName)
{
    std::ostringstream out;
    std::list<std::string>::const_iterator it = m_soundScripts.begin();
    const std::string& file = objectTemplateManager->getWorkingFolderAndFile(templateName);
    const std::string directory(file, 0, file.find_last_of('/') + 1);
    if (m_attachToListener && it != m_soundScripts.end())
        out << "ObjectTemplate.setAttachToListener 1" << std::endl;
    while (it != m_soundScripts.end())
    {
        const std::string script(*it);
        {
            const std::string relative(script, directory.size(), script.size());
            out << "ObjectTemplate.loadSoundScript " << relative << std::endl;
        }
        ++it;
    }
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
}
} } }
