// [CHOSEN, not recovered] OpenBF2 Gerstner water waves for physics (step 4 of the real-water work).
//
// Retail water is one flat level per cell (Heightmap::getWaterLevelInWorldCoords). With
// openbf2.water.waves on, selected physics consumers read that level plus a wave height from a sum of
// Gerstner waves. The hook is the free function water_waves::level(); the heightmap classes get no new
// members or virtuals. Everything else keeps asking for the still level.
//
// Determinism: the wave set depends only on the settings, the global wind (physics_wind::globalWind, which
// includes the gusts of water_time) and the shared tick (water_time::now). The math is double precision with
// its own sine routine (no libm trig). Server and clients with the same settings, wind and tick agree to
// rounding of IEEE double operations.
//
// Which consumers see waves (hooks call water_waves::level):
//   PhysicsFloatingBundle (boat/hull buoyancy), PointResponsePhysics and RotationalPointResponsePhysics
//   (contact depth in water), ResponsePhysics (under-water state of a body).
// Everything else uses the still level: soldiers (SoldierResponse, Soldier swim state, Ladder), cameras and
// the under-water screen, AI, projectiles and their splash effects, particles, HUD, sky, lightning.
//
// The visible water surface is NOT displaced by the shipped water vertex shader. With waves on and no shader
// override, physics and the picture disagree; setting openbf2.water.waves to 1 prints a warning.

#ifndef PHYSICS_WATERWAVES_H
#define PHYSICS_WATERWAVES_H

namespace dice {
namespace hfe {
namespace world {

class IHeightmapCluster;

namespace water_waves {

// Maximum number of waves in the set.
const int kMaxWaves = 4;

// Settings (console rows in Game/Main/OpenBF2WindConsole.cpp). All setters clamp.
bool  enabled();
void  setEnabled(bool on);              // prints the visual-mismatch warning to stderr when switched on
int   waveCount();       void setWaveCount(int count);                 // 1..4, default 3
float amplitudeMax();    void setAmplitudeMax(float metres);           // 0..5 m, default 0.8: sum of all wave amplitudes at full wind
float wavelengthMedian(); void setWavelengthMedian(float metres);      // 8..400 m, default 40
float steepness();       void setSteepness(float q);                   // 0..0.8, default 0.5 (Q, sum of Q_i*k_i*A_i)
float directionSpread(); void setDirectionSpread(float degrees);       // 0..90, default 40
float minWind();         void setMinWind(float metersPerSecond);       // 0..30, default 3: wind speed used when the real wind is lower
float windExponent();     void setWindExponent(float exponent);         // 0.5..3, default 1: wave size grows with (wind / 12 m/s)^exponent
float shoreDepth();      void setShoreDepth(float metres);             // 1..50, default 6: depth at which waves are full size

// One wave of the set (after settings, wind and fade).
struct Wave
{
    double dirX, dirZ;      // unit direction of travel
    double k;               // wavenumber 2*pi/length (rad/m)
    double omega;           // sqrt(g*k), deep water (rad/s)
    double phase;           // fixed per wave (hash)
    double amplitude;       // A_i (m)
    double horizontal;      // Q/(k*N): horizontal displacement amplitude (m)
};

struct WaveSet
{
    int  count;
    Wave wave[kMaxWaves];
};

// Builds the wave set for a wind vector (x, z in m/s, already gusted and limited) at full size (fade 1).
void buildWaveSet(WaveSet& set, float windX, float windZ);

// Wave height at world (x, z) for a set, a time in seconds and a fade factor 0..1 (shore, open water).
// Solves the Gerstner inverse with kInverseIterations fixed-point steps. fade 0 returns 0.
// Error of the inverse after n steps is bounded by Q^n times the largest horizontal displacement
// (see plan, step 4); at the defaults the height error is below 0.03 m.
const int kInverseIterations = 4;
double heightOffset(const WaveSet& set, double x, double z, double timeSeconds, double fade);

// Deterministic sine in double precision (range reduction + Taylor to x^15, error < 1e-11). Exposed for the test.
double sinD(double radians);

// The still water level at (x, z) plus the wave height. Returns the still level unchanged while waves are off,
// when there is no water at the point, and in the cases the fade removes (land, shallow water, small lakes).
float level(const IHeightmapCluster* cluster, float x, float z);

// Wave constants for the water vertex shader (openbf2_waterbase.fx), from the SAME wave set, wind and shared
// tick as level(). a[i] = (dirX, dirZ, k, phi) with phi = phase - omega*t reduced to -pi..pi in double precision;
// b[i] = (amplitude, horizontal displacement) at full size. fade is the shore/open-water factor at the given
// point (the camera), or -1 when there is no water there (then the caller keeps its last value).
// Returns false and count 0 while waves are off.
struct ShaderData
{
    int   count;
    float fade;
    float open;         // open-water share of the fade at the point (fade / shore factor), 1 when unknown
    float shoreInv;     // 1 / shoreDepth (1/m), for the per-vertex shore rule of the xpack water shader
    float a[kMaxWaves][4];
    float b[kMaxWaves][2];
};
bool shaderData(const IHeightmapCluster* cluster, float x, float z, ShaderData& out);

// Forget cached open-water factors. Call after the water grid or the sea level changes.
void invalidateCache();

// Fade factor at a point: shore depth fade times the open-water factor of the cell corners around it
// (16 ring samples at 30 m and 70 m, cached per 8 m cell corner). 0 = no waves, 1 = full waves.
float fadeAt(const IHeightmapCluster* cluster, float x, float z, float stillLevel);

} // namespace water_waves
} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_WATERWAVES_H
