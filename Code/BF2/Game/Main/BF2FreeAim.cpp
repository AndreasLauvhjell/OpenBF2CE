// Path: [CHOSEN] beside BF2Render.cpp.
// Contents: [CHOSEN, not recovered] free aim from the hip: the offset between the aim camera and the
// rendered view, the shape of the weapon's FreeAimComp it is kept in, how the mouse movement is split
// between view and aim, the eased return of the view, when it applies, and where the aim is on the
// screen.

#include "BF2FreeAim.h"

#if !DEDICATED

#include <cmath>
#include <string>

#include "../../../RendDX9Abi/FreeAimAbi.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../RendMisc/IRenderer.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../Objects/Weapons/FreeAimComponents/FreeAimCompTemplate.h"
#include "../TempFreeAimLog.h"                       // [TEMP] free aim log

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;

namespace freeaim {

namespace {

const float kDegToRad = 0.017453293f;
const float kMaxLimitDegrees = 30.0f;
const float kMaxZoomTime = 2.0f;     // seconds; also the largest sprintTime
const float kBareZoomTime = 0.22f;   // seconds; the glide of a weapon without FreeAimComp
const float kBareSprintTime = 0.2f;  // seconds
const float kJumpCosine = 0.5f;      // an aim that turns more than 60 degrees in a frame is a jump
const float kNoOffset = 0.0001f;     // radians; a smaller offset is not worth a glide

int g_enabled = 0;
int g_crosshair = 0;

// The free aim values of the active weapon, clamped. Limits of 0 are a weapon without free aim.
struct Limits
{
    world::FreeAimShape shape;
    float yawLimit;                  // degrees, 0..30
    float pitchLimit;                // degrees, 0..30
    float zoomTime;                  // seconds, 0..2
    float cameraShare;               // 0..1
    float sprintTime;                // seconds, 0..2
};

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
    Limits      limits;              // the weapon values of the last frame
    float       right[3];            // the aim axes of the last frame
    float       up[3];
    float       forward[3];
    bool        hasLast;
    bool        active;
    bool        published;           // a non-zero offset is in the settings
    float       screenX;             // the aim on the screen, -1..1 from the middle to the right edge
    float       screenY;             // the aim on the screen, -1..1 from the middle to the top edge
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

// value kept within 0..largest; not a number counts as 0.
float atMost(float value, float largest)
{
    if (!(value > 0.0f))
        return 0.0f;
    return value > largest ? largest : value;
}

float dot(const float* a, const float* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

const char* shapeName(world::FreeAimShape shape)
{
    return shape == world::FreeAimShape_Ellipse ? "ellipse" : "box";
}

// The values of the weapon template's FreeAimComp. weapon may be null.
Limits limitsFor(const world::IObject* weapon)
{
    Limits limits = { world::FreeAimShape_Box, 0.0f, 0.0f, kBareZoomTime, 0.0f, kBareSprintTime };
    if (!weapon || !weapon->getTemplate())
        return limits;
    world::IObjectTemplateComponent* const held =
        weapon->getTemplate()->getComponentFromClassID(world::CID_FreeAimCompTemplate);
    if (!held)
        return limits;
    const world::FreeAimCompTemplate* const comp = static_cast<world::FreeAimCompTemplate*>(
        held->queryImplementation(world::CID_FreeAimCompTemplate));
    if (!comp)
        return limits;
    limits.shape = comp->shape;
    limits.yawLimit = atMost(comp->yawLimit, kMaxLimitDegrees);
    limits.pitchLimit = atMost(comp->pitchLimit, kMaxLimitDegrees);
    limits.zoomTime = atMost(comp->zoomTime, kMaxZoomTime);
    limits.cameraShare = atMost(comp->cameraShare, 1.0f);
    limits.sprintTime = atMost(comp->sprintTime, kMaxZoomTime);
    return limits;
}

bool sameOutline(const Limits& a, const Limits& b)
{
    return a.shape == b.shape && a.yawLimit == b.yawLimit && a.pitchLimit == b.pitchLimit;
}

// The nearest offset inside the weapon's shape. An ellipse pulls a point outside it toward the
// middle, so an aim pushed along the edge slides around it.
Angles keepInside(const Limits& comp, Angles offset)
{
    const float yaw = comp.yawLimit * kDegToRad;
    const float pitch = comp.pitchLimit * kDegToRad;
    if (comp.shape == world::FreeAimShape_Ellipse && yaw > 0.0f && pitch > 0.0f)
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
    if (!g_enabled)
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

// [CHOSEN, not recovered] True while the soldier sprints: the flag the retail HUD reads for its sprint
// crosshair (HudVehicleFrontiers, IPlayerControlObject::getIsSprinting).
bool isSprinting(world::IPlayer& player)
{
    world::IPlayerControlObject* const control = static_cast<world::IPlayerControlObject*>(
        player.getVehicle()->queryInterface(world::IID_IPlayerControlObject));
    return control && control->getIsSprinting();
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

void setEnabled(int enabled)       { g_enabled = enabled ? 1 : 0; }
int  getEnabled()                  { return g_enabled; }
void setCrosshair(int enabled)     { g_crosshair = enabled ? 1 : 0; }
int  getCrosshair()                { return g_crosshair; }
bool isActive()                    { return state().active; }

void aimOnScreen(float& x, float& y)
{
    const State& s = state();
    x = s.screenX;
    y = s.screenY;
}

void reset()
{
    State& s = state();
    s.held.yaw = 0.0f;
    s.held.pitch = 0.0f;
    stopGlide(s.glide);
    s.hasLast = false;
    s.active = false;
    s.screenX = 0.0f;
    s.screenY = 0.0f;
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
    const bool sprinting = isSprinting(player);
    // [CHOSEN, not recovered] A sprint, like a zoom, brings the view to the aim, and the aim stays
    // in the middle until the sprint ends.
    const bool hip = zoom == 0 && !sprinting;
    const Limits limits = limitsFor(weapon);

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
            // The view takes its share of the aim movement, the aim moves on the screen by the
            // rest. What the outline cuts off below goes to the view as well.
            const float onScreen = 1.0f - limits.cameraShare;
            s.held.yaw += onScreen * std::atan2(x, z);
            s.held.pitch += onScreen * std::atan2(y, std::sqrt(x * x + z * z));
        }
    }
    if (!hip)
    {
        // Aiming or sprinting: the view glides to the weapon.
        const Angles none = { 0.0f, 0.0f };
        releaseOffset(s, none, sprinting ? limits.sprintTime : limits.zoomTime);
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
    // Where the aim is on the screen: the world projection's scale turns the tangents into the
    // -1..1 range of the view. The hit indicator follows it (Menu/HudAmmo).
    const Mat4* const projection = renderer.getRenderView()
        ? renderer.getRenderView()->getProjectionMatrixPtr() : 0;
    s.screenX = projection ? tanX * projection->m[0] : 0.0f;
    s.screenY = projection ? tanY * projection->m[5] : 0.0f;
    tempfreeaim::profile(weapon && weapon->getTemplate()                 // [TEMP] free aim log
                             ? weapon->getTemplate()->getName().c_str() : "-",
                         shapeName(limits.shape), limits.yawLimit, limits.pitchLimit,
                         limits.zoomTime, limits.cameraShare, limits.sprintTime);
    tempfreeaim::frame(renderer, camera, zoom, dt, yaw, pitch,           // [TEMP] free aim log
                       gliding.yaw, gliding.pitch, sprinting, s.screenX, s.screenY);
    renddx9abi::freeaim::turnCamera(camera.m, -tanX, -tanY);
    publish(tanX, tanY);
}

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
