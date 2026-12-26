// [CHOSEN, not recovered] openbf2.gfx.hideCovered, the part that knows the engine. See HiddenObjects.h.
#ifdef BF2_IMAGE_RENDDX9

#include "../RendDX9/RendDX9Math.h"
#include "HiddenObjects.h"
#include "BoxCorners.h"
#include "StaticMesh.h"

#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/GeometryPartAccess.h"
#include "../Math/LocalBoundingBox.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"
#include "../Platform/Gfx11/DepthPicture.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/PipScope.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendMisc/IRenderView.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace dx9rend {
extern void* g_rendererBase;                // RendDX9Init.cpp
}
namespace geom {
namespace hidden {
namespace {

// The frames of the game thread, newest last. A picture shows what stood in its frame, so the list of the moving things has to be that of the frame, too. The draw thread is at most three frames
// behind; which of them it draws is not known here, so the things of all four count.
enum { Kept = 64, Behind = 3 };
struct Moving { std::vector<Sphere> things; };
Moving g_moving[Kept];                      // game thread
std::atomic<unsigned int> g_frame(0);       // the frame of the game thread; written by it alone

Cover g_cover;                              // game thread
bool  g_covering = false;                   // game thread: g_cover is right for this frame
std::shared_ptr<const bf2gfx11::DepthPicture> g_last;       // game thread: the picture g_together belongs to
std::vector<Sphere> g_together;

struct Counts { unsigned int frames, seeing, objects, left; long long since; };
Counts g_counts = { 0, 0, 0, 0, 0 };

long long nanoseconds()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool logging()
{
    static const bool on = []() { const char* const e = std::getenv("BF2_HIDECOVERED_LOG"); return e && std::atoi(e) != 0; }();
    return on;
}

void report()
{
    ++g_counts.frames;
    g_counts.seeing += g_covering ? 1u : 0u;
    const long long now = nanoseconds();
    if (!g_counts.since)
        g_counts.since = now;
    if (now - g_counts.since < 10000000000LL)
        return;
    const double frames = g_counts.frames;
    std::fprintf(stderr, "[hideCovered] %.0f of %.0f static objects in the view left out in each frame; a usable depth picture in %.0f %% of %u frames\n",
                 g_counts.left / frames, g_counts.objects / frames, 100.0 * g_counts.seeing / frames, g_counts.frames);
    std::fflush(stderr);
    g_counts = Counts();
    g_counts.since = now;
}

// Static meshes in one piece without physics of their own.
bool boundsOfStatic(world::IObject* object, unsigned int flags, Vec3& low, Vec3& high)
{
    if (flags & (world::IObject::OFHasMobilePhysics | world::IObject::OFParentHasMobilePhysics))
        return false;
    void* const geometry = world::object_detail::LayoutAccess::geometry(object);
    return geometry && staticMeshBoundsOfAllLods(geometry, low, high) && !world::geometry_part::getNextGeometry(geometry);
}

} // namespace

std::atomic<int>& setting()
{
    static std::atomic<int> value(0);
    return value;
}

void beginFrame(dx9rend::IRenderView* view)
{
    if (dx9rend::pipScopeInLens())      // the picture and the counted frames belong to the main view
        return;
    g_covering = false;
    if (setting().load(std::memory_order_relaxed) <= 0 || !::bf2gfx11::active())
        return;
    const unsigned int frame = g_frame.load(std::memory_order_relaxed) + 1;
    g_moving[frame % Kept].things.clear();
    g_frame.store(frame, std::memory_order_release);

    const std::shared_ptr<const bf2gfx11::DepthPicture> picture = bf2gfx11::newestDepthPicture();
    // Too old: the game stood still, or the lists of its frame are gone.
    if (picture && view && view->getProjectionMode() != 1 && frame - picture->serial < static_cast<unsigned int>(Kept - Behind) && nanoseconds() - picture->asked < 250000000LL)
    {
        if (picture != g_last)
        {
            g_last = picture;
            g_together.clear();
            for (unsigned int back = 0; back <= Behind && back <= picture->serial; ++back)
            {
                const std::vector<Sphere>& things = g_moving[(picture->serial - back) % Kept].things;
                g_together.insert(g_together.end(), things.begin(), things.end());
            }
        }
        g_covering = g_cover.see(picture, g_together, view->getViewProjectionMatrixPtr()->m);
    }
    if (logging())
        report();
}

void leaveOut(std::vector<world::IObject*>& objects)
{
    if (setting().load(std::memory_order_relaxed) <= 0 || !::bf2gfx11::active() || dx9rend::pipScopeInLens())
        return;
    std::vector<Sphere>& moving = g_moving[g_frame.load(std::memory_order_relaxed) % Kept].things;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < objects.size(); ++i)
    {
        world::IObject* const object = objects[i];
        bool left = false;
        if (object && world::object_detail::LayoutAccess::geometry(object))
        {
            LocalBoundingBox box;
            if (boundsOfStatic(object, world::object_detail::LayoutAccess::flags(object), box.m_min, box.m_max))
            {
                ++g_counts.objects;
                if (g_covering)
                {
                    // Leaves move in the wind a little beyond the box of the mesh.
                    const float more = 0.25f;
                    box.m_min.x -= more; box.m_min.y -= more; box.m_min.z -= more;
                    box.m_max.x += more; box.m_max.y += more; box.m_max.z += more;
                    BoxCorners corners;
                    corners.setBounds(box);
                    corners.transform(object->getAbsoluteTransformation());
                    static_assert(sizeof corners.corner == 24 * sizeof(float), "corners without gaps");
                    left = g_cover.covers(reinterpret_cast<const float (*)[3]>(&corners.corner[0].x), 8);
                }
            }
            else
            {
                const Vec3& place = object->getAbsolutePosition();
                const Sphere sphere = { place.x, place.y, place.z, object->getVisualBoundingRadius() + 0.5f };
                moving.push_back(sphere);
            }
        }
        if (left)
            ++g_counts.left;
        else
            objects[kept++] = object;
    }
    objects.resize(kept);
}

void takePicture()
{
    if (setting().load(std::memory_order_relaxed) <= 0 || !::bf2gfx11::active())
        return;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (view)
        ::bf2gfx11::askDepthPicture(static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase)->device, view->getViewProjectionMatrixPtr()->m, g_frame.load(std::memory_order_acquire));
}

} // namespace hidden
} // namespace geom
} // namespace hfe
} // namespace dice

#endif
