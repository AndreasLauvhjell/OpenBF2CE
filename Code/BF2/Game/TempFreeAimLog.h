// [TEMP] [CHOSEN, not recovered] Free aim log (client only, read-only).
//
// One line when free aim turns off or on, with the reason, one line when the weapon or its profile
// changes, and one line every fourth rendered frame while it is on (every frame while the view
// glides). Frame columns: frame time, zoom (0 = hip), the aim's yaw and pitch, the offset of the aim
// from the view, the part of that offset still gliding, the horizontal and vertical projection
// scale of the world view and of the first-person view, the sprint flag, and the aim's place on the
// screen (-1..1, what the hit indicator follows). Angles are in degrees. Every line starts with
// "[TEMP freeaim]", so the 003 log tool counts them with its ^\[TEMP pattern.
//
// On by default. The file is named by BF2_LOG_FREEAIM (a path; "0" turns the log off). Without it
// the name is derived from BF2_LOG_CAMERA (".../camera-<run>-client.log" -> ".../freeaim-..."),
// and otherwise it is openbf2-freeaim-client.log in the working directory. openbf2.debug.log 0
// silences it where Core/TempLog.h exists. Stops at kMaxBytes.
//
// [RETIRE-WHEN: free-aim-verified] test tree only.

#ifndef GAME_TEMPFREEAIMLOG_H
#define GAME_TEMPFREEAIMLOG_H

#if !DEDICATED

#include "../Math/Mat4.h"
#include "../RendMisc/IRenderer.h"
#include "../RendMisc/IRenderView.h"
#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define BF2_TEMPFREEAIM_ENABLED() ::dice::hfe::templog::enabled()
#else
#define BF2_TEMPFREEAIM_ENABLED() true
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace tempfreeaim {

const long kMaxBytes = 20l * 1024l * 1024l;
const float kRadToDeg = 57.29578f;

inline std::string logPath()
{
    const char* const named = std::getenv("BF2_LOG_FREEAIM");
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
            path.replace(nameAt, 7, "freeaim-");
            return path;
        }
    }
    return "openbf2-freeaim-client.log";
}

inline std::FILE* openFile()
{
    const std::string path = logPath();
    if (path.empty())
        return 0;
    std::FILE* const file = std::fopen(path.c_str(), "a");
    std::fprintf(stderr, file ? "[TEMP freeaim] logging to %s\n" : "[TEMP freeaim] cannot open %s\n",
                 path.c_str());
    if (file)
        std::fprintf(file, "# [TEMP freeaim] client log\n");
    return file;
}

// The open log, or null when it is off, silenced or full.
inline std::FILE* file()
{
    static std::FILE* const handle = openFile();
    if (!handle || !BF2_TEMPFREEAIM_ENABLED() || std::ftell(handle) >= kMaxBytes)
        return 0;
    return handle;
}

// The weapon of the last profile line, for the lines that have none of their own.
inline std::string& lastWeapon()
{
    static std::string name = "-";
    return name;
}

// Local time of day, to set a line beside the chat.
inline const char* timeNow()
{
    static char text[16];
    const std::time_t now = std::time(0);
    const std::tm* const local = std::localtime(&now);
    if (!local || std::strftime(text, sizeof(text), "%H:%M:%S", local) == 0)
        text[0] = 0;
    return text;
}

// The reason last logged; null while free aim is on.
inline const char*& lastReason()
{
    static const char* reason = "disabled";
    return reason;
}

// Logs that free aim does not apply, once per change of reason.
inline void off(const char* reason)
{
    if (lastReason() == reason)
        return;
    lastReason() = reason;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "[TEMP freeaim] off %s\n", reason);
        std::fflush(out);
    }
}

// Logs the weapon and the FreeAimComp values free aim uses for it, once per change. A weapon without
// the component shows limit=0.00,0.00.
inline void profile(const char* weapon, const char* shape, float yawLimit, float pitchLimit,
                    float zoomTime, float cameraShare = 0.0f, float sprintTime = 0.0f)
{
    char line[256];
    std::snprintf(line, sizeof(line),
                  "[TEMP freeaim] profile weapon=%.96s shape=%s limit=%.2f,%.2f zoomTime=%.3f "
                  "cameraShare=%.3f sprintTime=%.3f",
                  weapon, shape, yawLimit, pitchLimit, zoomTime, cameraShare, sprintTime);
    lastWeapon() = weapon;
    static std::string last;
    if (last == line)
        return;
    last = line;
    if (std::FILE* const out = file())
        std::fprintf(out, "%s\n", line);
}

// Logs one rendered frame with free aim; aim is the aim camera before the view is turned.
inline void frame(dx9rend::IRenderer& renderer, const Mat4& aim, int zoom, float dt,
                  float offsetYaw, float offsetPitch, float glideYaw, float glidePitch,
                  bool sprinting = false, float screenX = 0.0f, float screenY = 0.0f)
{
    static unsigned int frames = 0;
    const bool turnedOn = lastReason() != 0;
    lastReason() = 0;
    const bool gliding = glideYaw != 0.0f || glidePitch != 0.0f;
    if (!turnedOn && !gliding && (++frames % 4u) != 0)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    if (turnedOn)
        std::fprintf(out, "[TEMP freeaim] on\n");
    const Mat4* const world = renderer.getRenderView()->getProjectionMatrixPtr();
    const Mat4* const firstPerson = renderer.getRenderView2()->getProjectionMatrixPtr();
    const float flat = std::sqrt(aim.m[8] * aim.m[8] + aim.m[10] * aim.m[10]);
    std::fprintf(out,
                 "[TEMP freeaim] frame dt=%.5f zoom=%d aim=%.3f,%.3f offset=%.3f,%.3f "
                 "glide=%.3f,%.3f proj=%.4f,%.4f proj1p=%.4f,%.4f sprint=%d screen=%.4f,%.4f\n",
                 dt, zoom, std::atan2(aim.m[8], aim.m[10]) * kRadToDeg,
                 std::atan2(aim.m[9], flat) * kRadToDeg, offsetYaw * kRadToDeg,
                 offsetPitch * kRadToDeg, glideYaw * kRadToDeg, glidePitch * kRadToDeg,
                 world->m[0], world->m[5], firstPerson->m[0], firstPerson->m[5], sprinting ? 1 : 0,
                 screenX, screenY);
    static unsigned int lines = 0;
    if ((++lines % 30u) == 0)
        std::fflush(out);
}

// Logs the HUD view size and the crosshair choice free aim shifts with, once per change.
inline void hud(float width, float height, int crosshair)
{
    static float lastWidth = -1.0f;
    static float lastHeight = -1.0f;
    static int lastCrosshair = -1;
    if (width == lastWidth && height == lastHeight && crosshair == lastCrosshair)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    lastWidth = width;
    lastHeight = height;
    lastCrosshair = crosshair;
    std::fprintf(out, "[TEMP freeaim] hud view=%.1f,%.1f crosshair=%d%c", width, height, crosshair, 10);
}

// Logs one opening of a comm rose: its mode, its shift from the authored place, where the pointer
// starts (HUD units from the screen middle), the HUD view size and how many node places were written.
inline void rose(int mode, float shiftX, float shiftY, float pointerX, float pointerY,
                 float width, float height, int nodes)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "[TEMP freeaim] rose mode=%d shift=%.1f,%.1f pointer=%.1f,%.1f view=%.1f,%.1f "
                     "nodes=%d%c",
                     mode, shiftX, shiftY, pointerX, pointerY, width, height, nodes, 10);
        std::fflush(out);
    }
}

// Logs what a rose opening found: the angle between the aim camera and the spotted point (0 when the
// rose acts on what the weapon points at), the point's distance and the aim's place on the screen.
inline void spot(const char* rose, const Mat4& aim, float x, float y, float z, int netId,
                 float screenX, float screenY)
{
    // A held squad key asks every tick; log it when the key is first down.
    static std::clock_t lastSquad = 0;
    if (std::strcmp(rose, "squad") == 0)
    {
        const std::clock_t now = std::clock();
        const bool again = lastSquad != 0 && now - lastSquad < CLOCKS_PER_SEC / 2;
        lastSquad = now;
        if (again)
            return;
    }
    std::FILE* const out = file();
    if (!out)
        return;
    const float dx = x - aim.m[12];
    const float dy = y - aim.m[13];
    const float dz = z - aim.m[14];
    const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
    float angle = -1.0f;
    if (length > 0.0f && x > -3999.0f)          // -4000: nothing was found
    {
        float cosine = (dx * aim.m[8] + dy * aim.m[9] + dz * aim.m[10]) / length;
        if (cosine > 1.0f)
            cosine = 1.0f;
        if (cosine < -1.0f)
            cosine = -1.0f;
        angle = std::acos(cosine) * kRadToDeg;
    }
    std::fprintf(out,
                 "[TEMP freeaim] spot %s angle=%.3f distance=%.1f netId=%d screen=%.4f,%.4f%c",
                 rose, angle, length, netId, screenX, screenY, 10);
    std::fflush(out);
}

// Logs the zoomed free aim: one line when the zoom state changes (why it is on or off), and while it
// is on one line every eighth frame with the view scale, the box in use and the offset. Angles in
// degrees, fields of view in radians (vertical).
inline void ads(bool on, int zoom, float factor, float fov, float scale, float yawLimit,
                float pitchLimit, float share, float offsetYaw, float offsetPitch)
{
    static int lastZoom = 0;
    static bool lastOn = false;
    static unsigned int frames = 0;
    const bool changed = zoom != lastZoom || on != lastOn;
    lastZoom = zoom;
    lastOn = on;
    if (!changed && (!on || (++frames % 8u) != 0))
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    std::fprintf(out,
                 "[TEMP freeaim] ads %s zoom=%d factor=%.3f fov=%.3f scale=%.3f box=%.2f,%.2f "
                 "share=%.3f offset=%.3f,%.3f%c",
                 on ? "on" : "off", zoom, factor, fov, scale, yawLimit, pitchLimit, share,
                 offsetYaw * kRadToDeg, offsetPitch * kRadToDeg, 10);
}

// Logs where the sight pieces and the shotgun centre dot are, once per change of weapon, switch or
// state. state is what the centre dot does; dot is the place written to it then (HUD units).
inline void sights(int hideSights, int crosshair, int active, int aiming, const char* state,
                   float x, float y)
{
    static std::string last;
    char key[192];
    std::snprintf(key, sizeof(key),
                  "weapon=%.96s hideSights=%d crosshair=%d active=%d aiming=%d state=%s",
                  lastWeapon().c_str(), hideSights, crosshair, active, aiming, state);
    if (last == key)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    last = key;
    std::fprintf(out, "[TEMP freeaim] sights time=%s %s dot=%.1f,%.1f%c", timeNow(), key, x, y, 10);
    std::fflush(out);
}

// Logs where the aim movement came from, summed over eight frames with sway or recoil in them, in
// degrees (pitch positive upwards): turn is what the aim camera did, sway and recoil the parts not from
// the mouse, held the weapon's offset after them and recoiled what a counter movement may still take.
inline void sources(float turnYaw, float turnPitch, float swayYaw, float swayPitch, float recoilYaw,
                    float recoilPitch, float heldYaw, float heldPitch, float recoiledYaw,
                    float recoiledPitch)
{
    static float sum[6] = {};
    static int frames = 0;
    if (frames == 0 && swayYaw == 0.0f && swayPitch == 0.0f && recoilYaw == 0.0f && recoilPitch == 0.0f
        && recoiledYaw == 0.0f && recoiledPitch == 0.0f)
        return;
    const float now[6] = { turnYaw, turnPitch, swayYaw, swayPitch, recoilYaw, recoilPitch };
    for (int i = 0; i < 6; ++i)
        sum[i] += now[i];
    if (++frames < 8)
        return;
    if (std::FILE* const out = file())
        std::fprintf(out,
                     "[TEMP freeaim] src time=%s turn=%.3f,%.3f sway=%.3f,%.3f recoil=%.3f,%.3f "
                     "held=%.3f,%.3f recoiled=%.3f,%.3f%c",
                     timeNow(), sum[0], sum[1], sum[2], sum[3], sum[4], sum[5], heldYaw, heldPitch,
                     recoiledYaw, recoiledPitch, 10);
    for (int i = 0; i < 6; ++i)
        sum[i] = 0.0f;
    frames = 0;
}

// Logs where the zoomed weapon is against its box and recoil limit, once per change, in degrees:
// state box (inside the box), past (kept on the weapon past it) or limit (at the recoil limit, the
// rest goes to the view).
inline void recoilLimit(float limit, float boxYaw, float boxPitch, float heldYaw, float heldPitch,
                        float recoiledYaw, float recoiledPitch)
{
    static int last = -1;
    static float lastLimit = -1.0f;
    static int sinceLast = 0;
    const float yaw = std::fabs(heldYaw);
    const float pitch = std::fabs(heldPitch);
    // A margin of 0.3 degrees and at least 30 calls between two lines: no flicker at the box edge.
    const float margin = last >= 1 ? 0.0f : 0.3f;
    const bool past = yaw > boxYaw + margin || pitch > boxPitch + margin;
    const bool full = limit > 0.0f && (yaw > limit - 0.05f || pitch > limit - 0.05f);
    const int now = full ? 2 : (past ? 1 : 0);
    ++sinceLast;
    if ((now == last && std::fabs(limit - lastLimit) < 0.5f) || (last >= 0 && sinceLast < 30))
        return;
    sinceLast = 0;
    std::FILE* const out = file();
    if (!out)
        return;
    last = now;
    lastLimit = limit;
    std::fprintf(out,
                 "[TEMP freeaim] recoillimit time=%s weapon=%s state=%s limit=%.2f box=%.2f,%.2f "
                 "held=%.2f,%.2f recoiled=%.2f,%.2f%c",
                 timeNow(), lastWeapon().c_str(), now == 2 ? "limit" : (now == 1 ? "past" : "box"),
                 limit, boxYaw, boxPitch, heldYaw, heldPitch, recoiledYaw, recoiledPitch, 10);
}

// Logs whether a deployed bipod has turned free aim off, once per change.
inline void bipod(bool off)
{
    static bool last = false;
    if (off == last)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    last = off;
    std::fprintf(out, "[TEMP freeaim] bipod time=%s weapon=%s freeAim=%s%c", timeNow(),
                 lastWeapon().c_str(), off ? "off" : "on", 10);
    std::fflush(out);
}

// Logs the live console values, once per change.
inline void settings(const char* line)
{
    static std::string last;
    if (last == line)
        return;
    std::FILE* const out = file();
    if (!out)
        return;
    last = line;
    std::fprintf(out, "[TEMP freeaim] settings time=%s weapon=%s %s%c", timeNow(), lastWeapon().c_str(),
                 line, 10);
}

} // namespace tempfreeaim
} // namespace hfe
} // namespace dice

#undef BF2_TEMPFREEAIM_ENABLED

#endif // !DEDICATED
#endif // GAME_TEMPFREEAIMLOG_H
