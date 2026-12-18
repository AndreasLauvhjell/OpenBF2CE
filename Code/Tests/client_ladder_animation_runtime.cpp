// [TEMP] [CHOSEN, not recovered] Ladder phase and trigger observers; no content or devices.
// Production source: Game/Objects/Game/LadderContainer.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Game/Objects/Game/LadderContainer.h"
#include "../BF2/Game/Objects/TemplateLeaves.h"
#undef protected
#undef private
#include "../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../BF2/Game/Main/Game.h"

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks, failures;
std::uint32_t bits(float value)
{ std::uint32_t result; std::memcpy(&result, &value, sizeof(result)); return result; }
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

struct Playback : dice::anim::AnimationSystem
{
    explicit Playback(dice::anim::AnimationSystemTemplate& t) : AnimationSystem(t) {}
    std::string calls;
    float phase = -99.0f;
    void clearTriggerMessage(unsigned int mask) override { calls += "c" + std::to_string(mask); }
    void setTriggerMessage(unsigned int mask) override { calls += "s" + std::to_string(mask); }
    void setForceTime(float value) override { calls += "t"; phase = value; }
};

struct Container : LadderContainer
{
    explicit Container(const LadderContainerTemplate* t) : LadderContainer(t) {}
    Mat4 transform = Mat4::getIdentity();
    Vec3 position = {0, 0, 0};
    const Mat4& getAbsoluteTransformation() const override { return transform; }
    const Vec3& getAbsolutePosition() const override { return position; }
    void height(float y) { transform.m[13] = position.y = y; }
};
}

extern "C" int bf2ClientCheckMain(int, char**)
{
#if !DEDICATED
    setDedicated(true); // Constructor omits client decal allocation, as in the other object fixtures.
#endif
    auto* ladderTemplate = new LadderTemplate;
    ladderTemplate->m_physicsFlags = 0;
    auto* ladder = new Ladder(ladderTemplate);
    ladder->m_boundsDirty = false;
    ladder->m_absoluteBottomReal = 8.0f;
    ladder->m_absoluteTop = 20.0f;
    auto* containerTemplate = new LadderContainerTemplate;
    containerTemplate->m_physicsFlags = 0;
    auto* container = new Container(containerTemplate);

    // BF2.exe 5C3257 / PE 59DBC7 / ELF 818BDEF: no animation means no ladder read.
    container->updateClimbAnimation(0.0f);
    auto* animationTemplate = new dice::anim::AnimationSystemTemplate;
    auto* playback = new Playback(*animationTemplate);
    container->m_activeAnimationSystem = playback;
    container->m_ladder = ladder;
    *ladder_detail::ladderStepSize = 0.5f;
    *ladder_detail::ladderSoldierStartGetoff = 2.0f;

    // Listing: (height - real bottom) / (step + step), strict >1 wrap, no negative wrap.
    const float heights[] = {8.25f, 8.5f, 9.0f, 9.25f, 7.75f};
    const float phases[] = {0.25f, 0.5f, 1.0f, 0.25f, -0.25f};
    for (int i = 0; i < 5; ++i) {
        playback->calls.clear();
        container->height(heights[i]);
        container->updateClimbAnimation(123.0f); // argument unused in all three listings
        CHECK(playback->calls == "c2s1t");
        CHECK(playback->phase == phases[i]);
    }
    // BF2.exe 5C3321..5C3346 / PE 59DC91..59DCB6 reload float(q) for floor.
    // ELF 818BF02..818BF1D floors double(q), separately storing q to float.
    // q = 2 - 2^-24: float(q) == 2, double(q) < 2.
    ladder->m_absoluteBottomReal = std::ldexp(1.0f, -24);
    container->height(2.0f);
    container->updateClimbAnimation(0.0f);
#if DEDICATED && !defined(_WIN32)
    CHECK(bits(playback->phase) == 0x3f800000u);
#else
    CHECK(bits(playback->phase) == 0u);
#endif
    // Extended q is below 2, but double(q) == 2: ELF must floor the double spill.
    ladder->m_absoluteBottomReal = std::ldexp(1.0f, -54);
    container->updateClimbAnimation(0.0f);
    CHECK(bits(playback->phase) == 0u);
    ladder->m_absoluteBottomReal = 8.0f;
    // Listing get-off arm: clear 1, set 2, 1-(top-height)/startGetoff; no wrap/clamp.
    container->height(19.0f);
    playback->calls.clear();
    container->updateClimbAnimation(0.0f);
    CHECK(playback->calls == "c1s2t" && playback->phase == 0.5f);
    container->height(21.0f);
    container->updateClimbAnimation(0.0f);
    CHECK(playback->phase == 1.5f);
    ladder->m_absoluteTop = 1.0f;
    container->height(0.8f);
    *ladder_detail::ladderSoldierStartGetoff = 0.3f;
    // Listing: 1 - (top-y)/getoff, with just one float store after the subtraction.
    container->updateClimbAnimation(0.0f);
#if DEDICATED
    CHECK(bits(playback->phase) == 0x3eaaaaadu);
#else
    CHECK(bits(playback->phase) == 0x3eaaaaacu);
#endif
    ladder->m_absoluteTop = 20.0f;
    // No zero-step guard in the images; unordered phase does not enter floor.
    *ladder_detail::ladderStepSize = 0.0f;
    container->height(8.0f);
    container->updateClimbAnimation(0.0f);
    CHECK(std::isnan(playback->phase));

    std::printf("ladder animation: %d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
