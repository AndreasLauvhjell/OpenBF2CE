#include "StringManagerEvent.h"

#include "../../Core/Ids.h"
#include "../../Core/StringUtil.h"
#include "../../IO/BitStream.h"
#include "../../IO/Localization/ExcelLexicon.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../IGameServer.h"
#include "../IGameLogic.h"
#include "../Common/IClientConnection.h"
#include "../Main/Game.h"
#include "../Objects/IPlayer.h"

#include <algorithm>
#include <cstring>

namespace dice { namespace hfe {

// ELF 0x0807D920 / 0x0807D950: only the base is initialized.
StringManagerEvent::StringManagerEvent() : GameEvent() {}

// ELF 0x0807D980 / 0x0807DA30: strlen deliberately stops at an embedded NUL.
StringManagerEvent::StringManagerEvent(const std::string& text, SayTarget target,
                                     int recipient, bool flag5C, bool flag5D)
    : GameEvent(), m_target(target), m_recipient(recipient)
{
    m_length = static_cast<unsigned int>(std::min<std::size_t>(std::strlen(text.c_str()), 63));
    std::strncpy(m_text, text.c_str(), m_length);
    m_text[m_length] = 0;
    m_flag5C = flag5C;
    m_flag5D = flag5D;
}

// ELF 0x0807E540 / 0x0807E560: the event owns no heap payload.
StringManagerEvent::~StringManagerEvent() {}

// ELF 0x0807E590: this unused event's type is zero.
int StringManagerEvent::getType() const { return 0; }

// ELF 0x0807E390 returns zero. The shared GameEvent interface currently discards that result.
void StringManagerEvent::executeClient() {}

// ELF 0x0807DAE0: only the text read is checked immediately; trailing read errors are cleared.
bool StringManagerEvent::deSerialize(io::BitStream* stream)
{
    int target = 0;
    stream->readBits(&target, 1);
    m_target = target == 1 ? SayTargetTeam : SayTargetAll;
    unsigned int length = 0;
    stream->readBits(&length, 6);
    m_length = length;
    if (stream->readBits(m_text, length * 8)) {
        m_text[m_length] = 0;
        int hasRecipient = 0;
        stream->readBits(&hasRecipient, 1);
        if (hasRecipient == 1) {
            int recipient = 0;
            stream->readBits(&recipient, 8);
            m_recipient = recipient;
        } else {
            m_recipient = -1;
        }
        int flag5C = 0;
        stream->readBits(&flag5C, 1);
        m_flag5C = flag5C == 1;
        int flag5D = 0;
        stream->readBits(&flag5D, 1);
        m_flag5D = flag5D == 1;
        if (!stream->m_error)
            return true;
    }
    stream->clearError();
    return false;
}

// ELF 0x0807DC40: failed writes restore both the active position and the previous high-water mark.
bool StringManagerEvent::serialize(io::BitStream* stream)
{
    stream->m_byte38 = true;
    stream->m_positionCache = stream->getBitPosition();
    stream->m_rwSwitchCache = stream->m_readWriteSwitch;
    stream->m_lengthCache = stream->m_highWaterBits;
    int target = m_target == SayTargetTeam ? 1 : 0;
    stream->writeBits(&target, 1);
    unsigned int length = m_length;
    stream->writeBits(&length, 6);
    stream->writeBits(m_text, m_length * 8);
    const bool hasRecipient = m_recipient != -1;
    int present = hasRecipient ? 1 : 0;
    stream->writeBits(&present, 1);
    if (hasRecipient) {
        int recipient = m_recipient;
        stream->writeBits(&recipient, 8);
    }
    int flag5C = m_flag5C ? 1 : 0;
    stream->writeBits(&flag5C, 1);
    int flag5D = m_flag5D ? 1 : 0;
    stream->writeBits(&flag5D, 1);
    if (!stream->m_error) {
        stream->m_byte38 = false;
        return true;
    }
    stream->clearError();
    io::BSPosition saved;
    saved.m_position = stream->m_positionCache;
    saved.m_readWriteSwitch = stream->m_rwSwitchCache;
    stream->setPosition(saved);
    stream->m_byte38 = false;
    stream->clearError();
    stream->m_highWaterBits = stream->m_lengthCache;
    return false;
}

// ELF 0x0807DE30: builds then discards the formatted text; it never broadcasts it.
bool StringManagerEvent::executeServer(int connectionId)
{
    IGameServer* server = static_cast<IGameServer*>(game->queryInterface(IID_IGameServer));
    if (!server)
        return false;
    const bool all = m_target == SayTargetAll;
    const bool flag5C = m_flag5C;
    const bool flag5D = m_flag5D;
    std::wstring formatted;
    world::IPlayer* local = world::playerManager->getLocalHumanPlayer();
    if (!flag5C && !flag5D) {
        if (connectionId != -1) {
            IClientConnection* connection = server->getConnection(connectionId);
            if (connection && connection->getPlayer()) {
                connection->getPlayer();
                connection->getPlayer()->getIsAlive();
                const int team = connection->getPlayer()->getTeam();
                if (all) {
                    std::wstring suffix = L" [" +
                        static_cast<io::ILexicon*>(io::lexicon)->getString(gameLogic->getTeamName(team));
                    suffix.append(L"]: ");
                    const std::wstring message = makeWide(std::string(m_text));
                    const std::wstring name = makeWide(connection->getPlayer()->getName());
                    formatted = name + suffix + message;
                } else {
                    const std::wstring message = makeWide(std::string(m_text));
                    const std::wstring name = makeWide(connection->getPlayer()->getName());
                    std::wstring prefix(name);
                    prefix.append(L": ");
                    formatted = prefix + message;
                }
            }
        }
        if (formatted.empty() && local)
            local->getId();
    }
    return true;
}

} }
