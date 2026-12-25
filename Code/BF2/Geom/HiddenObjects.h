#ifndef BF2_GEOM_HIDDENOBJECTS_H
#define BF2_GEOM_HIDDENOBJECTS_H

// [CHOSEN, not recovered] openbf2.gfx.hideCovered. Objects that stand behind other things are not drawn (DX11 and DX12).
//
// An object behind a house or a hill costs as much as one that the player sees: it goes through the object pass, the render queues, the draw thread and the driver, and the graphics card reads all
// its vertices before it drops the pixels. The engine can leave out only what stands behind an occluder that the author of a mesh made by hand. A mod with many more objects needs more than that.
//
// - The graphics card makes a small picture of the depth of the solid world (Platform/Gfx11/DepthPicture.h). It is back after two to four frames, and nobody waits for it.
// - The game thread moves that picture to the camera of the new frame, square by square. A place that the old camera did not see stays open, so an object that comes out behind a corner is drawn in
//   its first frame, however fast the camera moves. The covered places lose one square at every edge, against rounding.
// - What moves (vehicles, soldiers, whatever has mobile physics) covers nothing, because it could be gone by now: the places where such a thing stood in the picture count as open. It is also never
//   left out itself.
// - A static mesh is left out if every square under its box holds something that is nearer than the nearest corner of the box.
// Shadows are not touched: they look for their objects themselves.

#include <atomic>
#include <memory>
#include <vector>

namespace bf2gfx11 { struct DepthPicture; }

namespace dice {
namespace hfe {
namespace world { class IObject; }
namespace dx9rend { class IRenderView; }
namespace geom {
namespace hidden {

std::atomic<int>& setting();        // 0 = off (default), 1 = on. Live.

struct Sphere { float x, y, z, radius; };

// The picture as it looks from another camera. Knows nothing of the engine. One thread.
class Cover
{
public:
    // Matrices from world to clip space, row vectors. `moving`: what covers nothing, where it stood when the picture was made.
    // False: the picture says nothing (a camera without perspective, for example).
    bool see(const std::shared_ptr<const bf2gfx11::DepthPicture>& picture, const std::vector<Sphere>& moving, const float worldToClip[16]);
    // The box of the corners is behind something in every square it touches.
    bool covers(const float (*corners)[3], unsigned int count) const;
    void forget();

    enum { Border = 1 };            // squares round the picture, always open
    unsigned int across() const { return m_across; }
    unsigned int down() const { return m_down; }
    float at(unsigned int x, unsigned int y) const { return m_nearer[(y + Border) * m_stride + x + Border]; }   // the distance behind which nothing is seen; infinite = open

private:
    void take(const std::vector<Sphere>& moving);
    std::shared_ptr<const bf2gfx11::DepthPicture> m_picture;
    std::vector<float> m_left;      // of m_picture: 1 - farthest depth, 0 = open
    std::vector<float> m_lines, m_fallen, m_spread, m_nearer;
    double m_back[16];              // from the clip space of the picture to the world
    float m_view[16];
    unsigned int m_across, m_down, m_stride;
    bool m_valid;

public:
    Cover() : m_across(0), m_down(0), m_stride(0), m_valid(false) {}
};

// Game thread. beginFrame once in each frame before the object sets are drawn, then leaveOut for each set.
void beginFrame(dx9rend::IRenderView* view);
void leaveOut(std::vector<world::IObject*>& objects);

// Draw thread, when all solid things of the world are drawn and before the depth buffer gets anything else.
void takePicture();

} // namespace hidden
} // namespace geom
} // namespace hfe
} // namespace dice

#endif
