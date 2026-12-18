#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Nonvirtual map helpers. Individual source placement and names [INFERRED].
#include "Bf2MenuMapNode.h"
#if !DEDICATED
#include "../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x0075E923
void Bf2MenuMapNode::setCenterLimits(float top)
{
    using namespace bf2x87;
    const Real bottom = sub(wide(-1.0f), wide(top));
    m_minCenterY = top;
    m_maxCenterY = store(bottom);
    m_minCenterX = store(-bottom);
    m_maxCenterX = -top;
}
// BF2.exe 0x0076BF5E; the current zoom index has no range guard.
void Bf2MenuMapNode::setCurrentZoomCenter(hfe::Vec2 center)
{
    m_centers[m_zoomLevel].x = center.x;
    m_centers[m_zoomLevel].y = center.y;
}
// BF2.exe 0x007721D0; X is stored before the input Y is read, including aliased arguments.
void Bf2MenuMapNode::mapCoordinatesToScreen(hfe::Vec2& output, const hfe::Vec2& input)
{
    using namespace bf2x87;
    const Real centerX = add(mul(wide(m_fieldb5c.width), wide(0.5f)), wide(m_fieldb5c.x));
    output.x = store(add(mul(sub(wide(input.x), wide(1.0f)), wide(m_fieldb5c.width)), centerX));
    const Real centerY = add(mul(wide(m_fieldb5c.height), wide(0.5f)), wide(m_fieldb5c.y));
    output.y = store(add(mul(add(wide(input.y), wide(1.0f)), wide(m_fieldb5c.height)), centerY));
}
// BF2.exe 0x00772870
bool Bf2MenuMapNode::isOverheadZoomActive() { return m_overheadZoomActive; }
// BF2.exe 0x00777A30; signed player IDs are compared for exact equality.
bool Bf2MenuMapNode::containsRadarPlayer(int playerId)
{
    for (std::list<int>::const_iterator it = m_fielda34.begin(); it != m_fielda34.end(); ++it)
        if (*it == playerId) return true;
    return false;
}
// BF2.exe 0x00778600: each adjustment feeds the next comparison; always returns false.
bool Bf2MenuMapNode::separateLabelPosition(hfe::Vec2* position, const std::vector<hfe::Vec2>& occupied,
                                           float horizontalDistance, float verticalDistance)
{
    using namespace bf2x87;
    for (std::vector<hfe::Vec2>::const_iterator it = occupied.begin(); it != occupied.end(); ++it) {
        if (bf2x87::abs(sub(wide(position->x), wide(it->x))) < wide(horizontalDistance)) {
            const Real difference = sub(wide(position->y), wide(it->y));
            if (bf2x87::abs(difference) < wide(verticalDistance)) {
                if (difference < wide(1.0f)) position->y = store(sub(wide(it->y), wide(verticalDistance)));
                else position->y = store(add(wide(verticalDistance), wide(it->y)));
            }
        }
    }
    return false;
}
} }
#endif
