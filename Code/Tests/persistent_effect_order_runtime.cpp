// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !defined(_WIN32)
// [TEMP] [CHOSEN, not recovered] Content-free observers for the production list operations.
// No engine startup, content, sockets, renderer or sound device is used.
#include <list>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#define private public
#define protected public
#include "../BF2/Game/Objects/Fx/PersistentExplosionEffectManager.h"
#include "../BF2/Game/Objects/ItemContainerTemplate.h"
#undef protected
#undef private
#include "../BF2/Game/Objects/Fx/PersistentExplosionEffectManager.cpp"
#include <netdb.h>
#include <netinet/in.h>
#include <cstring>

// [TEMP] A hostent with h_length=12 reaches the shipped additional-address branch.
// Normal IPv4 DNS results have h_length=4, irrespective of their address count.
static hostent fixtureHost;
static hostent* fixtureGetHostByName(const char*) { return &fixtureHost; }
#define gethostbyname fixtureGetHostByName
#include "../BF2/IO/Network/NetworkLayer/Socket/UDPSocket.cpp"
#undef gethostbyname

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
std::vector<int> visits, destroyed;
int checks;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) { std::fprintf(stderr, "FAIL %s\n", message); std::exit(1); }
}
struct ObservedEffect : IExplosionEffect {
    int id;
    ObservedEffect(const Vec3& position, const IProjectileObject*) : id(int(position.x)) {}
    ~ObservedEffect() override { destroyed.push_back(id); }
    void handleImmediateEffect(IPlayer*, const IProjectileObject*) override { std::abort(); }
    void handlePersistentEffect(IPlayer*) override { visits.push_back(id); }
    bool updateAndCull(float) override { visits.push_back(id); return id != 2; }
};
}
int main()
{
    // BF2.exe 5C470B/5C476B and ELF 812D859/812D939 insert before end, not begin.
    CPersistentExplosionEffectManager manager;
    for (int id = 1; id <= 3; ++id) {
        const Vec3 position = {float(id), 0, 0};
        manager.initExplosionEffect<ObservedEffect>(position, nullptr);
    }
    manager.handleObject(nullptr);
    check(visits == std::vector<int>({1, 2, 3}), "5C46E0/5C4740: effects visited in creation order");
    visits.clear();
    manager.updateExplosionEffects(0.1f);
    check(visits == std::vector<int>({1, 2, 3}) && destroyed == std::vector<int>({2}),
          "5C4580: age in creation order and delete only the expired effect");
    visits.clear();
    manager.handleObject(nullptr);
    check(visits == std::vector<int>({1, 3}), "5C4550: retained effects keep their order");
    manager.killAllEffects();
    check(destroyed == std::vector<int>({2, 1, 3}), "5C45F0: killAllEffects retains the list order");

    // BF2.exe 5F1927 loads head, 5F1933 its prev, 5F194B links before head.
    ItemContainerTemplate items;
    items.replaceItem("first"); items.replaceItem("second"); items.replaceItem("third");
    check(items.m_items == std::list<std::string>({"first", "second", "third"}),
          "5F1920: replacements retain script order");

    // BF2.exe 6AD9D3/6AD9DF and ELF 847E20E insert before the header, preserving DNS order.
    unsigned int ips[] = {htonl(0xC0000201u), htonl(0xC0000202u), htonl(0xC0000203u)};
    char* addresses[] = {reinterpret_cast<char*>(&ips[0]), reinterpret_cast<char*>(&ips[1]),
                         reinterpret_cast<char*>(&ips[2]), nullptr};
    fixtureHost.h_addrtype = AF_INET; fixtureHost.h_length = 4; fixtureHost.h_addr_list = addresses;
    io::ISocket::Address first;
    std::list<io::ISocket::Address> extra;
    check(io::UDPSocket::nameToAddress("fixture.invalid:16890", &first, &extra) == 0 && extra.empty(),
          "6AD96C/6AD976: normal IPv4 h_length visits only the first address");
    fixtureHost.h_length = 12;
    check(io::UDPSocket::nameToAddress("fixture.invalid:16890", &first, &extra) == 0 && extra.size() == 2,
          "6AD8B0: synthetic h_length reaches the additional-address branch");
    unsigned int index = 1;
    for (const auto& address : extra) {
        sockaddr_in native;
        std::memcpy(&native, address.sockaddr, sizeof(native));
        check(native.sin_addr.s_addr == ips[index++] && native.sin_port == htons(16890),
              "6AD8B0: additional addresses append in resolver order");
    }
    std::printf("retail list order: %d checks passed\n", checks);
    return 0;
}
#endif
