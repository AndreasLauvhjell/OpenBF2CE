// [CHOSEN, not recovered] Name tag lanes. Never compile separately: included at the end of
// NametagManager.cpp inside its namespaces.
//
// Player names in a cluster cover each other. Retail draws them all on the spot. Here a player tag
// can stand in one of three lanes: the middle one (the retail place), one lane down or one lane up.
// Where tags would overlap, the nearest goes down, the farthest goes up and the ones between keep the
// middle. The lanes are close together (one text line and a gap of a couple of pixels) and the names
// in the middle and upper lane are drawn smaller. Modes (openbf2.hud.3d.nametag.lanes):
//   0  off, every tag stays on the retail place and may overlap
//   1  lanes; a tag that finds no free lane is hidden (the nearer tags are placed first)
//   2  lanes; nothing is hidden, a tag without a free lane takes its wanted lane and overlaps
//   3  no lanes; of two tags that cover each other the farther one is hidden
// Also here: the name height offset (openbf2.hud.3d.nametag.heightOffset), SDF names only.
// Hysteresis: an overlap must last (or must have ended) for the hold time before a tag changes
// state, two parting tags need a pixel margin, and a tag stays in its lane for the dwell time after
// it changed. Lane changes and size changes are smoothed. The whole tag moves (its bars and icons use
// the same anchor); hiding takes the name and rank only. Arrow mode, order and object tags are not touched.
//
// Runs once per update, after all tags are projected. The update writes every anchor and every
// alpha anew each time, so nothing here accumulates.

#ifndef GEOM_NAMETAGMANAGERLANES_INL
#define GEOM_NAMETAGMANAGERLANES_INL

#ifdef BF2_IMAGE_RENDDX9

namespace {

const int    kLaneHidden        = 2;
const double kLaneForgetSeconds = 0.25;     // after this long without a place a tag starts afresh
const float  kLaneBoxShare      = 0.85f;    // a name's height as a share of the lane step
const float  kLaneCloseBand     = 0.08f;    // distances this close (share) keep the order of the lanes
const float  kLaneHiddenPenalty = 1.1f;     // a hidden tag must be this much nearer to take a place
const float  kLaneMoveRate      = 8.0f;     // share of the remaining way per second
const float  kLaneFadeRate      = 8.0f;
const float  kLaneScaleRate     = 8.0f;

struct NametagLaneState
{
    const NametagItem* item;
    int                lane;          // -1, 0, 1 or kLaneHidden
    bool               clustered;     // committed: the overlap lasted for the hold time
    bool               overlapping;   // the raw overlap of the last frame
    double             overlapSince;  // when the raw overlap last changed
    double             changed;       // manager time of the last lane change
    double             seen;          // manager time of the last placement
    float              shownLane;     // follows lane
    float              visibility;    // follows 0 (hidden) or 1
    float              shownScale;    // follows the size of the lane
};

struct NametagLaneTag
{
    NametagItem* item;
    int          slot;
    float        x, y;                // anchor in pixels from the screen centre, y up
    float        halfWidth;           // pixels, at the size the tag has now
    float        height;              // pixels
    float        distance;            // metres from the camera
    float        order;               // placement order, smallest first
    int          nearerCount;         // overlapping tags in front of this one
    int          fartherCount;        // and behind it
};

NametagLaneState g_nametagLaneStates[NametagManager::PlayerNametagSlots];
float            g_nametagLaneScales[NametagManager::PlayerNametagSlots];
float            g_nametagUnitScales[NametagManager::PlayerNametagSlots];
bool             g_nametagLaneScalesReady = false;
int              g_nametagLanes = 1;
float            g_nametagLaneStep = 13.0f;      // row pixels: a text line (11) and a gap of 2
float            g_nametagLaneScaleNear = 1.0f;
float            g_nametagLaneScaleMid = 0.85f;
float            g_nametagLaneScaleFar = 0.70f;
float            g_nametagHeightOffset = 6.0f;   // row pixels: the name stands this far above retail
float            g_nametagLaneHold = 0.5f;
float            g_nametagLaneDwell = 1.0f;
float            g_nametagLaneMargin = 4.0f;

void nametagLaneInitScales()
{
    if (g_nametagLaneScalesReady)
        return;
    g_nametagLaneScalesReady = true;
    for (int i = 0; i < NametagManager::PlayerNametagSlots; ++i)
        g_nametagLaneScales[i] = g_nametagUnitScales[i] = 1.0f;
}

float nametagLaneClamp(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

bool nametagLaneOrder(const NametagLaneTag& left, const NametagLaneTag& right)
{
    if (left.order != right.order)
        return left.order < right.order;
    return left.slot < right.slot;
}

} // anonymous namespace

int   nametagLanesMode()                     { return g_nametagLanes; }
void  setNametagLanesMode(int mode)          { g_nametagLanes = mode < 0 ? 0 : (mode > 3 ? 3 : mode); }
float nametagLaneStep()                      { return g_nametagLaneStep; }
void  setNametagLaneStep(float value)        { if (value > 0.0f) g_nametagLaneStep = value; }
float nametagLaneScaleNear()                 { return g_nametagLaneScaleNear; }
void  setNametagLaneScaleNear(float value)   { g_nametagLaneScaleNear = nametagLaneClamp(value, 0.3f, 1.5f); }
float nametagLaneScaleMid()                  { return g_nametagLaneScaleMid; }
void  setNametagLaneScaleMid(float value)    { g_nametagLaneScaleMid = nametagLaneClamp(value, 0.3f, 1.5f); }
float nametagLaneScaleFar()                  { return g_nametagLaneScaleFar; }
void  setNametagLaneScaleFar(float value)    { g_nametagLaneScaleFar = nametagLaneClamp(value, 0.3f, 1.5f); }
float nametagHeightOffset()                { return g_nametagHeightOffset; }
void  setNametagHeightOffset(float value)    { g_nametagHeightOffset = nametagLaneClamp(value, -50.0f, 100.0f); }
float nametagLaneHold()                      { return g_nametagLaneHold; }
void  setNametagLaneHold(float value)        { g_nametagLaneHold = nametagLaneClamp(value, 0.0f, 10.0f); }
float nametagLaneDwell()                     { return g_nametagLaneDwell; }
void  setNametagLaneDwell(float value)       { g_nametagLaneDwell = nametagLaneClamp(value, 0.0f, 10.0f); }
float nametagLaneMargin()                    { return g_nametagLaneMargin; }
void  setNametagLaneMargin(float value)      { g_nametagLaneMargin = nametagLaneClamp(value, 0.0f, 100.0f); }

const float* nametagSlotScales(int type)
{
    nametagLaneInitScales();
    return type == TTPlayer ? g_nametagLaneScales : g_nametagUnitScales;
}

void NametagManager::applyNametagLanes()
{
    nametagLaneInitScales();
    for (int i = 0; i < PlayerNametagSlots; ++i)
        g_nametagLaneScales[i] = 1.0f;                  // untouched slots draw at full size
    if (!dx9rend::rendererGetRenderView())
        return;
    // Lane step and height are tuned for the size 12 font; the others follow their rank icon side.
    const bool sdfRows = nametagSdfActive();
    const float rowFactor = sdfRows ? nametagFontRankUnits() / 16.0f : 1.0f;
    // A taller icon reaches lower from the centre of the row, so the name moves up by half of it.
    const float heightOffset =
        sdfRows ? g_nametagHeightOffset + (nametagFontRankUnits() - 16.0f) * 0.5f : 0.0f;
    if (heightOffset != 0.0f)
    {
        // The name stands higher above the head. Whole pixels, in name row units; the tag's bars and
        // icons share the anchor and move with it. Retail position math is untouched.
        const float* const view = dx9rend::rendererGetRenderView()->getViewport();
        if (view[3] > 0.0f)
        {
            const float lift = std::floor(heightOffset * nametagRowScale() + 0.5f) / (view[3] * 0.5f);
            for (NametagItemMap::iterator it = m_items.begin(); it != m_items.end(); ++it)
            {
                NametagItem* const item = it->second;
                if (item->m_type != TTPlayer || item->m_slot < 0 || item->m_slot >= PlayerNametagSlots
                    || item->m_arrowMode)
                    continue;
                float* const transformation = m_transformations[TTPlayer] + item->m_slot * 4;
                if (transformation[2] > 0.5f)                 // parked tags have z -1, arrows 0
                    transformation[1] += lift;
            }
        }
    }
    if (g_nametagLanes <= 0)
        return;
    const int mode = g_nametagLanes;
    const float* const viewport = dx9rend::rendererGetRenderView()->getViewport();
    const float halfScreenX = viewport[2] * 0.5f;
    const float halfScreenY = viewport[3] * 0.5f;
    const float scale = nametagRowScale();
    const float step = g_nametagLaneStep * rowFactor * scale;
    if (!(step >= 1.0f) || !(halfScreenX > 0.0f) || !(halfScreenY > 0.0f))
        return;
    const float boxHeight = step * kLaneBoxShare;
    const double hold = g_nametagLaneHold;
    const double dwell = g_nametagLaneDwell;
    const float laneScale[3] = { g_nametagLaneScaleNear, g_nametagLaneScaleMid, g_nametagLaneScaleFar };

    static std::vector<NametagLaneTag> tags;
    tags.clear();
    for (NametagItemMap::iterator it = m_items.begin(); it != m_items.end(); ++it)
    {
        NametagItem* const item = it->second;
        if (item->m_type != TTPlayer || item->m_slot < 0 || item->m_slot >= PlayerNametagSlots)
            continue;
        if (item->m_arrowMode || !(item->m_flags & NIF_Visible) || !(item->m_fade.m_value > 0.01))
            continue;
        const float* const transformation = m_transformations[TTPlayer] + item->m_slot * 4;
        if (!(transformation[2] > 0.5f))            // parked tags have z -1, arrows 0
            continue;
        const float halfWidth = rendererFor(item).rowHalfWidth(item->m_slot);
        if (!(halfWidth > 0.0f))
            continue;
        NametagLaneState& state = g_nametagLaneStates[item->m_slot];
        if (state.item != item || m_time - state.seen > kLaneForgetSeconds || m_time < state.seen)
        {
            state.item = item;
            state.lane = 0;
            state.clustered = false;
            state.overlapping = false;
            state.overlapSince = m_time;
            state.changed = m_time - dwell;
            state.seen = -1.0;                      // new: takes its place without sliding
            state.shownLane = 0.0f;
            state.visibility = 1.0f;
            state.shownScale = 1.0f;
        }
        NametagLaneTag tag;
        tag.item = item;
        tag.slot = item->m_slot;
        tag.x = transformation[0] * halfScreenX;
        tag.y = transformation[1] * halfScreenY;
        tag.halfWidth = halfWidth * state.shownScale + 1.0f * scale;
        tag.height = boxHeight * state.shownScale;
        tag.distance = transformation[3];
        tag.order = tag.distance;
        if (state.lane == kLaneHidden)
            tag.order *= kLaneHiddenPenalty;
        else
            tag.order *= 1.0f + 0.04f * static_cast<float>(state.lane);    // a nearer lane keeps its lead
        tag.nearerCount = 0;
        tag.fartherCount = 0;
        tags.push_back(tag);
    }

    // Which tags cover each other where retail would draw them?
    for (size_t i = 0; i < tags.size(); ++i)
    {
        for (size_t j = i + 1; j < tags.size(); ++j)
        {
            NametagLaneTag& a = tags[i];
            NametagLaneTag& b = tags[j];
            const NametagLaneState& stateA = g_nametagLaneStates[a.slot];
            const NametagLaneState& stateB = g_nametagLaneStates[b.slot];
            const float margin = (stateA.overlapping && stateB.overlapping)
                ? g_nametagLaneMargin * scale : 0.0f;
            const float height = (a.height + b.height) * 0.5f;
            if (!(std::fabs(a.x - b.x) < a.halfWidth + b.halfWidth + margin)
                || !(std::fabs(a.y - b.y) < height + margin))
                continue;
            bool aInFront;
            const float nearest = a.distance < b.distance ? a.distance : b.distance;
            if (std::fabs(a.distance - b.distance) < kLaneCloseBand * nearest && stateA.lane != stateB.lane)
                aInFront = stateA.lane < stateB.lane;               // close: keep the order of the lanes
            else
                aInFront = a.distance < b.distance || (a.distance == b.distance && a.slot < b.slot);
            ++(aInFront ? a.fartherCount : a.nearerCount);
            ++(aInFront ? b.nearerCount : b.fartherCount);
        }
    }

    std::sort(tags.begin(), tags.end(), nametagLaneOrder);
    const float frame = static_cast<float>(nametagFrameDelta());
    const float move = frame * kLaneMoveRate < 1.0f ? frame * kLaneMoveRate : 1.0f;
    const float fade = frame * kLaneFadeRate < 1.0f ? frame * kLaneFadeRate : 1.0f;
    const float shrink = frame * kLaneScaleRate < 1.0f ? frame * kLaneScaleRate : 1.0f;

    for (size_t i = 0; i < tags.size(); ++i)
    {
        NametagLaneTag& tag = tags[i];
        NametagLaneState& state = g_nametagLaneStates[tag.slot];
        const bool fresh = state.seen < 0.0;

        // The overlap counts as begun or ended only after it held for the hold time.
        const bool overlapNow = tag.nearerCount + tag.fartherCount > 0;
        if (overlapNow != state.overlapping)
        {
            state.overlapping = overlapNow;
            state.overlapSince = m_time;
        }
        if (state.clustered != overlapNow && m_time - state.overlapSince >= hold)
            state.clustered = overlapNow;
        const bool clustered = state.clustered;
        const bool dwelling = !fresh && m_time - state.changed < dwell;
        const bool keeping = dwelling && state.lane != kLaneHidden;

        int lane = kLaneHidden;
        if (mode == 3)
        {
            // No lanes: the tag stays in the middle. Of two covering tags the nearer (placed first) wins.
            int placed = 0;
            for (size_t j = 0; j < i; ++j)
            {
                if (g_nametagLaneStates[tags[j].slot].lane == kLaneHidden)
                    continue;
                if (std::fabs(tag.x - tags[j].x) < tag.halfWidth + tags[j].halfWidth
                    && std::fabs(tag.y - tags[j].y) < (tag.height + tags[j].height) * 0.5f)
                    ++placed;
            }
            const bool covered = placed > 0;
            if (!covered)
                lane = 0;
            else if (state.lane != kLaneHidden && dwelling)
                lane = 0;                                       // a shown tag stays for the dwell time
            // A hidden tag comes back only when nothing covers it and the dwell time is over.
            if (lane == 0 && state.lane == kLaneHidden && dwelling)
                lane = kLaneHidden;
        }
        else if (!clustered)
        {
            // Not in a cluster (or not yet): stay in the lane for the dwell time, then go to the middle.
            lane = keeping ? state.lane : 0;
            if (state.lane == kLaneHidden && dwelling)
                lane = kLaneHidden;
        }
        else
        {
            // The lanes in the order this tag wants them.
            int wanted[4];
            int count = 0;
            if (keeping)
                wanted[count++] = state.lane;
            if (tag.nearerCount == 0)                            // in front of all it covers
            {
                wanted[count++] = -1; wanted[count++] = 0;   wanted[count++] = 1;
            }
            else if (tag.fartherCount == 0 && tag.nearerCount > 1)   // behind two or more
            {
                wanted[count++] = 1;  wanted[count++] = 0;   wanted[count++] = -1;
            }
            else
            {
                wanted[count++] = 0;  wanted[count++] = 1;   wanted[count++] = -1;
            }

            // The first wanted lane no nearer tag (placed before this one) occupies.
            for (int w = 0; w < count && lane == kLaneHidden; ++w)
            {
                const float y = tag.y + wanted[w] * step;
                bool isFree = true;
                for (size_t j = 0; j < i && isFree; ++j)
                {
                    const int other = g_nametagLaneStates[tags[j].slot].lane;
                    if (other == kLaneHidden)
                        continue;
                    if (std::fabs(tag.x - tags[j].x) < tag.halfWidth + tags[j].halfWidth
                        && std::fabs(y - (tags[j].y + other * step))
                               < (tag.height + tags[j].height) * 0.5f)
                        isFree = false;
                }
                if (isFree)
                    lane = wanted[w];
            }
            if (lane == kLaneHidden)
            {
                if (mode == 2)
                    lane = wanted[0];                           // nothing hides: overlap in the wanted lane
                else if (state.lane == kLaneHidden && dwelling)
                    lane = kLaneHidden;
            }
            else if (state.lane == kLaneHidden && dwelling)
                lane = kLaneHidden;                             // hidden tags return after the dwell time
        }

        if (lane != state.lane)
        {
            state.lane = lane;
            state.changed = m_time;
        }
        state.seen = m_time;

        // The size follows the lane inside a cluster; outside a cluster the tag is full size.
        float targetScale = 1.0f;
        if (mode != 3 && lane != kLaneHidden && (clustered || lane != 0))
            targetScale = laneScale[lane + 1];

        // A hidden tag fades out where it stands.
        const float targetLane = lane == kLaneHidden ? state.shownLane : static_cast<float>(lane);
        const float targetVisibility = lane == kLaneHidden ? 0.0f : 1.0f;
        state.shownLane = fresh ? targetLane : state.shownLane + (targetLane - state.shownLane) * move;
        state.visibility =
            fresh ? targetVisibility : state.visibility + (targetVisibility - state.visibility) * fade;
        state.shownScale =
            fresh ? targetScale : state.shownScale + (targetScale - state.shownScale) * shrink;

        // Whole pixels, so the anchor stays on the pixel the projection snapped it to.
        const float offset = std::floor(state.shownLane * step + 0.5f);
        m_transformations[TTPlayer][tag.slot * 4 + 1] += offset / halfScreenY;
        g_nametagLaneScales[tag.slot] = state.shownScale;
        getAlphaArray(TTPlayer)[tag.slot] =
            static_cast<float>(tag.item->m_fade.m_value) * state.visibility;
    }
}

#endif // BF2_IMAGE_RENDDX9

#endif // GEOM_NAMETAGMANAGERLANES_INL
