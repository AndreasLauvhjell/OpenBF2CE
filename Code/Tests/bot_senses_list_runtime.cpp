// [TEMP] Content-free check of the production sight-list type and its sweep boundary.
// ELF 19A477 / AIDLL.dll 10109DA4 stop on the saved cursor; ELF 19AF03/19AF4D
// erase and append kept records. This checks that scheduling boundary, not sight rays or AI.
#include "AI/AIDLL/AI/AIBot/BotSenses.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>

#define require(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "sensing-list check failed at line %d: %s\n", __LINE__, #condition); \
    std::abort(); } } while (false)

namespace dice { namespace hfe { namespace ai {
struct BotSensesListCheck {
    static void run()
    {
        using List = BotSenses::TimedList;
        for (int count : {2, 3, 7, 31}) {
            List records;
            for (int i = 0; i < count; ++i)
                records.emplace_back(i, nullptr);
            auto cursor = records.begin();
            const auto identity = [&](List::iterator it) -> std::uintptr_t {
                return it == records.end() ? 0 : reinterpret_cast<std::uintptr_t>(&*it);
            };
            const auto stop = identity(cursor);
            int visits[31] = {};
            int steps = 0;
            do {
                require(steps++ < count); // A second visit fails instead of hanging.
                if (cursor == records.end()) cursor = records.begin();
                const auto current = cursor++;
                const auto old = identity(current);
                const auto value = *current;
                ++visits[static_cast<int>(value.first)];
                records.erase(current);
                const auto replacement = records.insert(records.end(), value);
                require(identity(replacement) == old);
            } while (identity(cursor) != stop && !records.empty());
            require(steps == count);
            for (int i = 0; i < count; ++i) require(visits[i] == 1);

            List copy(records);
            require(copy.get_allocator() != records.get_allocator());
            const auto cached = identity(records.begin());
            records.erase(records.begin());
            copy.emplace_back(0, nullptr); // A different list cannot consume our freed node.
            require(identity(records.emplace(records.end(), 0, nullptr)) == cached);
            const auto first = records.begin();
            const auto second = std::next(first);
            const auto firstAddress = identity(first), secondAddress = identity(second);
            records.erase(first);
            records.erase(second);
            require(identity(records.emplace(records.end(), 0, nullptr)) == secondAddress);
            require(identity(records.emplace(records.end(), 0, nullptr)) == firstAddress);
            records.clear();
            records.emplace_back(0, nullptr);
            require(records.size() == 1);
        }
        // ELF 19A323/19A32C saves the cursor before 19A376..19A38A wraps it.
        // A multi-record end sentinel, or a live singleton cursor whose next=end,
        // can only stop on the slice. An end cursor on a singleton does stop.
        for (int count : {1, 3}) {
            List records;
            for (int i = 0; i < count; ++i) records.emplace_back(i, nullptr);
            auto cursor = count == 1 ? records.begin() : records.end();
            const auto identity = [&](List::iterator it) -> std::uintptr_t {
                return it == records.end() ? 0 : reinterpret_cast<std::uintptr_t>(&*it);
            };
            const auto stop = identity(cursor);
            for (int step = 0; step < count * 2; ++step) {
                if (cursor == records.end()) cursor = records.begin();
                const auto current = cursor++;
                const auto value = *current;
                records.erase(current);
                records.insert(records.end(), value);
                require(identity(cursor) != stop);
            }
        }
        List singleton;
        singleton.emplace_back(0, nullptr);
        auto cursor = singleton.end();
        cursor = singleton.begin();
        const auto current = cursor++;
        const auto value = *current;
        singleton.erase(current);
        singleton.insert(singleton.end(), value);
        require(cursor == singleton.end());
    }
};
} } }

int main()
{
    dice::hfe::ai::BotSensesListCheck::run();
    std::puts("BotSenses sight list: 4 sweeps from begin, each record visited exactly once; reuse/isolation and retail slice-dependent edge cases passed");
}
