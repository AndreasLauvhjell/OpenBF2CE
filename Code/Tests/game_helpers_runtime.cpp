// [TEMP] [CHOSEN, not recovered] Content-free score bookkeeping and quaternion fixtures.
#include "../BF2/Scene/Object/PlayerScoreData.h"
#include "../BF2/Math/Quat.h"
#include <climits>
#include <cmath>
#include <cstdio>
#include <limits>

using dice::hfe::Quat;
using dice::hfe::world::PlayerScoreData;
namespace {
int failures;
void check(bool condition, const char* description)
{
    if (!condition)
    {
        std::fprintf(stderr, "FAIL %s\n", description);
        ++failures;
    }
}

void scoreCounters()
{
    PlayerScoreData score;
    score.m_rank = 4;
    score.m_score = 17;
    score.m_fractionalScore = 0.75f;
    score.m_field54 = 71;
    score.m_field58 = 72;
    score.m_field5C = 73;

    // ELF 0x080FA5E0 replaces existing vehicle counts, including zero.
    score.setVehicleDestroyed(0, 12);
    score.setVehicleDestroyed(UINT_MAX, 65535);
    score.setVehicleDestroyed(0, 3);
    check(score.m_destroyedVehicles.size() == 2 && score.m_destroyedVehicles.at(0) == 3
          && score.m_destroyedVehicles.at(UINT_MAX) == 65535, "vehicle counts replace independently");
    score.setVehicleDestroyed(0, 0);
    check(score.m_destroyedVehicles.count(0) == 1 && score.m_destroyedVehicles.at(0) == 0,
          "zero vehicle count keeps its entry");

    // ELF 0x080FA3C0 inserts one, increments existing zero, and wraps 65535 to zero.
    score.addVehicleDestroyed(7);
    score.addVehicleDestroyed(7);
    score.addVehicleDestroyed(0);
    score.addVehicleDestroyed(UINT_MAX);
    check(score.m_destroyedVehicles.size() == 3 && score.m_destroyedVehicles.at(7) == 2
          && score.m_destroyedVehicles.at(0) == 1 && score.m_destroyedVehicles.at(UINT_MAX) == 0,
          "destroyed vehicles insert, increment and wrap independently");

    // ELF 0x080FA660/0x080FA6F0 insert the supplied count, then accumulate modulo 65536.
    score.setBulletsFired(7, 65530);
    score.setBulletsFired(7, 9);
    score.setBulletsGivingDamage(7, 65535);
    score.setBulletsGivingDamage(7, 2);
    score.setBulletsFired(UINT_MAX, 0);
    score.setBulletsGivingDamage(0, 0);
    check(score.m_bulletsFired.at(7) == 3 && score.m_bulletsGivingDamage.at(7) == 1,
          "bullet counters wrap at sixteen bits");
    check(score.m_bulletsFired.count(UINT_MAX) == 1 && score.m_bulletsFired.at(UINT_MAX) == 0
          && score.m_bulletsGivingDamage.count(0) == 1 && score.m_bulletsGivingDamage.at(0) == 0,
          "zero bullet counts insert entries");
    score.setBulletsFired(7, 0);
    score.setBulletsGivingDamage(7, 0);
    check(score.m_bulletsFired.at(7) == 3 && score.m_bulletsGivingDamage.at(7) == 1,
          "zero increments preserve bullet counters");
    check(score.m_score == 17 && score.m_rank == 4 && score.m_fractionalScore == 0.75f
          && score.m_field54 == 71 && score.m_field58 == 72 && score.m_field5C == 73,
          "combat setters preserve other score state");
    score.reset();
    check(score.m_destroyedVehicles.empty() && score.m_bulletsFired.empty()
          && score.m_bulletsGivingDamage.empty(), "round reset clears combat counters");
    check(score.m_rank == 4 && score.m_field54 == 71 && score.m_field58 == 72
          && score.m_field5C == 73, "round reset preserves career fields");
}

bool equals(const Quat& q, float x, float y, float z, float w)
{
    return q.x == x && q.y == y && q.z == z && q.w == w;
}

void linearRotations()
{
    // ELF 0x083B8870 uses the vector dot only, does not clamp t, and does not normalize.
    const Quat a = {1, 2, 3, 100};
    const Quat b = {5, 6, 7, -100};
    Quat result;
    result.lerp(a, b, 0.25f);
    check(equals(result, 2, 3, 4, 50), "positive vector dot ignores opposing scalar components");
    Quat alias = a;
    alias.lerp(alias, b, 0.25f);
    check(equals(alias, 2, 3, 4, 50), "linear interpolation can overwrite its first input");
    alias = b;
    alias.lerp(a, alias, 0.25f);
    check(equals(alias, 2, 3, 4, 50), "linear interpolation can overwrite its second input");

    const Quat c = {-5, -6, -7, 100};
    result.lerp(a, c, 0.25f);
    check(equals(result, 2, 3, 4, 50), "negative vector dot subtracts despite positive full dot");
    alias = c;
    alias.lerp(a, alias, 0.25f);
    check(equals(alias, 2, 3, 4, 50), "subtractive interpolation can overwrite its second input");
    alias = a;
    alias.lerp(alias, c, 0.25f);
    check(equals(alias, 2, 3, 4, 50), "subtractive interpolation can overwrite its first input");
    result.lerp(a, c, 1.0f);
    check(equals(result, 5, 6, 7, -100), "negative-dot endpoint is the negated second quaternion");
    result.lerp(a, b, 1.5f);
    check(equals(result, 7, 8, 9, -200), "linear interpolation extrapolates without normalization");
    const Quat scalarA = {0, 0, 0, 1};
    const Quat scalarB = {0, 0, 0, -1};
    result.lerp(scalarA, scalarB, 0.5f);
    check(equals(result, 0, 0, 0, 0), "zero vector dot takes additive arm");

    const Quat unordered = {std::numeric_limits<float>::quiet_NaN(), 0, 0, 3};
    result.lerp(unordered, scalarA, 0.5f);
    check(std::isnan(result.x) && result.w == 2, "unordered vector dot takes additive arm");
}
}

int main()
{
    scoreCounters();
    linearRotations();
    if (!failures) std::puts("game helper checks passed");
    return failures ? 1 : 0;
}
