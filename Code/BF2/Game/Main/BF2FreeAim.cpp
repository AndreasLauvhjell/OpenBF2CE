// Path: [CHOSEN] beside BF2Render.cpp.
// Contents: [CHOSEN, not recovered] free aim from the hip: the offset between the aim camera and the
// rendered view, the per-weapon shape it is kept in, the eased return of the view, and when it applies.

#include "BF2FreeAim.h"

#if !DEDICATED

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

#include "../../../RendDX9Abi/FreeAimAbi.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../RendMisc/IRenderer.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../TempFreeAimLog.h"                       // [TEMP] free aim log

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;

namespace freeaim {

namespace {

const float kDegToRad = 0.017453293f;
const float kMaxLimitDegrees = 30.0f;
const float kMaxZoomTime = 2.0f;     // seconds
const float kJumpCosine = 0.5f;      // an aim that turns more than 60 degrees in a frame is a jump
const float kNoOffset = 0.0001f;     // radians; a smaller offset is not worth a glide

struct WeaponProfile
{
    std::string weapon;              // template name
    FreeAimComp comp;
};

struct Settings
{
    int                        enabled;
    FreeAimComp                defaults;
    std::vector<WeaponProfile> weapons;

    Settings() : enabled(0)
    {
        defaults.shape = AimShapeBox;
        defaults.yawLimit = 6.0f;
        defaults.pitchLimit = 4.0f;
        defaults.zoomTime = 0.22f;
    }
};

Settings& options()
{
    static Settings s;
    return s;
}

struct Angles
{
    float yaw;                       // radians, the aim to the right of the view
    float pitch;                     // radians, the aim above the view
};

// An offset on its way to zero. It starts and stops without a jerk.
struct Glide
{
    Angles from;
    float  elapsed;                  // seconds
    float  length;                   // seconds; 0 while no glide runs
};

struct State
{
    Angles      held;                // the part of the offset the shape keeps
    Glide       glide;               // the part of the offset that is gliding away
    FreeAimComp limits;              // the profile of the last frame
    float       right[3];            // the aim axes of the last frame
    float       up[3];
    float       forward[3];
    bool        hasLast;
    bool        active;
    bool        published;           // a non-zero offset is in the settings
};

State& state()
{
    static State s = State();
    return s;
}

float clampTo(float value, float limit)
{
    return value > limit ? limit : (value < -limit ? -limit : value);
}

float limitDegrees(float degrees)
{
    if (!(degrees > 0.0f))
        return 0.0f;
    return degrees > kMaxLimitDegrees ? kMaxLimitDegrees : degrees;
}

float zoomSeconds(float seconds)
{
    if (!(seconds > 0.0f))
        return 0.0f;
    return seconds > kMaxZoomTime ? kMaxZoomTime : seconds;
}

float dot(const float* a, const float* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

char lowerAscii(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool sameName(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (std::string::size_type i = 0; i < a.size(); ++i)
        if (lowerAscii(a[i]) != lowerAscii(b[i]))
            return false;
    return true;
}

bool parseShape(const std::string& name, AimShape& shape)
{
    if (sameName(name, "box"))
        shape = AimShapeBox;
    else if (sameName(name, "ellipse") || sameName(name, "circle"))
        shape = AimShapeEllipse;
    else
        return false;
    return true;
}

const char* shapeName(AimShape shape)
{
    return shape == AimShapeEllipse ? "ellipse" : "box";
}

// The profile of a weapon, with the inherited values filled in. weapon may be null.
FreeAimComp profileFor(const world::IObject* weapon)
{
    const Settings& o = options();
    if (weapon && weapon->getTemplate() && !o.weapons.empty())
    {
        const std::string& name = weapon->getTemplate()->getName();
        for (std::vector<WeaponProfile>::const_iterator it = o.weapons.begin();
             it != o.weapons.end(); ++it)
        {
            if (sameName(it->weapon, name))
            {
                FreeAimComp comp = it->comp;
                if (comp.zoomTime < 0.0f)
                    comp.zoomTime = o.defaults.zoomTime;
                return comp;
            }
        }
    }
    return o.defaults;
}

bool sameOutline(const FreeAimComp& a, const FreeAimComp& b)
{
    return a.shape == b.shape && a.yawLimit == b.yawLimit && a.pitchLimit == b.pitchLimit;
}

// The nearest offset inside the weapon's shape. An ellipse pulls a point outside it toward the
// middle, so an aim pushed along the edge slides around it.
Angles keepInside(const FreeAimComp& comp, Angles offset)
{
    const float yaw = comp.yawLimit * kDegToRad;
    const float pitch = comp.pitchLimit * kDegToRad;
    if (comp.shape == AimShapeEllipse && yaw > 0.0f && pitch > 0.0f)
    {
        const float x = offset.yaw / yaw;
        const float y = offset.pitch / pitch;
        const float square = x * x + y * y;
        if (square > 1.0f)
        {
            const float shrink = 1.0f / std::sqrt(square);
            offset.yaw *= shrink;
            offset.pitch *= shrink;
        }
        return offset;
    }
    offset.yaw = clampTo(offset.yaw, yaw);
    offset.pitch = clampTo(offset.pitch, pitch);
    return offset;
}

// What is left of the glide now.
Angles glideOffset(const Glide& glide)
{
    Angles now = { 0.0f, 0.0f };
    if (glide.length > 0.0f)
    {
        const float t = glide.elapsed / glide.length;
        const float left = 1.0f - t * t * (3.0f - 2.0f * t);   // smoothstep: no speed at either end
        now.yaw = glide.from.yaw * left;
        now.pitch = glide.from.pitch * left;
    }
    return now;
}

void stopGlide(Glide& glide)
{
    glide.from.yaw = 0.0f;
    glide.from.pitch = 0.0f;
    glide.elapsed = 0.0f;
    glide.length = 0.0f;
}

void advanceGlide(Glide& glide, float dt)
{
    if (!(glide.length > 0.0f) || !(dt > 0.0f))
        return;
    glide.elapsed += dt;
    if (glide.elapsed >= glide.length)
        stopGlide(glide);
}

// Moves the held offset, less keep, into the glide, so the total does not change in this frame.
void releaseOffset(State& s, Angles keep, float seconds)
{
    const Angles gliding = glideOffset(s.glide);
    const Angles released = { s.held.yaw - keep.yaw, s.held.pitch - keep.pitch };
    s.held = keep;
    if (std::fabs(released.yaw) < kNoOffset && std::fabs(released.pitch) < kNoOffset)
        return;
    stopGlide(s.glide);
    if (!(seconds > 0.0f))
        return;
    s.glide.from.yaw = gliding.yaw + released.yaw;
    s.glide.from.pitch = gliding.pitch + released.pitch;
    s.glide.length = seconds;
}

void publish(float tanX, float tanY)
{
    State& s = state();
    const bool nonZero = tanX != 0.0f || tanY != 0.0f;
    if (!settings || (!nonZero && !s.published))
        return;
    static const std::string nameX(renddx9abi::freeaim::kSettingTanX);
    static const std::string nameY(renddx9abi::freeaim::kSettingTanY);
    settings->floatSet(nameX, tanX);
    settings->floatSet(nameY, tanY);
    s.published = nonZero;
}

// Why the view must be the aim at once; null when the player is on foot in first person.
const char* blockedBy(world::IPlayer& player)
{
    if (!options().enabled)
        return "disabled";
    if (!player.getIsAlive() || player.getIsManDown())
        return "not alive";
    if (player.getFreeCameraEnabled() || player.getOverheadCameraEnabled())
        return "free or overhead camera";
    if (!player.getVehicle() || player.getVehicle() != player.getDefaultVehicle())
        return "in a vehicle";
    if (!player.hasFirstPersonView())
        return "not first person";
    return 0;
}

// The weapon the soldier holds; null without one.
world::IObject* activeWeapon(world::IPlayer& player)
{
    world::IPlayerControlObject* const control = static_cast<world::IPlayerControlObject*>(
        player.getVehicle()->queryInterface(world::IID_IPlayerControlObject));
    return control ? control->getActiveWeapon(0) : 0;
}

// The zoom level of a weapon; -1 without a weapon.
int weaponZoom(world::IObject* weapon)
{
    world::IWeaponObject* const face = weapon
        ? static_cast<world::IWeaponObject*>(weapon->queryInterface(world::IID_IWeaponObject))
        : 0;
    return face ? face->getZoom() : -1;
}

} // namespace

void setEnabled(int enabled)       { options().enabled = enabled ? 1 : 0; }
int  getEnabled()                  { return options().enabled; }
void setYawLimit(float degrees)    { options().defaults.yawLimit = limitDegrees(degrees); }
float getYawLimit()                { return options().defaults.yawLimit; }
void setPitchLimit(float degrees)  { options().defaults.pitchLimit = limitDegrees(degrees); }
float getPitchLimit()              { return options().defaults.pitchLimit; }
void setZoomTime(float seconds)    { options().defaults.zoomTime = zoomSeconds(seconds); }
float getZoomTime()                { return options().defaults.zoomTime; }
std::string getShape()             { return shapeName(options().defaults.shape); }
bool isActive()                    { return state().active; }

void setShape(const std::string& name)
{
    parseShape(name, options().defaults.shape);
}

std::string setWeaponProfile(const std::string& weapon, const std::string& shape, float yawLimit,
                             float pitchLimit, float zoomTime)
{
    WeaponProfile profile;
    profile.weapon = weapon;
    if (weapon.empty() || !parseShape(shape, profile.comp.shape))
        return "freeAimWeapon: not stored, use <weapon> <box|ellipse|circle> <yaw> [pitch] [zoomTime]";
    profile.comp.yawLimit = limitDegrees(yawLimit);
    profile.comp.pitchLimit = pitchLimit < 0.0f ? profile.comp.yawLimit : limitDegrees(pitchLimit);
    profile.comp.zoomTime = zoomTime < 0.0f ? -1.0f : zoomSeconds(zoomTime);

    std::vector<WeaponProfile>& weapons = options().weapons;
    std::vector<WeaponProfile>::iterator it = weapons.begin();
    while (it != weapons.end() && !sameName(it->weapon, weapon))
        ++it;
    if (it == weapons.end())
        weapons.push_back(profile);
    else
        *it = profile;

    std::ostringstream out;
    out << "freeAimWeapon " << weapon << ": " << shapeName(profile.comp.shape) << ' '
        << profile.comp.yawLimit << ' ' << profile.comp.pitchLimit;
    if (profile.comp.zoomTime >= 0.0f)
        out << ' ' << profile.comp.zoomTime;
    return out.str();
}

void reset()
{
    State& s = state();
    s.held.yaw = 0.0f;
    s.held.pitch = 0.0f;
    stopGlide(s.glide);
    s.hasLast = false;
    s.active = false;
    publish(0.0f, 0.0f);
}

void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt)
{
    State& s = state();
    if (const char* const reason = blockedBy(player))
    {
        tempfreeaim::off(reason);                                        // [TEMP] free aim log
        reset();
        return;
    }

    world::IObject* const weapon = activeWeapon(player);
    const int zoom = weaponZoom(weapon);
    const bool hip = zoom == 0;
    const FreeAimComp limits = profileFor(weapon);

    advanceGlide(s.glide, dt);
    if (s.hasLast)
    {
        const float* const f = &camera.m[8];
        const float x = dot(f, s.right);
        const float y = dot(f, s.up);
        const float z = dot(f, s.forward);
        if (z < kJumpCosine)
        {
            s.held.yaw = 0.0f;
            s.held.pitch = 0.0f;
            stopGlide(s.glide);
        }
        else if (hip)
        {
            s.held.yaw += std::atan2(x, z);
            s.held.pitch += std::atan2(y, std::sqrt(x * x + z * z));
        }
    }
    if (!hip)
    {
        // Aiming: the view glides to the weapon.
        const Angles none = { 0.0f, 0.0f };
        releaseOffset(s, none, limits.zoomTime);
    }
    else if (s.hasLast && !sameOutline(limits, s.limits))
    {
        // Another weapon or a changed setting: an aim now outside the shape glides back into it.
        releaseOffset(s, keepInside(limits, s.held), limits.zoomTime);
    }
    else
    {
        s.held = keepInside(limits, s.held);
    }

    for (int i = 0; i < 3; ++i)
    {
        s.right[i] = camera.m[i];
        s.up[i] = camera.m[4 + i];
        s.forward[i] = camera.m[8 + i];
    }
    s.limits = limits;
    s.hasLast = true;
    s.active = hip && (limits.yawLimit > 0.0f || limits.pitchLimit > 0.0f || s.glide.length > 0.0f);

    const Angles gliding = glideOffset(s.glide);
    const float yaw = s.held.yaw + gliding.yaw;
    const float pitch = s.held.pitch + gliding.pitch;
    const float tanX = std::tan(yaw);
    const float tanY = std::tan(pitch);
    tempfreeaim::profile(weapon && weapon->getTemplate()                 // [TEMP] free aim log
                             ? weapon->getTemplate()->getName().c_str() : "-",
                         shapeName(limits.shape), limits.yawLimit, limits.pitchLimit,
                         limits.zoomTime);
    tempfreeaim::frame(renderer, camera, zoom, dt, yaw, pitch,           // [TEMP] free aim log
                       gliding.yaw, gliding.pitch);
    renddx9abi::freeaim::turnCamera(camera.m, -tanX, -tanY);
    publish(tanX, tanY);
}

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
