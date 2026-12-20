// [TEMP] [CHOSEN, not recovered] Contract checks; expectations are original ELF instructions.
#include "../BF2/Game/SingletonServer.cpp"
#include "../BF2/Game/Objects/Fx/CObjectTickManager.h"
#include "../BF2/IO/Input/InputHandler.h"
#include <cstdio>
#include <climits>

int main()
{
    using namespace dice::hfe;
    // ELF 0x08303F00/FC0/FD0/FF0: zero without dereferencing any argument.
    NullNametagManager null;
    if (null.addTouchItem(static_cast<world::TargetObject*>(nullptr)) ||
        null.getNametagRenderer() || null.getOrderMarkertagRenderer() ||
        null.testAngleToCrosshair(nullptr, 1.0f)) return 1;
    // ELF 0x0812CE2B/33: player and zero float; 0x0812CE36 passes the heap header
    // (end), and 0x0812CFDF..0x0812CFF4 inserts before it: first, second, null.
    world::CObjectTickManager ticks;
    auto* first = reinterpret_cast<world::IPlayer*>(1);
    auto* second = reinterpret_cast<world::IPlayer*>(2);
    ticks.add(first); ticks.add(second); ticks.add(nullptr);
    auto it = ticks.ticks.begin();
    if (ticks.ticks.size() != 3 || it->player != first || it->tick) return 2;
    ++it;
    if (it->player != second || it->tick) return 3;
    ++it;
    if (it->player || it->tick) return 4;
    // ELF 0x0849F840: eax=0 for all inputs, with no receiver/argument reads.
    if (io::InputHandler::mouse(INT_MIN, INT_MAX, 255) || io::InputHandler::mouse(0, 0, 0)) return 5;
    std::puts("server_open_contracts: null tail, tick insertion and mouse contracts passed");
    return 0;
}
