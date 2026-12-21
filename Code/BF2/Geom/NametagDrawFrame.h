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

/// Slots of the frame's per-type transformation and alpha arrays; equals NametagManager::PlayerNametagSlots.
const int kNtFrameSlots = 256;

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
    // [CHOSEN, not recovered] max players: the player tags (type 0) have kNtFrameSlots slots, the others 64.
    float transformations[3][kNtFrameSlots * 4];
    float alpha[3][kNtFrameSlots];
    // [CHOSEN, not recovered] openbf2.renderer.pipScopeTags 3 (NametagLens.h): the second copy of every tag in the PiP lens.
    // Parked and alpha 0 for a slot the lens does not show. lensActive is false without a fresh lens: no second pass.
    bool  lensActive;
    int   lensScissor[4];       // left, top, right, bottom in render target pixels (top left origin)
    float lensTransformations[3][kNtFrameSlots * 4];
    float lensAlpha[3][kNtFrameSlots];
    unsigned long long     textEnd;      // the text jobs up to this number belong to this frame
    std::vector<NtDrawItem> items;
    std::vector<int>       seatKits;
};

/// A copy of what bufferItem reads from an item.
struct NtTextJob
{
    int          m_slot;
    int          m_type;          // [CHOSEN, not recovered] SDF name tags: the tag type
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
/// [CHOSEN, not recovered] True while the draw runs its lens pass: the transformation and alpha arrays then come from the
/// lens copy. Draw thread only.
extern bool g_ntLensPass;
/// Runs the queued text jobs up to number `end`; draw thread.
void ntRunTextJobs(unsigned long long end);
/// The number of the newest queued text job.
unsigned long long ntTextJobEnd();

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_NAMETAGDRAWFRAME_H
