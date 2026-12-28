// [CHOSEN, not recovered] dx12-enhanced: how long the graphics card needs for each of our passes (openbf2.gfx.enhanced.timing, off by default). One line per second in the renderer log:
//   [enhanced timing] 118 frames: cpu frame 8.47 ms, cpu draw 6.10 ms, gpu 7.92 ms | contact shadow 0.81, fog 0.64, bloom 0.35
// Time stamps of the card through the query interface of Direct3D 9, which the DX11/DX12 layer has. While the switch is off nothing is made and nothing is sent.
#pragma once

namespace dice { namespace hfe { namespace dx9rend {

enum EnhancedPass { PassContactShadow, PassDepthWithoutGrass, PassBounceLight, PassSunHaze, PassFog, PassCopy, PassWaterSource, PassTemporal, PassDepthOfField, PassHeatHaze, PassShockwave, PassExposure, PassBloom, PassPolish, PassSunMap, PassHandDepth, PassGrassGround,
                    PassBounceFind, PassBounceSmooth, PassBounceTiles, PassBounceSun, PassBounceApply, PassFogFind, PassFogLight, PassFogSmooth, PassFogApply,      // parts of PassBounceLight and PassFog: do not add them to the others
                    PassCount };

/// Start of the draw stage: reads the answers of older frames and sets the first stamp. Draw thread.
void enhancedTimingBeginFrame();
/// Just before the picture is shown: the last stamp of the frame.
void enhancedTimingEndFrame();
/// Frees the queries (lost device, change of the render path).
void enhancedTimingRelease();

/// A part of the frame of the game begins here and the one before it ends: a section of Renderer::drawStage (section = true) or a render queue. Null = the queue is done, the section goes on. `name`:
/// the one of a section must live as long as the game. Second line in the log: "parts of the frame". Any thread, but only the draw thread counts.
void enhancedTimingPart(const char* name, bool section);

/// Put one at the top of a pass: sets a stamp now and one at the end of the block.
class EnhancedTimed
{
public:
    explicit EnhancedTimed(EnhancedPass pass);
    ~EnhancedTimed();
    EnhancedTimed(const EnhancedTimed&) = delete;
    EnhancedTimed& operator=(const EnhancedTimed&) = delete;
private:
    int m_stamp;                    // of the end, 0 = nothing to do
};

} } }
