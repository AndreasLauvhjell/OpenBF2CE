// [TEMP] [CHOSEN, not recovered] A real GameServer, ClientConnection, Player and ActionBuffer; the
// player only counts resetTickCounter. No engine init, socket, map or game state runs.
// Production source: Game/GameServer/GameServer.cpp
#include <cstdio>
#include <cstdlib>
#define private public
#define protected public
#include "../BF2/Game/GameServer/GameServer.h"
#include "../BF2/Game/GameLogic/Player.h"
#include "../BF2/Game/GameLogic/ActionBuffer.h"
#include "../BF2/Game/Common/ClientConnection.h"
#undef protected
#undef private
#include "../BF2/Core/EventManager.h"
#include "../BF2/Core/SettingsRepostitory.h"
#include "../BF2/Core/System.h"
#include "../BF2/Game/Common/GameEvent.h"
#include "../BF2/Game/Main/Game.h"
#include "../BF2/IO/Network/NetworkManager.h"
#include "../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

using namespace dice::hfe;

namespace {
int checks = 0, failures = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

struct CountingPlayer : Player
{
    CountingPlayer() : Player(1, nullptr) {}
    int resets = 0;
    void resetTickCounter() override { ++resets; }
};

void queue(ActionBuffer* buffer, int firstIndex, int count)
{
    for (int i = 0; i < count; ++i)
    {
        ActionBufferEntry entry;
        entry.m_action.m_inputIndex = firstIndex + i;
        for (int axis = 0; axis < 6; ++axis)
            entry.m_action.m_axis[axis] = static_cast<short>(100 * (firstIndex + i) + axis);
        entry.m_action.m_buttonMaskLow = 0x1000u + firstIndex + i;
        entry.m_action.m_buttonMaskHigh = 0x2000u + firstIndex + i;
        entry.m_action.m_flag = static_cast<unsigned char>(i % 2 == 0);
        for (int pad = 0; pad < 3; ++pad)        // the three bytes after the flag
            entry.m_action.m_pad19[pad] = static_cast<unsigned char>(0x50 + 16 * pad + firstIndex + i);
        buffer->m_entries.push_back(entry);
    }
}
} // namespace

extern "C" int bf2ClientCheckMain(int, char**)
{
    setDedicated(true);                          // no client voice-over help state
    g_system = new System();
    settings = new SettingsRepostitory();
    eventManager = new EventManager();
    gameEventRegistry = new GameEventRegistry();
    io::networkManager = new io::NetworkManager();
    world::objectTemplateManager = new world::ObjectTemplateManager();   // no free-camera template
    auto* server = new GameServer();

    auto* trimmed = new CountingPlayer();
    auto* kept = new CountingPlayer();
    auto* first = new ClientConnection(static_cast<ConnectionDemoMode>(0));
    auto* second = new ClientConnection(static_cast<ConnectionDemoMode>(0));
    auto* empty = new ClientConnection(static_cast<ConnectionDemoMode>(0));
    first->m_player = trimmed;
    second->m_player = kept;
    empty->m_player = nullptr;
    server->m_connections[0] = first;
    server->m_connections[1] = empty;
    server->m_connections[2] = second;

    ActionBuffer* const buffer = trimmed->getActionBuffer();
    buffer->m_currentInputIndex = -1;
    for (int pad = 0; pad < 3; ++pad)
        buffer->m_current.m_pad19[pad] = 0;
    queue(buffer, 10, 7);                        // indices 10..16: 10, 11 and 12 are dropped
    ActionBuffer* const keptBuffer = kept->getActionBuffer();
    keptBuffer->m_currentInputIndex = 77;
    queue(keptBuffer, 40, 4);                    // nothing older than the last four

    server->clearPlayerActions();

    CHECK(buffer->size() == 4 && buffer->m_entries.front().m_action.m_inputIndex == 13);
    CHECK(trimmed->resets == 1);
    // The last dropped input (12) is now the buffer's current input, all fields of it.
    CHECK(buffer->m_currentInputIndex == 12);
    CHECK(buffer->m_current.m_inputIndex == 12);
    CHECK(buffer->m_current.m_axis[0] == 1200 && buffer->m_current.m_axis[5] == 1205);
    CHECK(buffer->m_current.m_buttonMaskLow == 0x100Cu && buffer->m_current.m_buttonMaskHigh == 0x200Cu);
    CHECK(buffer->m_current.m_flag == 1);
    // The images copy all seven dwords (rep movsd / seven moves), the three padding bytes included.
    CHECK(buffer->m_current.m_pad19[0] == 0x5C && buffer->m_current.m_pad19[1] == 0x6C
          && buffer->m_current.m_pad19[2] == 0x7C);
    // A buffer at four entries is left alone.
    CHECK(keptBuffer->size() == 4 && keptBuffer->m_currentInputIndex == 77 && kept->resets == 0);

    // ActionBuffer::popFront (BF2.exe 0x4CBF60) latches the whole front action the same way.
    auto* replay = new ActionBuffer();
    for (int pad = 0; pad < 3; ++pad)
        replay->m_current.m_pad19[pad] = 0;
    queue(replay, 20, 2);
    replay->popFront();
    CHECK(replay->size() == 1 && replay->m_currentInputIndex == 20 && replay->m_current.m_inputIndex == 20
          && replay->m_current.m_pad19[0] == 0x64 && replay->m_current.m_pad19[1] == 0x74
          && replay->m_current.m_pad19[2] == 0x84);

    std::printf("%d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
