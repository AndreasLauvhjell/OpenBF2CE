// Path: [CHOSEN] beside BF2Render.cpp.
// Contents: [CHOSEN, not recovered] boxed free aim from the hip: the offset between the aim camera
// and the rendered view, the box it is kept in, and when it applies.

#include "BF2FreeAim.h"

#if !DEDICATED

#include <cmath>
#include <string>

#include "../../../RendDX9Abi/FreeAimAbi.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../RendMisc/IRenderer.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../TempFreeAimLog.h"                       // [TEMP] free aim log

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;

namespace freeaim {

namespace {

const float kDegToRad = 0.017453293f;
const float kMaxBoxDegrees = 30.0f;
const float kReturnTime = 0.05f;     // seconds; the offset falls to 1/e in this time when zooming
const float kJumpCosine = 0.5f;      // an aim that turns more than 60 degrees in a frame is a jump

struct State
{
    int   enabled;
    float boxYaw;                    // degrees
    float boxPitch;                  // degrees
    float offsetYaw;                 // radians, the aim to the right of the view
    float offsetPitch;               // radians, the aim above the view
    float right[3];                  // the aim axes of the last frame
    float up[3];
    float forward[3];
    bool  hasLast;
    bool  active;
    bool  published;                 // a non-zero offset is in the settings
};

State& state()
{
    static State s = { 0, 6.0f, 4.0f, 0.0f, 0.0f, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 },
                       false, false, false };
    return s;
}

float clampTo(float value, float limit)
{
    return value > limit ? limit : (value < -limit ? -limit : value);
}

float boxDegrees(float degrees)
{
    if (!(degrees > 0.0f))
        return 0.0f;
    return degrees > kMaxBoxDegrees ? kMaxBoxDegrees : degrees;
}

float dot(const float* a, const float* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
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
    if (!state().enabled)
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

// The zoom level of the soldier's weapon; -1 without a weapon.
int weaponZoom(world::IPlayer& player)
{
    world::IPlayerControlObject* const control = static_cast<world::IPlayerControlObject*>(
        player.getVehicle()->queryInterface(world::IID_IPlayerControlObject));
    world::IObject* const weapon = control ? control->getActiveWeapon(0) : 0;
    world::IWeaponObject* const face = weapon
        ? static_cast<world::IWeaponObject*>(weapon->queryInterface(world::IID_IWeaponObject))
        : 0;
    return face ? face->getZoom() : -1;
}

} // namespace

void setEnabled(int enabled)       { state().enabled = enabled ? 1 : 0; }
int  getEnabled()                  { return state().enabled; }
void setBoxYaw(float degrees)      { state().boxYaw = boxDegrees(degrees); }
float getBoxYaw()                  { return state().boxYaw; }
void setBoxPitch(float degrees)    { state().boxPitch = boxDegrees(degrees); }
float getBoxPitch()                { return state().boxPitch; }
bool isActive()                    { return state().active; }

void reset()
{
    State& s = state();
    s.offsetYaw = 0.0f;
    s.offsetPitch = 0.0f;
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

    const int zoom = weaponZoom(player);
    const bool hip = zoom == 0;

    if (s.hasLast)
    {
        const float* const f = &camera.m[8];
        const float x = dot(f, s.right);
        const float y = dot(f, s.up);
        const float z = dot(f, s.forward);
        if (z < kJumpCosine)
        {
            s.offsetYaw = 0.0f;
            s.offsetPitch = 0.0f;
        }
        else if (hip)
        {
            s.offsetYaw = clampTo(s.offsetYaw + std::atan2(x, z), s.boxYaw * kDegToRad);
            s.offsetPitch = clampTo(s.offsetPitch + std::atan2(y, std::sqrt(x * x + z * z)),
                                    s.boxPitch * kDegToRad);
        }
    }
    if (!hip)
    {
        // Aiming: the view moves to the weapon in a short time.
        const float keep = dt > 0.0f ? std::exp(-dt / kReturnTime) : 1.0f;
        s.offsetYaw *= keep;
        s.offsetPitch *= keep;
        if (std::fabs(s.offsetYaw) < 0.0001f && std::fabs(s.offsetPitch) < 0.0001f)
        {
            s.offsetYaw = 0.0f;
            s.offsetPitch = 0.0f;
        }
    }

    for (int i = 0; i < 3; ++i)
    {
        s.right[i] = camera.m[i];
        s.up[i] = camera.m[4 + i];
        s.forward[i] = camera.m[8 + i];
    }
    s.hasLast = true;
    s.active = hip;

    const float tanX = std::tan(s.offsetYaw);
    const float tanY = std::tan(s.offsetPitch);
    tempfreeaim::frame(renderer, camera, zoom, dt, s.offsetYaw, s.offsetPitch); // [TEMP] free aim log
    renddx9abi::freeaim::turnCamera(camera.m, -tanX, -tanY);
    publish(tanX, tanY);
}

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
