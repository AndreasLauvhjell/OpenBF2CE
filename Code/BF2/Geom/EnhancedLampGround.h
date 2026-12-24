// [CHOSEN, not recovered] The ground of the level for the pictures of the lamps (EnhancedLampShadow.h): a hill, the edge of a trench or a dune stops the light of a fire or an explosion.
//
// The height map becomes one grid of points, half a metre lower than the ground and at each point as low as the lowest of its neighbours. So the grid never lies above the ground, and flat land throws no
// shade on itself; a hill is one step of the grid narrower than it is. The ground round a light is one draw for each side of the picture. Where the land round a light is flat there is none.
//
// Threads: the game thread reads the heights, some rows in each frame; the draw thread makes the buffers from the finished grid and draws. A finished grid is never written again.
#pragma once
#include <cstddef>
#include <memory>
#include <vector>

namespace dice { namespace hfe { namespace geom {

struct LampGround
{
    int   cells = 0;                               // squares on a side; one point more
    float low = 0.0f, step = 0.0f;                 // metres: x and z of the first point, from one to the next
    std::vector<float> heights;                    // of the grid, z * (cells + 1) + x
    std::vector<float> ranges;                     // lowest and highest true ground in each kRange x kRange squares
};

/// Game thread, once per frame: the grid of this level, null until it is ready.
std::shared_ptr<const LampGround> lampGroundOfLevel();
/// Game thread: another level comes.
void lampGroundForget();

/// The part of the ground round a light.
struct LampGroundPart { unsigned int first = 0; unsigned int size = 0; float highest = 0.0f; };
/// Any thread. size 0 = nothing there can stop the light.
LampGroundPart lampGroundRound(const LampGround& ground, const float* place, float reach);
/// Draw thread: makes the buffers when they are not those of `ground`. False when there is no memory.
bool lampGroundReady(const std::shared_ptr<const LampGround>& ground);
/// Draw thread, inside a pass whose world matrix is the identity and whose unpack values are 1.
void lampGroundDraw(const LampGround& ground, const LampGroundPart& part);
/// Draw thread: lets the buffers go.
void lampGroundRelease();

} } }
