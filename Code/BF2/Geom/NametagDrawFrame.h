// [CHOSEN, not recovered] The finished values one frame hands to the nametag draw (openbf2.mt.nametagFrame).
// The draw used to walk the live item map and ask players, vehicles and kits while the game thread may change or free them.
// Now the list is built once per frame: at the end of the update on the game thread (switch on), or at the start of the draw
// as before (switch off). Texts and colour indices of the slots go through one queue, so only the draw touches the name textures.

#ifndef GEOM_NAMETAGDRAWFRAME_H
#define GEOM_NAMETAGDRAWFRAME_H

#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {

class NametagItem;

/// The values of one item the draw reads, and the answers of the game objects behind it.
struct NtDrawItem
{
    int          m_slot;
    int          m_type;
    int          m_distance;
    double       m_viewDistance;
    int          m_colorIndex;
    int          m_icon;
    int          m_callIcon;
    int          m_flashColorIndex;
    int          m_elevationIcon;
    float        m_iconRotation;
    unsigned int m_flags;
    bool         m_arrowMode;
    bool         m_inView;
    float        health;        // health bar value, drawn below 0.5; 1.0 = no bar
    float        ammo;          // ammo bar value, the same way
    float        armour;        // armour bar value, the same way
    unsigned int firstSeat;     // range in NtDrawFrame::seatKits: the supply icons over a vehicle
    unsigned int seatCount;
};

struct NtDrawFrame
{
    bool  hasViewer;            // a local or spectated player exists
    bool  demoPlayback;
    bool  mapOn;                // the 3D map is on
    bool  healthBars;           // the viewer's kit shows these
    bool  ammoBars;
    bool  armourBars;
    float pulse;
    float colors[3][5 * 4];
    float transformations[3][64 * 4];
    float alpha[3][64];
    bool  namesShown[3];        // false: every slot of this renderer is parked, so its name draw is all clipped
    unsigned long long     textEnd;      // the text jobs up to this number belong to this frame
    std::vector<NtDrawItem> items;
    std::vector<int>       seatKits;
};

/// A copy of what bufferItem reads from an item.
struct NtTextJob
{
    int          m_slot;
    std::string  m_name;
    int          m_rankIcon;
    int          m_colorIndex;
    int          m_flashColorIndex;
    unsigned int m_flags;
    bool         m_arrowMode;
    bool         rebuildText;
    class NameTagRenderer* renderer;
};

/// Builds the values of this frame from the live items. Game thread after the update, or the draw when the switch is off.
void ntBuildDrawFrame(NtDrawFrame& frame);
/// The frame the nametag draw reads. Set by NametagManager::draw.
extern const NtDrawFrame* g_ntDrawFrame;
/// The viewport the tags are drawn with (IRenderView::getViewport), read by the draw thread: a drawing context may play the tags while the view already belongs to the next frame.
extern float g_ntViewport[4];
/// Waits until no drawing context plays the tags (BF2_DX_CTXLISTS bit 0x800). Set by the renderer; 0 = tags are always drawn on the draw thread.
extern void (*g_ntContextWait)();
/// Runs the queued text jobs up to number `end`; draw thread.
void ntRunTextJobs(unsigned long long end);
/// The number of the newest queued text job.
unsigned long long ntTextJobEnd();

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_NAMETAGDRAWFRAME_H
