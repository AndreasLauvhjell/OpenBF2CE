// [TEMP] [CHOSEN, not recovered] Only the scheduling list and clock are modeled.
// libaidll ELF 3DD580, especially saved iterator 3DD6EB, exit 3DD668 and rotation 3DD8D7..3DD951.
// The generator copies action and BMUpdate verbatim. Work methods record their calls.
#include <list>
#include <vector>
#include <cstdlib>
#include <cstdio>

static void require(bool condition) { if (!condition) std::abort(); }
struct IBFTimer
{
    mutable unsigned reads = 0;
    unsigned expireAt = 100;
    UpdateTimeScalar getUpdateTime() const { return ++reads >= expireAt ? 20.0 : 0.0; }
};
struct CommonSingletonServer { static IBFTimer* m_iBFTimer; };
IBFTimer* CommonSingletonServer::m_iBFTimer;
struct Debug
{
    Debug(int, const char*, int, const char*) { std::abort(); }
    Debug& operator<<(const char*) { std::abort(); }
};
enum { DebugTypeError };
struct BotManager
{
    // UPDATE_DECLARATION
    std::list<BMUpdate> m_updates;
    std::vector<int> calls;
    void action(const double&);
    void updateDamages() { calls.push_back(-4); }
    void actionComAgent() { calls.push_back(-3); }
    void actionExecutePlan(const double&) { calls.push_back(-2); }
    void actionUpdateNavPoints() { calls.push_back(-1); }
    void actionDecisionMaking(const double&) { calls.push_back(1); }
    void actionPathfinding(const double&) { calls.push_back(2); }
    void actionHearing(const double&) { calls.push_back(3); }
    void actionSensing(const double&) { calls.push_back(4); }
};
// ACTION_DEFINITION

int main()
{
    unsetenv("BF2_AI_SPAWN_ONLY");
    IBFTimer timer;
    CommonSingletonServer::m_iBFTimer = &timer;
    BotManager manager;
    for (int i = 0; i != 5; ++i) manager.m_updates.emplace_back(i);
    manager.action(10.0);
    require(manager.calls == std::vector<int>({-4, -3, -2, -1, 1, 2, 3, 4}));
    std::vector<int> order;
    for (const auto& update : manager.m_updates) order.push_back(update.type);
    require(order == std::vector<int>({0, 1, 2, 3, 4}));
    // The last update completed but exhausted the budget: still an end marker.
    timer.reads = 0;
    timer.expireAt = 8;
    manager.calls.clear();
    manager.action(10.0);
    order.clear();
    for (const auto& update : manager.m_updates) order.push_back(update.type);
    require(order == std::vector<int>({0, 1, 2, 3, 4}));
    // An unfinished live update rotates to the front (decision update consumes the budget).
    timer.reads = 0;
    timer.expireAt = 5;
    manager.action(10.0);
    order.clear();
    for (const auto& update : manager.m_updates) order.push_back(update.type);
    require(order == std::vector<int>({2, 3, 4, 0, 1}));
    std::puts("bot schedule: completed, expired-at-end and unfinished schedules passed");
}
