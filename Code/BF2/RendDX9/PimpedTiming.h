// [CHOSEN, not recovered] dx12-pimped: how long the graphics card needs for each of our passes (openbf2.gfx.pimped.timing, off by default). One line per second in the renderer log:
//   [pimped timing] 118 frames: cpu frame 8.47 ms, cpu draw 6.10 ms, gpu 7.92 ms | contact shadow 0.81, fog 0.64, bloom 0.35
// Time stamps of the card through the query interface of Direct3D 9, which the DX11/DX12 layer has. While the switch is off nothing is made and nothing is sent.
#pragma once

namespace dice { namespace hfe { namespace dx9rend {

enum PimpedPass { PassContactShadow, PassDepthWithoutGrass, PassBounceLight, PassSunHaze, PassFog, PassCopy, PassWaterSource, PassTemporal, PassDepthOfField, PassHeatHaze, PassShockwave, PassExposure, PassBloom, PassPolish, PassSunMap, PassHandDepth, PassCount };

/// Start of the draw stage: reads the answers of older frames and sets the first stamp. Draw thread.
void pimpedTimingBeginFrame();
/// Just before the picture is shown: the last stamp of the frame.
void pimpedTimingEndFrame();
/// Frees the queries (lost device, change of the render path).
void pimpedTimingRelease();

/// Put one at the top of a pass: sets a stamp now and one at the end of the block.
class PimpedTimed
{
public:
    explicit PimpedTimed(PimpedPass pass);
    ~PimpedTimed();
    PimpedTimed(const PimpedTimed&) = delete;
    PimpedTimed& operator=(const PimpedTimed&) = delete;
private:
    int m_stamp;                    // of the end, 0 = nothing to do
};

} } }
