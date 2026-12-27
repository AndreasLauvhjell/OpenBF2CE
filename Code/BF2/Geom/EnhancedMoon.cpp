// [CHOSEN, not recovered] See EnhancedMoon.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedMoon.h"
#include "EnhancedRealLight.h"                  // enhancedLevelName, enhancedLevelNumber
#include "MapText.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace dice { namespace hfe { namespace geom {

namespace {
struct Moon
{
    float lit;                                  // share of the disc, 0..1
    float clouds;                               // share of the light that they hold back, 0..1
    Vec3 colour;                                // brightness 1
    float strength;
};

// Read from the pictures of the sky, drawn without the bend of the dome (docs/bf2ce/dx12-enhanced.md, "Night levels"). In all three the moon stands within 2 degrees of the sun of the level.
struct Known { const char* level; Moon moon; };
const Known kKnown[] =
{
    { "devils_perch", { 0.41f, 0.28f, { 0.966f, 1.003f, 1.073f }, 1.0f } },       // large, behind thin clouds: the right side is lit, the rest shows weakly. 30 to 60 % lit is all possible
    { "leviathan",    { 0.67f, 0.27f, { 0.998f, 0.999f, 1.013f }, 1.0f } },       // between half and full
    { "night_flight", { 1.00f, 0.27f, { 0.986f, 1.000f, 1.047f }, 1.0f } },       // full
};
const Moon kOther = { 1.0f, 0.0f, { 1.0f, 1.0f, 1.0f }, 1.0f };

float brightness(const Vec3& c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

const float kFullMoon = 0.265f;                 // lux above the air: magnitude -12.74
const float kAir = 0.2f;                        // magnitudes that clean air takes from a light straight overhead
// A street under its lamps has about 10 lux (5 to 15 by EN 13201). In the light maps that is red 0.5, and red 1 is 4 times the colour of the lamps on a wall.
const float kStreet = 10.0f, kStreetLight = 0.5f * 4.0f;
const float kPicture = 1.0f / 2.2f;             // the light of the game is multiplied in the numbers of a picture, not of light

// Lux of the moon on a surface that looks at it
float lux(const Moon& moon, float height)
{
    // Half a moon gives a tenth of the light of a full one, for its hills throw shadows (C. W. Allen, Astrophysical Quantities: magnitudes against the angle between sun, moon and earth).
    const float angle = std::acos((std::min)((std::max)(2.0f * moon.lit - 1.0f, -1.0f), 1.0f)) * 57.29578f;
    const float dark = 0.026f * angle + 4e-9f * angle * angle * angle * angle + kAir / (std::max)(height, 0.05f);
    return kFullMoon * std::pow(10.0f, -0.4f * dark) * (1.0f - moon.clouds) * moon.strength;
}

bool number(const std::string& text, float low, float high, float& out)
{
    float v;
    char more;
    if (std::sscanf(text.c_str(), "%f%c", &v, &more) != 1 || !(v >= low && v <= high)) return false;
    out = v;
    return true;
}

struct Now
{
    bool looked = false;
    unsigned int level = 0;
    std::string name;
    Moon moon = kOther;
    bool said = false;
} g_now;                                        // draw thread only

void look()
{
    const unsigned int level = enhancedLevelNumber();
    if (g_now.looked && g_now.level == level) return;
    g_now.looked = true;
    g_now.level = level;
    g_now.said = false;
    g_now.name = enhancedLevelName();
    g_now.moon = kOther;
    for (const Known& known : kKnown) if (g_now.name == known.level) g_now.moon = known.moon;
    Moon& moon = g_now.moon;
    mapTextRead("objects/moon/" + g_now.name + ".moon.txt", "moon", [&moon](const std::string& word, const std::string& value)
    {
        float v = 0.0f;
        if (word == "lit" && number(value, 0.0f, 100.0f, v)) moon.lit = v * 0.01f;
        else if (word == "clouds" && number(value, 0.0f, 100.0f, v)) moon.clouds = v * 0.01f;
        else if (word == "strength" && number(value, 0.0f, 100.0f, v)) moon.strength = v;
        else if (word == "colour" || word == "color")
        {
            Vec3 c = { 0.0f, 0.0f, 0.0f };
            if (std::sscanf(value.c_str(), "%f/%f/%f", &c.x, &c.y, &c.z) != 3 || !(c.x >= 0.0f && c.y >= 0.0f && c.z >= 0.0f)) return false;
            const float all = brightness(c);
            if (!(all > 0.0f && all < 1e6f)) return false;
            moon.colour = Vec3{ c.x / all, c.y / all, c.z / all };
        }
        else return false;
        return true;
    });
}
} // namespace

Vec3 enhancedMoonLight(const Vec3& lamps, const Vec3& toGround)
{
    look();
    const Moon& moon = g_now.moon;
    const float real = lux(moon, -toGround.y), light = kStreetLight * std::pow(real / kStreet, kPicture) * brightness(lamps);
    if (!g_now.said)
    {
        g_now.said = true;
        ::renddx9abi::logf("[enhanced moon] %s: %.0f %% lit, %.0f degrees high, clouds hold back %.0f %%, strength %.2f: %.3f lux, light %.3f with moonLight 1", g_now.name.c_str(), moon.lit * 100.0f,
            std::asin((std::min)((std::max)(-toGround.y, -1.0f), 1.0f)) * 57.29578f, moon.clouds * 100.0f, moon.strength, real, light);
    }
    return Vec3{ moon.colour.x * light, moon.colour.y * light, moon.colour.z * light };
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
