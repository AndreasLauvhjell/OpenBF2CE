// [TEMP] [CHOSEN, not recovered] The production transmit branch with a recording transport.
// No socket is initialized. Back pressure skips message building, keeping a one-byte packet.
#include <string>
#include <vector>
#include <map>
#include <list>
#include <deque>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#define private public
#include "../BF2/Game/GameClient/GameClient.h"
#undef private
#include "../BF2/Game/Common/ClientConnection.h"
#include "../BF2/Game/Common/GameEvent.h"
#include "../BF2/IO/Network/ProtocolLayer/NetClient.h"
#include "../BF2/IO/BitStream.h"
#include "../BF2/Core/System.h"
#include "../BF2/Core/SettingsRepostitory.h"
#include "../BF2/Core/EventManager.h"
namespace dice { namespace hfe {
extern System* g_system;
extern SettingsRepostitory* settings;
} }
namespace {
struct Clock : dice::hfe::System {
    double getExactTime() override { return 0; }
    double getWallClockTime() override { return 0; }
};
struct Transport : dice::hfe::io::NetClient {
    unsigned buffered = 0, sends = 0;
    bool getPing(int*) const override { return false; }
    bool getPacketDeliveryStatus(bool&) override { return false; }
    int bufferPacket(dice::hfe::io::BitStream*, unsigned) override { ++buffered; return 15; }
    int send() override { ++sends; return 0; }
};
}
extern "C" int bf2ClientCheckMain(int, char**)
{
    using namespace dice::hfe;
    Clock clock;
    SettingsRepostitory config;
    EventManager events;
    GameEventRegistry registry;
    g_system = &clock; settings = &config; eventManager = &events;
    gameEventRegistry = &registry;
    GameClient client;
    ClientConnection connection(static_cast<ConnectionDemoMode>(0));
    Transport transport;
    client.m_connection = &connection;
    client.m_netClient = &transport;
    unsigned checks = 0, failures = 0;
    for (int type : {0, 1, 3}) for (int steps : {-1, 0, 1}) for (float timer : {1.0f, 0.0f, -1.0f}) {
        connection.setConnectionType(static_cast<ConnectionType>(type));
        connection.m_timer1C = timer;
        connection.m_sentData = true;
        connection.m_bitStream->m_highWaterBits = 8;
        const unsigned before = transport.buffered;
        client.transmit(steps, 0.0);
        ++checks;
        const bool send = timer <= 0 || (steps > 0 && type != 0);
        if ((transport.buffered != before) != send) {
            ++failures;
            std::fprintf(stderr, "FAIL type=%d steps=%d timer=%g buffered=%u\n", type, steps, timer, transport.buffered-before);
        }
    }
    std::printf("%u checks, %u failures; no socket initialized\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
