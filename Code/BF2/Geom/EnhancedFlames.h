// [CHOSEN, not recovered] Own feature, no part of the original game: the flames of a map light what is round them (openbf2.gfx.enhanced.flameLight, "2026 realistic", needs manyLights 1).
//
// The light is made from the pictures of the flame that live at that moment: their number, size, transparency, brightness, place and frame of the animation. Its colour is that of a real flame (1880 K). So it grows, sinks and moves with the flame on the
// screen. Any looping particle system with a flame texture counts, whatever it belongs to: a fire of the map, a burning car, a wreck.
// Strength: a white pixel of a flame is as bright as a white wall in the sun, as on the screen, and a flame of A square metres lights like a glowing surface of that size. A real sooty flame is two to five times
// weaker. The flame of a burning car in the game is forty times smaller than that of a fire, so small ones get up to five times more [CHOSEN], or nobody would see that they light anything.
#pragma once
#include <vector>

namespace dice { namespace hfe { namespace geom {

struct FlashItem;

bool enhancedFlamesWanted();

/// What is known of a flame texture. Light = mean over the picture of colour * alpha, on a linear scale; frames = the same for each frame of the animation, as a part of the mean.
struct FlameTexture { const char* name; float light[3]; float cover; int frames; float frame[16]; };
/// 0 when the texture (file name with or without folder and ending, any case) shows no flame.
const FlameTexture* enhancedFlameTexture(const char* name);
/// False for a particle system that burns without end but is no fire: the exhaust of a jet, a missile, a decoy flare, a warning lamp that blinks.
bool enhancedFlameName(const char* name);

/// The living pictures of one particle system. Sums over the pictures, weighted with area: amount = light * square metres, area = covered square metres, place and spread = sums of area * place, area * place^2.
struct FlameSum
{
    const void* bundle = 0;         // systems with the same one are one fire. Only compared, never read
    bool awake = false;             // false: nobody has looked at it for a while, so the game makes no new pictures. Then the numbers are estimated from its template
    float amount[3] = {};
    double area = 0.0, place[3] = {}, spread = 0.0, square[6] = {};       // square = sums of x x, y y, z z, x y, x z, y z of the places: the shape; the size is a small difference between large squares of places on the map. With float it was wrong by a quarter 1000 m from the middle
};
/// From the update of the particles (it may run beside the game thread): all flames of this moment. seconds = time since the last call, 0 while the game is paused.
void enhancedFlamesUpdate(const std::vector<FlameSum>& flames, float seconds);
void enhancedFlamesClear();

/// Adds the lights of this frame.
void enhancedFlamesCollect(std::vector<FlashItem>& out);

} } }
