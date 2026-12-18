// [TEMP] [CHOSEN, not recovered] Content-free codec fixture using the production event and stream.
#include "../BF2/Game/GameEvents/StringManagerEvent.h"
#include "../BF2/IO/BitStream.h"
#include "../BF2/Game/IGame.h"
#include "../BF2/Game/IGameLogic.h"
#include "../BF2/Scene/Object/PlayerManager.h"
#include "../BF2/IO/Localization/ExcelLexicon.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace dice { namespace hfe {
// These services are unused by codec calls. No game or event registry is initialized.
IGame* game = nullptr;
IGameLogic* gameLogic = nullptr;
namespace world { PlayerManager* playerManager = nullptr; }
namespace io { IBase* lexicon = nullptr; }
} }

using namespace dice::hfe;
namespace {
int failures;
void check(bool condition, const char* name)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}

void codec()
{
    // From the original field order, independently of the decoder:
    // target=1, length=1, 'A', recipient-present=1, recipient=7, flags=1,0 (26 bits).
    unsigned char goldenBuffer[8] = {};
    io::BitStream goldenStream(goldenBuffer, sizeof(goldenBuffer));
    StringManagerEvent golden("A", SayTargetTeam, 7, true, false);
    check(golden.serialize(&goldenStream), "golden payload writes");
    const unsigned char expected[] = {0x83, 0xa0, 0x07, 0x01};
    check(goldenStream.m_bitPos == 26 && std::memcmp(goldenBuffer, expected, sizeof(expected)) == 0,
          "golden wire field order");

    for (int offset = 0; offset != 8; ++offset) {
        for (int size : {1, 7, 63, 100}) {
            for (int recipient : {-1, 0, 255, 511}) {
                unsigned char buffer[128] = {};
                io::BitStream stream(buffer, sizeof(buffer));
                unsigned int prefix = 0x55;
                if (offset)
                    stream.writeBits(&prefix, offset);
                StringManagerEvent source(std::string(size, 'z'), SayTargetTeam, recipient, true, false);
                check(source.m_length == static_cast<unsigned int>(size > 63 ? 63 : size), "text truncation");
                check(source.serialize(&stream), "serialize");
                const unsigned int length = source.m_length;
                check(stream.m_bitPos == offset + 10 + length * 8 + (recipient != -1 ? 8 : 0), "wire bit count");
                stream.setReadMode();
                stream.m_readBitPos = offset;
                StringManagerEvent decoded;
                check(decoded.deSerialize(&stream), "deserialize");
                check(decoded.m_length == length && std::strcmp(decoded.m_text, source.m_text) == 0, "text round trip");
                check(decoded.m_target == SayTargetTeam && decoded.m_flag5C && !decoded.m_flag5D, "flags round trip");
                check(decoded.m_recipient == (recipient == -1 ? -1 : recipient & 255), "recipient truncation");
            }
        }
    }
    StringManagerEvent embedded(std::string("a\0b", 3), SayTargetAll, -1, false, true);
    check(embedded.m_length == 1 && std::strcmp(embedded.m_text, "a") == 0, "embedded NUL stops strlen");
    check(embedded.getType() == 0, "dormant event type");
}

void rollback()
{
    unsigned char buffer[32] = {};
    io::BitStream stream(buffer, sizeof(buffer));
    unsigned int prefix = 5;
    stream.writeBits(&prefix, 3);
    stream.m_bitLimit = 20;
    const unsigned int position = stream.m_bitPos;
    const unsigned int highWater = stream.m_highWaterBits;
    StringManagerEvent source("too long", SayTargetAll, -1, false, false);
    check(!source.serialize(&stream), "write overrun fails");
    check(stream.m_bitPos == position && stream.m_highWaterBits == highWater, "write position and high water restored");
    check(!stream.m_error && stream.m_errorCode == 0 && !stream.m_byte38, "write error and pending flag cleared");

    // The retail empty-text read returns false even though it leaves no stream error.
    io::BitStream emptyStream(buffer, sizeof(buffer));
    StringManagerEvent empty("", SayTargetAll, -1, false, false);
    check(empty.serialize(&emptyStream), "empty text writes");
    emptyStream.setReadMode();
    StringManagerEvent decoded;
    check(!decoded.deSerialize(&emptyStream) && !emptyStream.m_error, "empty text read refusal");

    io::BitStream truncated(buffer, sizeof(buffer));
    StringManagerEvent complete("hello", SayTargetAll, 7, false, true);
    check(complete.serialize(&truncated), "complete payload writes");
    truncated.setReadMode();
    truncated.m_highWaterBits -= 1;
    check(!decoded.deSerialize(&truncated), "missing trailing flag fails");
    check(!truncated.m_error && truncated.m_errorCode == 0, "read error cleared");

    io::BitStream missingText(buffer, sizeof(buffer));
    missingText.m_highWaterBits = 7;
    buffer[0] = 2; // target=0, length=1, no text bits available
    missingText.setReadMode();
    check(!decoded.deSerialize(&missingText), "missing text fails");
    check(missingText.m_readBitPos == 7 && !missingText.m_error && missingText.m_errorCode == 0,
          "failed text read keeps consumed header and clears error");
}
}

int main()
{
#if defined(__unix__) || defined(__APPLE__)
    alarm(15);
#endif
    codec();
    rollback();
    std::printf("StringManagerEvent codec: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
