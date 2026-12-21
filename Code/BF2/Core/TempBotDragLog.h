// [TEMP] [CHOSEN, not recovered] openbf2.bot-drag.log: how the AI's ballistic solver treats
// projectile drag. Off unless the environment variable OPENBF2_BOT_DRAG_LOG is set: "1" appends to
// openbf2.bot-drag.log in the working directory, any other value except "0" names the file to
// append to. The AI module writes the [drag] and [solve] lines, so openbf2.sv.debug.log does not
// reach them. The engine writes the [drag-init] lines (WeaponObject); they obey that switch.
// Repeated records are written when their count is a power of two.
// [RETIRE-WHEN: bot-drag-verified] test tree only.

#ifndef CORE_TEMPBOTDRAGLOG_H
#define CORE_TEMPBOTDRAGLOG_H

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace dice {
namespace hfe {
namespace botdraglog {

inline std::FILE* open()
{
    const char* const value = std::getenv("OPENBF2_BOT_DRAG_LOG");
    if (!value || !*value || std::strcmp(value, "0") == 0)
        return 0;
    return std::fopen(std::strcmp(value, "1") == 0 ? "openbf2.bot-drag.log" : value, "a");
}

inline std::FILE* file()
{
    static std::FILE* const handle = open();
    return handle;
}

// The bit pattern, so that a NaN value is still a usable map key.
inline unsigned int bits(float value)
{
    unsigned int result = 0;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}

// Counts a record of `kind` for one weapon (speed and drag); true when this one is to be written.
inline bool due(int kind, float speed, float drag, unsigned int& count)
{
    typedef std::pair<int, std::pair<unsigned int, unsigned int> > Key;
    static std::map<Key, unsigned int> counts;
    count = ++counts[Key(kind, std::make_pair(bits(speed), bits(drag)))];
    return (count & (count - 1)) == 0;
}

// WeaponInfo::getDrag answered 0 for a weapon whose projectile has drag.
inline void ignored(float speed, float drag)
{
    unsigned int count = 0;
    if (!file() || !due(0, speed, drag, count))
        return;
    std::fprintf(file(), "[drag] ignored speed=%g drag=%g n=%u\n", speed, drag, count);
    std::fflush(file());
}

// Aimer::getPredictedImpactPosition got a time step that is not positive.
inline void badStep(float step, float time, float speed, float drag)
{
    unsigned int count = 0;
    if (!file() || !due(1, speed, drag, count))
        return;
    std::fprintf(file(), "[drag] bad-step step=%g time=%g speed=%g drag=%g n=%u\n",
                 step, time, speed, drag, count);
    std::fflush(file());
}

// What one WeaponObject::init call saw, and what the AI weapon template holds when it returns.
struct Init
{
    const char* outcome;        // measured, skip-initialized or skip-precaching
    const char* weapon;
    const char* aiTemplate;
    const void* weaponTemplate;
    const char* projectile;     // "none" when the firearm resolves no projectile template
    int physicsType;            // of the projectile; -1 without one
    float mass;                 // of the projectile
    float drag;                 // of the projectile, unconverted
    float exitVelocity;         // of the live firearm
    bool initialized;
    float aiDrag;               // the AI template's (converted) drag
    float aiSpeed;              // the AI template's exit velocity
};

inline void initSeen(const Init& init)
{
    if (!file())
        return;
    static std::map<std::string, unsigned int> counts;
    const unsigned int count = ++counts[std::string(init.outcome) + ' ' + init.weapon];
    if ((count & (count - 1)) != 0)
        return;
    std::fprintf(file(), "[drag-init] %s weapon=%s ai=%s template=%p projectile=%s physics=%d "
                 "mass=%g drag=%g velocity=%g initialized=%d aiDrag=%g aiSpeed=%g n=%u\n",
                 init.outcome, init.weapon, init.aiTemplate, init.weaponTemplate, init.projectile,
                 init.physicsType, init.mass, init.drag, init.exitVelocity,
                 init.initialized ? 1 : 0, init.aiDrag, init.aiSpeed, count);
    std::fflush(file());
}

// WeaponObject::getDrag answered `drag` for this AI weapon template.
inline void read(const void* weaponTemplate, float drag, float speed, bool initialized)
{
    if (!file())
        return;
    static std::map<std::pair<const void*, unsigned int>, unsigned int> counts;
    const unsigned int count = ++counts[std::make_pair(weaponTemplate, bits(drag))];
    if ((count & (count - 1)) != 0)
        return;
    std::fprintf(file(), "[drag-init] read template=%p aiDrag=%g aiSpeed=%g initialized=%d n=%u\n",
                 weaponTemplate, drag, speed, initialized ? 1 : 0, count);
    std::fflush(file());
}

// One Aimer::getFiringDirection call: filled in while it runs, written when it returns.
struct Solve
{
    float speed;
    float drag;
    float distance;     // straight distance to the target at the start
    float time;         // last flight time tried; -1 when none was computed
    bool solved;

    Solve(float projectileSpeed, float projectileDrag)
        : speed(projectileSpeed), drag(projectileDrag), distance(-1.0f), time(-1.0f), solved(false) {}

    ~Solve()
    {
        unsigned int count = 0;
        if (!file() || !due(solved ? 2 : 3, speed, drag, count))
            return;
        std::fprintf(file(), "[solve] %s speed=%g drag=%g distance=%.1f time=%.3f n=%u\n",
                     solved ? "ok" : "fail", speed, drag, distance, time, count);
        std::fflush(file());
    }
};

} // namespace botdraglog
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPBOTDRAGLOG_H
