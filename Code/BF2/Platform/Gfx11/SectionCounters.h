// [TEMP] BF2_STAGETIMES: counts of device calls per drawStage section (draws, effect begins, passes, commits, buffer locks,
// render target changes, StretchRect). Only counting, no clock. The section is set by stageMark() on the draw thread; calls
// from any other thread see index -1 and count nothing. RETIRE-WHEN the draw-thread gap to D3D9 is closed.
#pragma once

namespace bf2d9 {

enum SectionCounter { ScDraw, ScBegin, ScPass, ScCommit, ScLock, ScTarget, ScStretch, ScCount };
constexpr unsigned SectionMax = 32;

struct SectionData { unsigned long long v[SectionMax][ScCount]; };
inline SectionData& sectionData() { static SectionData data = {}; return data; }
inline int& sectionIndex() { static thread_local int index = -1; return index; }
inline void sectionCount(SectionCounter counter)
{
    const int index = sectionIndex();
    if (index >= 0) ++sectionData().v[index][counter];
}

} // namespace bf2d9
