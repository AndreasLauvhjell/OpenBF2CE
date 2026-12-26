// [CHOSEN, not recovered] Own feature, no part of the original game: shots, explosions and rocket launches light what is round them as strongly, as long and in the colour that real ones do
// (openbf2.gfx.enhanced.realFlash, "2026 realistic", needs manyLights 1). It changes the lights of effectLights, weaponLights and tracerLights, and adds none.
//
// Each source is a glowing surface: light = colour * S / (d^2 + S), S = square metres / pi. Temperature, size and time come from measurements where there are any (docs/bf2ce/dx12-enhanced.md).
// Small sources get 8 times the real light, as the lamps and flames of the map do, or nobody would see by day that they light anything. A large bomb needs no help.
// A shot is over in 2 ms, less than one picture. So a picture gets the mean light of the time that it stands for: the strength on the screen does not change with the frame rate.
#pragma once
#include <vector>

namespace dice { namespace hfe { namespace geom {

struct FlashItem;

bool enhancedRealFlashWanted();

/// Colour of the light of glowing soot at this temperature, with brightness 1 (0.2126, 0.7152, 0.0722).
void enhancedFireHue(float kelvin, float (&out)[3]);

/// Once per picture, before the lights are collected. now = seconds of any steady clock, the same as for the start of a flash.
void enhancedRealFlashFrame(double now);

/// Adds the light of an effect (name of the bundle in small letters) that began at `start`. False when there is none for this name: the caller then uses its own.
/// Two lights at most: the flash and the ball of an explosion. uneven = strength of this one shot against the usual, near 1.
bool enhancedRealFlashAdd(const char* effect, const float* place, double start, float uneven, std::vector<FlashItem>& out);

/// Seconds after which an effect gives no light any more, 0 = not known.
float enhancedRealFlashSeconds(const char* effect);

/// Kilograms of explosive that make the shock wave of this effect, 0 = none. Burning fuel makes nearly none.
float enhancedRealFlashCharge(const char* effect);

/// Adds the light of a tracer. colour = its hue.
void enhancedRealFlashTracer(const float* colour, const float* place, bool large, std::vector<FlashItem>& out);

/// The burning motor of a rocket or missile in flight, or a decoy flare. -1 = this particle system is none (name of its template in any case).
int enhancedRealFlashMotor(const char* system);
struct RealMotor { const void* key; int kind; float place[3]; };
/// From the update of the particles (it may run beside the game thread): all of them that burn at this moment.
void enhancedRealFlashMotors(const std::vector<RealMotor>& motors);
/// Adds their light. Once per picture.
void enhancedRealFlashMotorsCollect(std::vector<FlashItem>& out);

} } }
