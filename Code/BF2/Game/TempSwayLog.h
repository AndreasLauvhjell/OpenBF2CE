// [TEMP] [CHOSEN, not recovered] Gun sway log (client only, local human player, read-only).
//
// One line when the active weapon changes (with or without a sway component) and one line per input
// tick while that weapon sways and is zoomed in or the breath is held. Columns: dt, zoom, the
// weapon's mouse speed modifier, the player's own mouse look (own), the mouse look after sway (out),
// sprint, crouch and lie input, hold-breath state, the hold meter, the pose scale and
// openbf2.sway.scale and the suppression factor (supp, 1 = no suppression).
//
// On by default. The file is named by BF2_LOG_SWAY (a path; "0" turns the log off). Without it the
// name is derived from BF2_LOG_CAMERA (".../camera-<run>-client.log" -> ".../sway-..."), so the
// test start bats need no change, and otherwise it is openbf2-sway-client.log in the working
// directory. openbf2.debug.log 0 silences it where Core/TempLog.h exists. Stops at kMaxBytes.
//
// [RETIRE-WHEN: gun-sway-verified] test tree only.

#ifndef GAME_TEMPSWAYLOG_H
#define GAME_TEMPSWAYLOG_H

#if !DEDICATED

#include "Objects/IObject.h"
#include "Objects/IObjectTemplate.h"
#include "Objects/IWeaponObject.h"
#include "Objects/Weapons/SwayComponents/DefaultSwayComp.h"
#include "../Core/Ids.h"
#include "../IO/Input/PlayerInput.h"
#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define BF2_TEMPSWAY_ENABLED() ::dice::hfe::templog::enabled()
#else
#define BF2_TEMPSWAY_ENABLED() true
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace tempsway {

const long kMaxBytes = 20l * 1024l * 1024l;

inline std::string logPath()
{
    const char* const named = std::getenv("BF2_LOG_SWAY");
    if (named && *named)
        return std::string(named) == "0" ? std::string() : std::string(named);
    const char* const camera = std::getenv("BF2_LOG_CAMERA");
    if (camera && *camera)
    {
        std::string path(camera);
        const std::string::size_type slash = path.find_last_of("\\/");
        const std::string::size_type nameAt = slash == std::string::npos ? 0 : slash + 1;
        if (path.compare(nameAt, 7, "camera-") == 0)
        {
            path.replace(nameAt, 7, "sway-");
            return path;
        }
    }
    return "openbf2-sway-client.log";
}

inline std::FILE* openFile()
{
    const std::string path = logPath();
    if (path.empty())
        return 0;
    std::FILE* const file = std::fopen(path.c_str(), "a");
    std::fprintf(stderr, file ? "[TEMP sway] logging to %s\n" : "[TEMP sway] cannot open %s\n",
                 path.c_str());
    if (file)
        std::fprintf(file, "# [TEMP sway] client log\n");
    return file;
}

// The open log, or null when it is off, silenced or full.
inline std::FILE* file()
{
    static std::FILE* const handle = openFile();
    if (!handle || !BF2_TEMPSWAY_ENABLED() || std::ftell(handle) >= kMaxBytes)
        return 0;
    return handle;
}

// Logs a change of the local player's active weapon.
inline void weapon(world::IObject* active, bool hasSway)
{
    static const world::IObject* last = 0;
    if (active == last)
        return;
    last = active;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "weapon %s sway=%d\n",
                     active->getTemplate()->getName().c_str(), hasSway ? 1 : 0);
        std::fflush(out);
    }
}

// Logs one input tick after the sway ran; ownX/ownY are the mouse look before it.
inline void tick(world::IObject* active, const world::IWeaponSwayComp& sway,
                 const io::PlayerInput& input, float ownX, float ownY, float dt)
{
    world::IWeaponObject* const face = static_cast<world::IWeaponObject*>(
        active->queryInterface(world::IID_IWeaponObject));
    const int zoom = face ? face->getZoom() : -1;
    // A weapon that sways without zoom (a stationary gun) is logged while the sway moves the look.
    const bool moved = input.inputs[io::PIMouseLookX] != ownX
        || input.inputs[io::PIMouseLookY] != ownY;
    if (zoom < 1 && !sway.isHolding() && !moved)
        return;
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick dt=%.5f zoom=%d mod=%.3f mapped=%d%d own=%.4f,%.4f out=%.4f,%.4f "
                     "sprint=%.2f crouch=%.2f lie=%.2f hold=%d used=%.3f pose=%.3f scale=%.2f supp=%.3f mo=%d\n",
                     dt, zoom, face ? face->getMouseSpeedMod() : 0.0f,
                     static_cast<int>((input.mappingFlags >> io::PIMouseLookX) & 1ULL),
                     static_cast<int>((input.mappingFlags >> io::PIMouseLookY) & 1ULL),
                     ownX, ownY, input.inputs[io::PIMouseLookX], input.inputs[io::PIMouseLookY],
                     input.inputs[io::PISprint], input.inputs[io::PICrouch],
                     input.inputs[io::PILie], sway.isHolding() ? 1 : 0,
                     sway.getHoldMeter(), sway.getPoseScale(), world::swayScale(),
                     world::suppressionSwayFactor(),
                     world::swayMouseOverrides() ? 1 : 0);
        static unsigned int lines = 0;
        if ((++lines % 30u) == 0)
            std::fflush(out);
    }
}

} // namespace tempsway
} // namespace hfe
} // namespace dice

#undef BF2_TEMPSWAY_ENABLED

#endif // !DEDICATED
#endif // GAME_TEMPSWAYLOG_H
