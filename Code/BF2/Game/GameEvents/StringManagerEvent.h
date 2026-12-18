// Short chat event with a six-bit text length and optional eight-bit recipient.
// Placement [INFERRED] beside the other GameEvents; ELF FILE symbol: StringManagerEvent.cpp.
#ifndef GAME_GAMEEVENTS_STRINGMANAGEREVENT_H
#define GAME_GAMEEVENTS_STRINGMANAGEREVENT_H

#include "../Common/GameEvent.h"

namespace dice { namespace hfe {

// [INFERRED] Enumerator names; the codec distinguishes exactly the values zero and one.
enum SayTarget { SayTargetAll = 0, SayTargetTeam = 1 };

class StringManagerEvent : public GameEvent
{
public:
    StringManagerEvent();
    StringManagerEvent(const std::string& text, SayTarget target, int recipient,
                       bool flag5C, bool flag5D);
    virtual ~StringManagerEvent();
    virtual int getType() const;
    virtual void executeClient();
    virtual bool executeServer(int connectionId);
    virtual bool deSerialize(io::BitStream* stream);
    virtual bool serialize(io::BitStream* stream);

    // Offsets describe the original ia-32 payload, not the native x64 layout.
    // [INFERRED] Natural size is 0x60; the last observed store is the byte at +0x5D.
    SayTarget m_target;         // +0x0C
    char m_text[64];            // +0x10; constructor copies at most 63 bytes and terminates them
    char m_unused50[4];         // +0x50 [UNRESOLVED] untouched between text and length
    unsigned int m_length;      // +0x54
    int m_recipient;            // +0x58; -1 omits the recipient from the wire
    bool m_flag5C;              // +0x5C [UNRESOLVED] suppresses the server's text construction
    bool m_flag5D;              // +0x5D [UNRESOLVED] suppresses the server's text construction
};

} }
#endif
