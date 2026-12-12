// Path: [CHOSEN] beside BF2Render.cpp.
// Contents: [CHOSEN, not recovered] free aim from the hip: the offset between the aim camera and the
// rendered view, the shape of the weapon's FreeAimComp it is kept in, how the mouse movement is split
// between view and aim, the eased return of the view, when it applies, and where the aim is on the
// screen.

#include "BF2FreeAim.h"
#include "PipScopeLink.h"                             // pipScopeShownFov

#if !DEDICATED

#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

#include "../../../RendDX9Abi/FreeAimAbi.h"
#include "../../Core/FreeAimSources.h"
#include "../../Core/Ids.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../RendMisc/IRenderer.h"
#include "../../RendMisc/IRenderView.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IWeaponObject.h"
#include "../Objects/Weapons/FreeAimComponents/FreeAimCompTemplate.h"
#include "../TempFreeAimLog.h"                       // [TEMP] free aim log
// The bipod feature has its own branch; without it no weapon counts as deployed.
#if __has_include("../Objects/Weapons/BipodComponents/DefaultBipodComp.h")
#include "../Objects/Weapons/BipodComponents/DefaultBipodComp.h"
#define BF2_FREEAIM_HAS_BIPOD 1
#endif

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
int g_crosshair = -1;

// The free aim values of the active weapon, clamped. Limits of 0 are a weapon without free aim.
struct Limits
{
    world::FreeAimShape shape;
    float yawLimit;                  // degrees, 0..30
    float pitchLimit;                // degrees, 0..30
    float zoomTime;                  // seconds, 0..2
    float cameraShare;               // 0..1
    float sprintTime;                // seconds, 0..2
    int   ads;                       // -1 by zoom step, 0 never, 1 always
    float adsYawLimit;               // degrees as seen at hip view
    float adsPitchLimit;             // degrees as seen at hip view
    float adsCameraShare;            // 0..1
    float adsZoomTime;               // seconds; below 0 zoomTime
    int   sprintCenter;              // 0/1
    int   crosshair;                 // 0/1
    int   rose;                      // 0/1
    int   hitIndicator;              // 0/1
    int   hideSights;                // 0/1
    float swayOnWeapon;              // 0..1
    float recoilOnWeapon;            // 0..1
    float adsSwayOnWeapon;           // 0..1
    float adsRecoilOnWeapon;         // 0..1
    float recoilCounter;             // 0..1
    int   bipod;                     // 0/1
    float adsRecoilLimit;            // degrees as seen at hip view
    float recoilLimit;               // degrees of this frame's view; 0 the box only
    unsigned written;                // Written_* bits: values the weapon's tweak lines changed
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
    Angles      recoil;              // how far recoil has pushed the weapon from where it was
    Glide       glide;               // the part of the offset that is gliding away
    Limits      limits;              // the weapon values of the last frame
    float       right[3];            // the aim axes of the last frame
    float       up[3];
    float       forward[3];
    bool        hasLast;
    bool        active;
    bool        published;           // a non-zero offset is in the settings
    int         mode;                // a Mode of the last frame
    int         crosshair;           // the HUD choices of the weapon of the last frame
    int         rose;
    int         hitIndicator;
    int         hideSights;
    float       screenX;             // the aim on the screen, -1..1 from the middle to the right edge
    float       screenY;             // the aim on the screen, -1..1 from the middle to the top edge
};

// How the aim is held: in the middle, in the weapon's box, or in the box of a zoomed sight.
enum Mode
{
    Mode_Centred,
    Mode_Hip,
    Mode_Ads
};

State& state()
{
    static State s = [] {
        State first = State();
        first.rose = 1;
        first.hitIndicator = 1;
        first.hideSights = 1;
        return first;
    }();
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

// [CHOSEN, not recovered] The client part of the weapon handling presets (openbf2.weapon.preset,
// META/notes/weaponhandling/master-presets.md). A preset fills only the values a weapon's tweak lines
// did not change; a single console value typed afterwards still wins. A tweak line that repeats the
// code default counts as not written, so old data keeps working. -1 = the preset says nothing.
enum Written
{
    Written_Yaw = 1u << 0, Written_Pitch = 1u << 1, Written_Share = 1u << 2, Written_ZoomTime = 1u << 3,
    Written_AdsYaw = 1u << 4, Written_AdsPitch = 1u << 5, Written_AdsShare = 1u << 6,
    Written_AdsZoomTime = 1u << 7, Written_Sway = 1u << 8, Written_Recoil = 1u << 9,
    Written_AdsSway = 1u << 10, Written_AdsRecoil = 1u << 11, Written_Hit = 1u << 12,
    Written_RecoilCounter = 1u << 13
};

struct PresetValues
{
    float yaw, pitch, share, zoomTime;            // hip box (degrees), camera share, glide seconds
    float adsYaw, adsPitch, adsShare, adsZoomTime; // the same zoomed; box as seen at hip view
    float sway, recoil, adsSway, adsRecoil;       // 0..1: part kept on the weapon
    int   hit;                                    // hit indicator follows the aim
    float recoilCounter;                          // 0..1: how much of the recoil the view counters; -1 = say nothing
};

enum Preset { Preset_None, Preset_Still, Preset_TrueFreeAim, Preset_Dream };
int g_preset = Preset_None;

// Still: camera still while zoomed (mouse turns the camera, the weapon sways, recoil lifts the camera).
// At the hip the weapon is still as well (camera share 1, nothing kept on the weapon).
const PresetValues kStill = { -1.0f, -1.0f, 1.0f, -1.0f,  8.0f, 6.0f, 1.0f, -1.0f,
                              0.0f, 0.0f, 1.0f, 0.0f,  -1,  -1.0f };
// True free aim: Red Orchestra 2 as close as the view split gets. RO2 sway and recoil on the weapon
// are not researched, so nothing is kept on the weapon.
const PresetValues kTrueFreeAim = { 11.0f, 8.2f, 0.741f, 0.2f,  4.6f, 3.2f, 0.714f, 0.2f,
                                    0.0f, 0.0f, 0.0f, 0.0f,  0,  -1.0f };
// Dream: the camera takes all of the mouse (hip and zoomed), sway stays on the weapon hip and zoomed, recoil
// lifts the camera and the view does not counter it. The hip box stays the weapon's (-1). The zoomed box is 8 x 6
// degrees at the hip view (as in still): the code default 4.6 x 3.2 is smaller than the sway the deviation can
// give (a moving machine gun reaches 9 degrees), and what a box cuts off moves the camera. The dream deviation
// preset caps the sway at 2.5 degrees, the zoomed box height at 2x zoom (6 degrees at the hip view shrinks to
// 2.5). Table: META/notes/weaponhandling/dream-weapon-spec.md section 7 and docs/weapon-handling.md.
const PresetValues kDream = { -1.0f, -1.0f, 1.0f, -1.0f,  8.0f, 6.0f, 1.0f, -1.0f,
                              1.0f, 0.0f, 1.0f, 0.0f,  -1,  0.0f };

unsigned writtenLines(const world::FreeAimCompTemplate& comp)
{
    static const world::FreeAimCompTemplate fresh;      // the code defaults
    unsigned bits = 0u;
    if (comp.yawLimit != fresh.yawLimit) bits |= Written_Yaw;
    if (comp.pitchLimit != fresh.pitchLimit) bits |= Written_Pitch;
    if (comp.cameraShare != fresh.cameraShare) bits |= Written_Share;
    if (comp.zoomTime != fresh.zoomTime) bits |= Written_ZoomTime;
    if (comp.adsYawLimit != fresh.adsYawLimit) bits |= Written_AdsYaw;
    if (comp.adsPitchLimit != fresh.adsPitchLimit) bits |= Written_AdsPitch;
    if (comp.adsCameraShare != fresh.adsCameraShare) bits |= Written_AdsShare;
    if (comp.adsZoomTime != fresh.adsZoomTime) bits |= Written_AdsZoomTime;
    if (comp.swayOnWeapon != fresh.swayOnWeapon) bits |= Written_Sway;
    if (comp.recoilOnWeapon != fresh.recoilOnWeapon) bits |= Written_Recoil;
    if (comp.adsSwayOnWeapon != fresh.adsSwayOnWeapon) bits |= Written_AdsSway;
    if (comp.adsRecoilOnWeapon != fresh.adsRecoilOnWeapon) bits |= Written_AdsRecoil;
    if (comp.hitIndicator != fresh.hitIndicator) bits |= Written_Hit;
    if (comp.recoilCounter != fresh.recoilCounter) bits |= Written_RecoilCounter;
    return bits;
}

void presetValue(float& target, float value, float largest, unsigned bit, unsigned written)
{
    if (value >= 0.0f && (written & bit) == 0u)
        target = atMost(value, largest);
}

void applyPreset(Limits& limits)
{
    const PresetValues* const p = g_preset == Preset_Still ? &kStill
        : (g_preset == Preset_TrueFreeAim ? &kTrueFreeAim : (g_preset == Preset_Dream ? &kDream : 0));
    if (!p)
        return;
    const unsigned w = limits.written;
    presetValue(limits.yawLimit, p->yaw, kMaxLimitDegrees, Written_Yaw, w);
    presetValue(limits.pitchLimit, p->pitch, kMaxLimitDegrees, Written_Pitch, w);
    presetValue(limits.cameraShare, p->share, 1.0f, Written_Share, w);
    presetValue(limits.zoomTime, p->zoomTime, kMaxZoomTime, Written_ZoomTime, w);
    presetValue(limits.adsYawLimit, p->adsYaw, kMaxLimitDegrees, Written_AdsYaw, w);
    presetValue(limits.adsPitchLimit, p->adsPitch, kMaxLimitDegrees, Written_AdsPitch, w);
    presetValue(limits.adsCameraShare, p->adsShare, 1.0f, Written_AdsShare, w);
    presetValue(limits.adsZoomTime, p->adsZoomTime, kMaxZoomTime, Written_AdsZoomTime, w);
    presetValue(limits.swayOnWeapon, p->sway, 1.0f, Written_Sway, w);
    presetValue(limits.recoilOnWeapon, p->recoil, 1.0f, Written_Recoil, w);
    presetValue(limits.adsSwayOnWeapon, p->adsSway, 1.0f, Written_AdsSway, w);
    presetValue(limits.adsRecoilOnWeapon, p->adsRecoil, 1.0f, Written_AdsRecoil, w);
    if (p->hit >= 0 && (w & Written_Hit) == 0u)
        limits.hitIndicator = p->hit;
    presetValue(limits.recoilCounter, p->recoilCounter, 1.0f, Written_RecoilCounter, w);
}

// The values of the weapon template's FreeAimComp. weapon may be null.
Limits limitsFor(const world::IObject* weapon)
{
    Limits limits = { world::FreeAimShape_Box, 0.0f, 0.0f, kBareZoomTime, 0.0f, kBareSprintTime,
                      0, 0.0f, 0.0f, 0.0f, -1.0f, 1, 0, 1, 1, 1,
                      0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0.0f, 0u };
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
    limits.ads = comp->ads;
    limits.adsYawLimit = atMost(comp->adsYawLimit, kMaxLimitDegrees);
    limits.adsPitchLimit = atMost(comp->adsPitchLimit, kMaxLimitDegrees);
    limits.adsCameraShare = atMost(comp->adsCameraShare, 1.0f);
    limits.adsZoomTime = comp->adsZoomTime < 0.0f ? -1.0f : atMost(comp->adsZoomTime, kMaxZoomTime);
    limits.sprintCenter = comp->sprintCenter;
    limits.crosshair = comp->crosshair;
    limits.rose = comp->rose;
    limits.hitIndicator = comp->hitIndicator;
    limits.hideSights = comp->hideSights;
    limits.swayOnWeapon = atMost(comp->swayOnWeapon, 1.0f);
    limits.recoilOnWeapon = atMost(comp->recoilOnWeapon, 1.0f);
    limits.adsSwayOnWeapon = atMost(comp->adsSwayOnWeapon, 1.0f);
    limits.adsRecoilOnWeapon = atMost(comp->adsRecoilOnWeapon, 1.0f);
    limits.recoilCounter = atMost(comp->recoilCounter, 1.0f);
    limits.bipod = comp->bipod;
    limits.adsRecoilLimit = atMost(comp->adsRecoilLimit, kMaxLimitDegrees);
    limits.written = writtenLines(*comp);
    return limits;
}

// Replaces the weapon's values with the console's, where one is set. A weapon without free aim
// stays without it.
void applyTuning(Limits& limits)
{
    if (!(limits.yawLimit > 0.0f) && !(limits.pitchLimit > 0.0f))
        return;
    applyPreset(limits);
    const Tuning& t = tuning();
    if (t.Shape >= 0)
        limits.shape = t.Shape == 1 ? world::FreeAimShape_Ellipse : world::FreeAimShape_Box;
    if (t.YawLimit >= 0.0f)
        limits.yawLimit = atMost(t.YawLimit, kMaxLimitDegrees);
    if (t.PitchLimit >= 0.0f)
        limits.pitchLimit = atMost(t.PitchLimit, kMaxLimitDegrees);
    if (t.CameraShare >= 0.0f)
        limits.cameraShare = atMost(t.CameraShare, 1.0f);
    if (t.ZoomTime >= 0.0f)
        limits.zoomTime = atMost(t.ZoomTime, kMaxZoomTime);
    if (t.SprintTime >= 0.0f)
        limits.sprintTime = atMost(t.SprintTime, kMaxZoomTime);
    if (t.AdsYaw >= 0.0f)
        limits.adsYawLimit = atMost(t.AdsYaw, kMaxLimitDegrees);
    if (t.AdsPitch >= 0.0f)
        limits.adsPitchLimit = atMost(t.AdsPitch, kMaxLimitDegrees);
    if (t.AdsShare >= 0.0f)
        limits.adsCameraShare = atMost(t.AdsShare, 1.0f);
    if (t.AdsZoomTime >= 0.0f)
        limits.adsZoomTime = atMost(t.AdsZoomTime, kMaxZoomTime);
    if (t.SprintCenter >= 0)
        limits.sprintCenter = t.SprintCenter;
    if (t.SwayOnWeapon >= 0.0f)
        limits.swayOnWeapon = atMost(t.SwayOnWeapon, 1.0f);
    if (t.RecoilOnWeapon >= 0.0f)
        limits.recoilOnWeapon = atMost(t.RecoilOnWeapon, 1.0f);
    if (t.AdsSwayOnWeapon >= 0.0f)
        limits.adsSwayOnWeapon = atMost(t.AdsSwayOnWeapon, 1.0f);
    if (t.AdsRecoilOnWeapon >= 0.0f)
        limits.adsRecoilOnWeapon = atMost(t.AdsRecoilOnWeapon, 1.0f);
    if (t.RecoilCounter >= 0.0f)
        limits.recoilCounter = atMost(t.RecoilCounter, 1.0f);
    if (t.Bipod >= 0)
        limits.bipod = t.Bipod;
    if (t.AdsRecoilLimit >= 0.0f)
        limits.adsRecoilLimit = atMost(t.AdsRecoilLimit, kMaxLimitDegrees);
}

// A box side given at the hip field of view, as the angle that covers the same part of the screen
// when the view is scale times as wide.
float scaledLimit(float degrees, float scale)
{
    return std::atan(std::tan(atMost(degrees, kMaxLimitDegrees) * kDegToRad) * scale) / kDegToRad;
}

// The tangent of the half view now, relative to the hip view: 1 at the hip, smaller zoomed.
float viewScale(world::IPlayer& player)
{
    world::ICameraObject* const camera = player.getCamera();
    if (!camera)
        return 1.0f;
    const float hip = std::tan(camera->getActiveFOV() * 0.5f);
    // While a PiP scope lens shows, the world around it keeps the wide view.
    const float now = std::tan(pipScopeShownFov(player.getFov()) * 0.5f);
    return hip > 0.0f ? atMost(now / hip, 1.0f) : 1.0f;
}

bool sameOutline(const Limits& a, const Limits& b)
{
    return a.shape == b.shape && a.yawLimit == b.yawLimit && a.pitchLimit == b.pitchLimit
        && a.recoilLimit == b.recoilLimit;
}

// How far one side of an axis reaches: the box, and past it by what recoil has pushed the weapon
// that way, up to the recoil limit. All in radians.
float reach(float box, float limit, float recoiled)
{
    if (!(limit > box) || !(recoiled > 0.0f))
        return box;
    return box + recoiled < limit ? box + recoiled : limit;
}

// The nearest offset inside the weapon's shape. An ellipse pulls a point outside it toward the
// middle, so an aim pushed along the edge slides around it.
Angles keepInside(const Limits& comp, Angles offset, Angles recoiled)
{
    const float limit = comp.recoilLimit * kDegToRad;
    const float yaw = reach(comp.yawLimit * kDegToRad, limit,
                            offset.yaw < 0.0f ? -recoiled.yaw : recoiled.yaw);
    const float pitch = reach(comp.pitchLimit * kDegToRad, limit,
                              offset.pitch < 0.0f ? -recoiled.pitch : recoiled.pitch);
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
// Adds one axis of this frame's aim movement to the weapon's offset. turn is the whole movement, sway
// and recoil the parts of it that did not come from the mouse; all in radians, offset sense. recoiled
// is how far recoil has pushed the weapon: a mouse movement back against it moves the weapon only, to
// the part counter says, so pulling down does not drag the view down as well.
void splitAxis(float turn, float sway, float recoil, float share, float swayKept, float recoilKept,
               float counter, float& held, float& recoiled)
{
    const float onScreen = 1.0f - share;
    const float mouse = turn - sway - recoil;
    held += onScreen * turn + share * (swayKept * sway + recoilKept * recoil);

    const float back = onScreen + counter * share;
    if (counter > 0.0f && back > 0.0f && mouse * recoiled < 0.0f)
    {
        const float most = std::fabs(recoiled) / back;
        const float used = std::fabs(mouse) < most ? mouse : (mouse < 0.0f ? -most : most);
        held += counter * share * used;
        recoiled += back * used;
    }
    recoiled += (onScreen + share * recoilKept) * recoil;

    // Never more than the weapon is off in that direction.
    const float off = held > 0.0f ? held : 0.0f;
    const float under = held < 0.0f ? held : 0.0f;
    recoiled = recoiled > off ? off : (recoiled < under ? under : recoiled);
}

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

// [CHOSEN, not recovered] The wire guided launchers draw their zoomed sight as a HUD overlay fixed
// in the screen middle, so they keep a centred aim while zoomed.
bool hasFixedZoomOverlay(const world::IObject* weapon)
{
    if (!weapon || !weapon->getTemplate())
        return false;
    std::string name(weapon->getTemplate()->getName());
    for (char& c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name.find("eryx") != std::string::npos || name.find("predator") != std::string::npos;
}

// The vertical field of view in radians the weapon's zoom step asks for; 0 without one.
float zoomFactor(world::IObject* weapon, int zoom)
{
    world::IWeaponObject* const face = weapon && zoom > 0
        ? static_cast<world::IWeaponObject*>(weapon->queryInterface(world::IID_IWeaponObject))
        : 0;
    return face ? face->getZoomFactor(static_cast<unsigned int>(zoom)) : 0.0f;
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

Tuning noTuning();

void setEnabled(int enabled)       { g_enabled = enabled ? 1 : 0; }

const char* presetName()
{
    return g_preset == Preset_Still ? "still"
        : (g_preset == Preset_TrueFreeAim ? "truefreeaim" : (g_preset == Preset_Dream ? "dream" : "default"));
}

bool setPreset(const std::string& name)
{
    int wanted = Preset_None;
    if (name == "still")
        wanted = Preset_Still;
    else if (name == "truefreeaim" || name == "ro2")
        wanted = Preset_TrueFreeAim;
    else if (name == "dream")
        wanted = Preset_Dream;
    else if (name != "default")
        return false;
    // A preset first puts every single value back to "the weapon's value".
    const float adsMinFov = tuning().AdsMinFov;
    tuning() = noTuning();
    tuning().AdsMinFov = adsMinFov;
    g_crosshair = -1;
    g_preset = wanted;
    g_enabled = wanted != Preset_None ? 1 : 0;
    return true;
}

int  getEnabled()                  { return g_enabled; }
void setCrosshair(int enabled)     { g_crosshair = enabled < 0 ? -1 : (enabled ? 1 : 0); }
int  getCrosshair()                { return g_crosshair; }
bool isActive()                    { return state().active; }
bool isAiming()                    { return state().mode == Mode_Ads; }

Tuning noTuning()
{
    const Tuning values = { 1, -1.0f, -1.0f, -1.0f, 0.5f, -1.0f,        // zoomed free aim
                             -1.0f, -1.0f, -1.0f, -1, -1.0f, -1.0f,      // hip values
                             -1, -1, -1, -1,                             // feature switches
                             -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1,      // sway, recoil, bipod
                             -1.0f };                                    // recoil limit
    return values;
}

Tuning& tuning()
{
    static Tuning values = noTuning();
    return values;
}

// The console's choice, or the weapon's below 0.
bool choice(int console, int weapon)
{
    return (console >= 0 ? console : weapon) != 0;
}

bool crosshairFollows()            { return choice(g_crosshair, state().crosshair); }
bool roseFollows()                 { return choice(tuning().Rose, state().rose); }
bool hitFollows()                  { return choice(tuning().HitIndicator, state().hitIndicator); }
bool hidesSights()                 { return choice(tuning().HideSights, state().hideSights); }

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
    s.recoil.yaw = 0.0f;
    s.recoil.pitch = 0.0f;
    stopGlide(s.glide);
    s.hasLast = false;
    s.active = false;
    s.mode = Mode_Centred;
    s.screenX = 0.0f;
    s.screenY = 0.0f;
    publish(0.0f, 0.0f);
}

void apply(world::IPlayer& player, dx9rend::IRenderer& renderer, Mat4& camera, float dt)
{
    State& s = state();
    // Taken every frame, so nothing piles up while free aim is off.
    const freeaim_sources::Turn turned = freeaim_sources::take();
    if (const char* const reason = blockedBy(player))
    {
        tempfreeaim::off(reason);                                        // [TEMP] free aim log
        reset();
        return;
    }

    world::IObject* const weapon = activeWeapon(player);
    const int zoom = weaponZoom(weapon);
    const bool sprinting = isSprinting(player);
    Limits limits = limitsFor(weapon);
    applyTuning(limits);
    // [CHOSEN, not recovered] A sprint, like a zoom, brings the view to the aim, and the aim stays
    // in the middle until the sprint ends.
    const bool centredBySprint = sprinting && limits.sprintCenter != 0;
    // [CHOSEN, not recovered] Free aim while zoomed, for weapons that have it at the hip. A scope
    // (a narrow zoom step) keeps the aim centred.
    const float factor = zoomFactor(weapon, zoom);
    const bool byZoomStep = factor >= tuning().AdsMinFov && !hasFixedZoomOverlay(weapon);
    const bool ads = tuning().Ads != 0 && !centredBySprint && factor > 0.0f
        && limits.ads != 0 && (limits.ads > 0 || byZoomStep)
        && (limits.yawLimit > 0.0f || limits.pitchLimit > 0.0f);
    // [CHOSEN, not recovered] A deployed weapon rests on its bipod: the first-person view turns round
    // the eye, not the bipod foot, so free aim is off unless freeAim.bipod says otherwise.
#if defined(BF2_FREEAIM_HAS_BIPOD)
    const bool centredByBipod = limits.bipod == 0 && world::findDeployedBipodComp(weapon) != 0;
#else
    const bool centredByBipod = false;
#endif
    const Mode mode = centredBySprint || centredByBipod ? Mode_Centred
        : (zoom == 0 ? Mode_Hip : (ads ? Mode_Ads : Mode_Centred));
    const float scale = ads ? viewScale(player) : 1.0f;
    const Limits hipLimits = limits;
    if (ads)
    {
        limits.yawLimit = scaledLimit(limits.adsYawLimit, scale);
        limits.pitchLimit = scaledLimit(limits.adsPitchLimit, scale);
        limits.cameraShare = limits.adsCameraShare;
        // [CHOSEN, not recovered] Recoil kept on the weapon may climb past the box.
        limits.recoilLimit = limits.adsRecoilOnWeapon > 0.0f
            ? scaledLimit(limits.adsRecoilLimit, scale) : 0.0f;
    }
    const bool held = mode != Mode_Centred;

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
        else if (held)
        {
            // The view takes its share of the aim movement, the aim moves on the screen by the
            // rest. What the outline cuts off below goes to the view as well.
            // Sway and recoil are part of that movement; what is kept on the weapon of them moves
            // on the screen in full. Soldier pitch is positive downwards, the offset upwards.
            const float share = limits.cameraShare;
            const float swayKept = mode == Mode_Ads ? limits.adsSwayOnWeapon : limits.swayOnWeapon;
            const float recoilKept = mode == Mode_Ads ? limits.adsRecoilOnWeapon : limits.recoilOnWeapon;
            const float counter = recoilKept > 0.0f ? limits.recoilCounter : 0.0f;
            splitAxis(std::atan2(x, z), turned.swayYaw * kDegToRad, turned.recoilYaw * kDegToRad,
                      share, swayKept, recoilKept, counter, s.held.yaw, s.recoil.yaw);
            splitAxis(std::atan2(y, std::sqrt(x * x + z * z)), -turned.swayPitch * kDegToRad,
                      -turned.recoilPitch * kDegToRad, share, swayKept, recoilKept, counter,
                      s.held.pitch, s.recoil.pitch);
            tempfreeaim::sources(std::atan2(x, z) / kDegToRad,           // [TEMP] free aim log
                                 std::atan2(y, std::sqrt(x * x + z * z)) / kDegToRad,
                                 turned.swayYaw, -turned.swayPitch, turned.recoilYaw,
                                 -turned.recoilPitch, s.held.yaw / kDegToRad, s.held.pitch / kDegToRad,
                                 s.recoil.yaw / kDegToRad, s.recoil.pitch / kDegToRad);
        }
    }
    if (!held || (s.hasLast && s.mode != mode))
    {
        // Zooming in or out, or sprinting: the view glides to the weapon, and a new box starts from
        // the middle.
        const Angles none = { 0.0f, 0.0f };
        s.recoil = none;
        const float zoomSeconds = (mode == Mode_Ads || s.mode == Mode_Ads) && limits.adsZoomTime >= 0.0f
            ? limits.adsZoomTime : limits.zoomTime;
        releaseOffset(s, none, sprinting ? limits.sprintTime : zoomSeconds);
    }
    else if (s.hasLast && !sameOutline(limits, s.limits))
    {
        // Another weapon or a changed setting: an aim now outside the shape glides back into it.
        releaseOffset(s, keepInside(limits, s.held, s.recoil), limits.zoomTime);
    }
    else
    {
        s.held = keepInside(limits, s.held, s.recoil);
        if (mode == Mode_Ads)                                            // [TEMP] free aim log
            tempfreeaim::recoilLimit(limits.recoilLimit, limits.yawLimit, limits.pitchLimit,
                                     s.held.yaw / kDegToRad, s.held.pitch / kDegToRad,
                                     s.recoil.yaw / kDegToRad, s.recoil.pitch / kDegToRad);
    }

    for (int i = 0; i < 3; ++i)
    {
        s.right[i] = camera.m[i];
        s.up[i] = camera.m[4 + i];
        s.forward[i] = camera.m[8 + i];
    }
    s.limits = limits;
    s.hasLast = true;
    s.mode = mode;
    s.crosshair = limits.crosshair;
    s.rose = limits.rose;
    s.hitIndicator = limits.hitIndicator;
    s.hideSights = limits.hideSights;
    s.active = mode == Mode_Hip
        && (limits.yawLimit > 0.0f || limits.pitchLimit > 0.0f || s.glide.length > 0.0f);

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
                         shapeName(hipLimits.shape), hipLimits.yawLimit, hipLimits.pitchLimit,
                         hipLimits.zoomTime, hipLimits.cameraShare, hipLimits.sprintTime);
    tempfreeaim::ads(ads, zoom, factor, player.getFov(), scale,          // [TEMP] free aim log
                     limits.yawLimit, limits.pitchLimit, limits.cameraShare, yaw, pitch);
    {                                                                    // [TEMP] free aim log
        const Tuning& t = tuning();
        char line[480];
        std::snprintf(line, sizeof(line),
                      "ads=%d adsBox=%.2f,%.2f adsShare=%.3f adsMinFov=%.3f adsZoomTime=%.3f limit=%.2f,%.2f "
                      "share=%.3f shape=%d zoomTime=%.3f sprintTime=%.3f sprintCenter=%d rose=%d "
                      "hit=%d hideSights=%d swayOnWeapon=%.2f,%.2f recoilOnWeapon=%.2f,%.2f "
                      "recoilCounter=%.2f bipod=%d adsRecoilLimit=%.2f preset=%s",
                      t.Ads, t.AdsYaw, t.AdsPitch, t.AdsShare, t.AdsMinFov, t.AdsZoomTime, t.YawLimit, t.PitchLimit,
                      t.CameraShare, t.Shape, t.ZoomTime, t.SprintTime, t.SprintCenter, t.Rose,
                      t.HitIndicator, t.HideSights, t.SwayOnWeapon, t.AdsSwayOnWeapon,
                      t.RecoilOnWeapon, t.AdsRecoilOnWeapon, t.RecoilCounter, t.Bipod,
                      t.AdsRecoilLimit, presetName());
        tempfreeaim::settings(line);
        tempfreeaim::bipod(centredByBipod);
    }
    tempfreeaim::frame(renderer, camera, zoom, dt, yaw, pitch,           // [TEMP] free aim log
                       gliding.yaw, gliding.pitch, sprinting, s.screenX, s.screenY);
    renddx9abi::freeaim::turnCamera(camera.m, -tanX, -tanY);
    publish(tanX, tanY);
}

} // namespace freeaim
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
