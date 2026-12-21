// [CHOSEN, not recovered] Timed first-person pose camera. Personal mod feature, not Battlefield 2 1.50.
//
// Retail moves the soldier's eye a fixed fraction of the remaining way on every call of
// Soldier::updateCameraTransformation (camera-movement-speed-on-*). It is called once per tick and once
// per rendered frame, so going prone takes about 0.1 to 0.3 s and depends on the frame rate, while the
// third-person animation takes 0.71 s. With the switch on, a pose change moves the eye along a smooth
// curve over a fixed time instead. Going prone follows the height of the animated head (proneHeadCurve,
// about 0.3 to 0.6 s by movement), and getting up does the same (proneGetUpHeadCurve, 0.67 s). With the
// curves off it takes proneTransitionSeconds.
// Aiming angles, recoil and sway are not touched. Nothing is sent.
//
// Switches (Game/Main/OpenBF2PoseCameraConsole.cpp):
//   client            openbf2.camera.poseTransitionTime, .proneTransitionSeconds, .crouchTransitionSeconds
//   dedicated server  the same under openbf2.sv.camera.*; the server moves its own eye with this code,
//                     so equal values keep the view and the server's eye together.

#ifndef GAME_OBJECTS_GAME_POSECAMERATRANSITION_H
#define GAME_OBJECTS_GAME_POSECAMERATRANSITION_H

#include <chrono>

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace posecamera {

struct Settings
{
    bool  enabled;
    float proneSeconds;     // to or from prone
    float crouchSeconds;    // between stand and crouch
    bool  blockDiveFire;    // no firing while going prone (a gameplay rule against dive spamming)
    bool  headCurve;        // going prone follows the head height of the third-person animation
    bool  getUpCurve;       // with headCurve: getting up from prone follows it too
};

inline Settings& settings()
{
    static Settings value = { true, 0.47f, 0.3f, true, true, true };
    return value;
}

inline bool  enabled()       { return settings().enabled; }
inline float proneSeconds()  { return settings().proneSeconds; }
inline float crouchSeconds() { return settings().crouchSeconds; }
inline bool  blockDiveFire() { return settings().blockDiveFire; }
inline bool  headCurve()     { return settings().headCurve; }
inline bool  getUpCurve()    { return settings().getUpCurve; }

inline float limitSeconds(float seconds)
{
    return seconds > 3.0f ? 3.0f : (seconds > 0.0f ? seconds : 0.0f);
}

inline void setEnabled(bool on)             { settings().enabled = on; }
inline void setBlockDiveFire(bool on)       { settings().blockDiveFire = on; }
inline void setHeadCurve(bool on)           { settings().headCurve = on; }
inline void setGetUpCurve(bool on)          { settings().getUpCurve = on; }
inline void setProneSeconds(float seconds)  { settings().proneSeconds = limitSeconds(seconds); }
inline void setCrouchSeconds(float seconds) { settings().crouchSeconds = limitSeconds(seconds); }

// Part of the drop the head has made, one value per animation frame (24 per second), up to the frame
// where it is down. Measured from the M16 third-person clips on 3p_setup.ske. The clips run on for up to a
// second after that, with the body already low.
struct HeadClip
{
    const float* part;
    int          count;
};

inline HeadClip headClip(float moveSpeed, float moveX, float moveZ)
{
    static const float kStand[]    = { 0.00f, 0.13f, 0.35f, 0.60f, 0.79f, 0.89f, 0.94f, 0.97f, 1.0f };
    static const float kForward[]  = { 0.00f, 0.00f, 0.01f, 0.04f, 0.04f, 0.04f, 0.04f, 0.13f, 0.34f, 0.55f,
                                       0.75f, 0.94f, 1.0f };
    static const float kBackward[] = { 0.00f, 0.02f, 0.09f, 0.18f, 0.22f, 0.22f, 0.22f, 0.22f, 0.22f, 0.27f,
                                       0.39f, 0.53f, 0.70f, 0.87f, 1.0f };
    static const float kLeft[]     = { 0.00f, 0.09f, 0.23f, 0.34f, 0.44f, 0.53f, 0.62f, 0.65f, 0.67f, 0.78f,
                                       0.97f, 1.0f };
    static const float kRight[]    = { 0.00f, 0.04f, 0.12f, 0.24f, 0.35f, 0.44f, 0.52f, 0.58f, 0.67f, 0.80f,
                                       1.0f };
    // The animation system takes a moving clip above 2 m/s. Crouch walking is 2 m/s, so the client and
    // the server would pick different clips on rounding noise: keep a small margin.
    HeadClip clip = { kStand, 9 };
    if (moveSpeed > 2.05f)
    {
        if (moveZ < -0.5f)
            clip = { kBackward, 15 };
        else if (moveX > 0.5f)
            clip = { kRight, 11 };
        else if (moveX < -0.5f)
            clip = { kLeft, 12 };
        else
            clip = { kForward, 13 };
    }
    return clip;
}

// Getting up plays the standing clip backwards (proneToStill): the head stays low for about 0.4 s and then
// rises. Part of the rise, one value per frame.
inline HeadClip getUpClip()
{
    static const float kGetUp[] = { 0.00f, 0.00f, 0.00f, 0.00f, 0.03f, 0.04f, 0.04f, 0.04f, 0.04f, 0.04f,
                                    0.06f, 0.11f, 0.21f, 0.40f, 0.64f, 0.86f, 1.0f };
    const HeadClip clip = { kGetUp, 17 };
    return clip;
}

inline bool getUpFollowsHead() { return headCurve() && getUpCurve(); }

inline float getUpSeconds()
{
    return getUpFollowsHead() ? static_cast<float>(getUpClip().count - 1) / 24.0f : proneSeconds();
}

// No firing while getting up: at least until the view is up. `retail` is fire-delay-from-prone (0.6 s).
inline float getUpFireDelay(float retail)
{
    if (!enabled() || !getUpFollowsHead() || !(getUpSeconds() > retail))
        return retail;
    return getUpSeconds();
}

// Seconds going prone takes: the head's way down in the animation picked by the movement, or
// proneSeconds with the head curve off.
inline float proneDownSeconds(float moveSpeed, float moveX, float moveZ)
{
    if (headCurve())
        return static_cast<float>(headClip(moveSpeed, moveX, moveZ).count - 1) / 24.0f;
    return proneSeconds();
}

// One pose change: where the eye started, when, and how long it takes. A duration of zero means the
// change is complete (or there was none).
struct Record
{
    int    pose;
    Vec3   from;
    double start;
    float  duration;
    HeadClip head;          // count 0: the plain smooth curve
};

// Per soldier. `previous` is kept for prediction replay, which sets the old pose and then the new one
// again within one frame; that must continue the running curve, not restart it.
struct State
{
    Record current;
    Record previous;
    double switchedAt;
    bool   hasCurrent;
    bool   hasPrevious;
    float  moveSpeed;       // the animation system's movement inputs of the last update
    float  moveX;
    float  moveZ;
    int    tempCalls;       // [TEMP] calls during the running change
    bool   tempRunning;     // [TEMP] a start line was written and no end line yet
    double tempStartedAt;   // [TEMP] start of the change that line named
    double tempDiveAt;      // [TEMP] last "dive block" line
    int    tempSettings;    // [TEMP] switch values of the last "settings" line

    State() : switchedAt(0.0), hasCurrent(false), hasPrevious(false), moveSpeed(0.0f), moveX(0.0f), moveZ(0.0f), tempCalls(0), tempRunning(false), tempStartedAt(0.0), tempDiveAt(0.0), tempSettings(-1) {}
    void reset() { hasCurrent = false; hasPrevious = false; }
};

inline double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Returns true and fills `eye` while a timed change is running. False: the caller uses the retail ease.
// `here` is the camera's position now and `target` the eye position of `pose` (0 stand, 1 crouch,
// 2 prone). Time comes from a monotonic clock, so extra calls do not move the eye faster.
inline bool update(State& state, int pose, const Vec3& here, const Vec3& target, double time, Vec3& eye)
{
    const double kReplayWindow = 0.02;

    if (!state.hasCurrent)
    {
        state.current.pose = pose;
        state.current.from = here;
        state.current.start = time;
        state.current.duration = 0.0f;
        state.current.head.part = 0;
        state.current.head.count = 0;
        state.hasCurrent = true;
        return false;
    }

    if (pose != state.current.pose)
    {
        if (state.hasPrevious && pose == state.previous.pose && time - state.switchedAt < kReplayWindow)
        {
            const Record other = state.current;
            state.current = state.previous;
            state.previous = other;
        }
        else
        {
            float seconds = crouchSeconds();
            if (pose == 2)
                seconds = proneDownSeconds(state.moveSpeed, state.moveX, state.moveZ);
            else if (state.current.pose == 2)
                seconds = getUpSeconds();       // getting up has one clip, the standing one
            state.previous = state.current;
            state.hasPrevious = true;
            state.current.pose = pose;
            state.current.from = here;
            state.current.start = time;
            state.current.duration = seconds;
            state.current.head.part = 0;
            state.current.head.count = 0;
            if (pose == 2 && headCurve())
                state.current.head = headClip(state.moveSpeed, state.moveX, state.moveZ);
            else if (state.previous.pose == 2 && getUpFollowsHead())
                state.current.head = getUpClip();
        }
        state.switchedAt = time;
    }

    if (!(state.current.duration > 0.0f))
        return false;

    float part = static_cast<float>(time - state.current.start) / state.current.duration;
    if (part >= 1.0f)
    {
        part = 1.0f;
        state.current.duration = 0.0f;
    }
    float curve = part * part * (3.0f - 2.0f * part);                // smooth start and stop
    if (state.current.head.count > 1)
    {
        const float frame = part * static_cast<float>(state.current.head.count - 1);
        int index = static_cast<int>(frame);
        if (index > state.current.head.count - 2)
            index = state.current.head.count - 2;
        const float* const table = state.current.head.part;
        curve = table[index] + (table[index + 1] - table[index]) * (frame - static_cast<float>(index));
    }
    eye.x = state.current.from.x + (target.x - state.current.from.x) * curve;
    eye.y = state.current.from.y + (target.y - state.current.from.y) * curve;
    eye.z = state.current.from.z + (target.z - state.current.from.z) * curve;
    return true;
}

} // namespace posecamera
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_POSECAMERATRANSITION_H
