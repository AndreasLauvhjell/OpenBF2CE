// Quantized animation sample decoding.

#include "CompressedAnim.h"

#include "../../Math/Quat.h"
#include "../../Math/Vec3.h"

namespace dice {
namespace anim {


// Returns a decoded bone/channel sample at frame.
// Channel offsets are cumulative; samples are signed 16-bit values and frame boundaries advance to the next block.

AnimationSampleScalar CompressedAnim::GetValue(int bone, int frame, int channel)
{
    const BoneData& data = boneData[bone];                                       // +0x04 each
    const unsigned short* stream = channel ? data.samples + data.channelEnd[channel - 1]
                                           : data.samples;

    int f = frame;
    int blockStart = 0;                                          // in 16-bit words from `stream`
    const unsigned char* header = reinterpret_cast<const unsigned char*>(stream);
    int run = header[0] & 0x7F;
    unsigned char flags;
    if (f <= run - 1)
    {
        flags = header[0];
    }
    else
    {
        do
        {
            f -= run;
#if DEDICATED && !defined(_MSC_VER)
            blockStart=static_cast<unsigned short>(blockStart+header[1]); // ELF 0833EC9C zero-extends the wrapped word offset
#else
            blockStart += header[1];                             // the block's length, in words
#endif
            header = reinterpret_cast<const unsigned char*>(stream + blockStart);
            flags = header[0];
            run = flags & 0x7F;
        }
        while (f > run - 1);
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0833ECB7..0833ECD5: x86 masked shift, signed CVTSI2SS denominator,
    // live quotient even when the rotation channel subsequently replaces it.
    const std::uint32_t mask=(std::uint32_t(1)<<(precisionBits&31))-1u;
    const float denominator=static_cast<float>(bf2x87::lowWord(mask));
    bf2x87::Real scale=bf2x87::div(bf2x87::wide(1),bf2x87::wide(denominator));
    if(channel<=3)scale=bf2x87::wide(0x1.0002p-15f); // ELF 088CC0E8
#else
    float scale = 1.0f / static_cast<float>((1 << precisionBits) - 1);          // +0x03
    if (channel <= 3)
        scale = 1.0f / 32767.0f;                                 // flt_88CC0E8 - the rotation scale
#endif

    // bit 7 of the header's low byte: a constant block carries one sample for every frame in it.
    const short sample = (flags & 0x80)
        ? static_cast<short>(stream[blockStart + 1])
        : static_cast<short>(stream[blockStart + 1 + f]);
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::mul(scale,bf2x87::wide(static_cast<float>(sample))); // ELF 0833ECFF: live return
#else
    return scale * static_cast<float>(sample);
#endif
}

// Channels 0, 1, 2 into x, y, z by a three-round loop, then channel 3 into w.
void CompressedAnim::GetQuat(int bone, int frame, hfe::Quat& out)
{
#if DEDICATED && !defined(_MSC_VER)
    out.x=bf2x87::store(GetValue(bone,frame,0)); // ELF 0833EB8E
    out.y=bf2x87::store(GetValue(bone,frame,1));
    out.z=bf2x87::store(GetValue(bone,frame,2));
    out.w=bf2x87::store(GetValue(bone,frame,3)); // ELF 0833EBC0
#else
    out.x = GetValue(bone, frame, 0);
    out.y = GetValue(bone, frame, 1);
    out.z = GetValue(bone, frame, 2);
    out.w = GetValue(bone, frame, 3);
#endif
}

// Channels 4, 5, 6 into x, y, z.
void CompressedAnim::GetTrans(int bone, int frame, hfe::Vec3& out)
{
#if DEDICATED && !defined(_MSC_VER)
    out.x=bf2x87::store(GetValue(bone,frame,4)); // ELF 0833EC11, all three loop iterations
    out.y=bf2x87::store(GetValue(bone,frame,5));
    out.z=bf2x87::store(GetValue(bone,frame,6));
#else
    out.x = GetValue(bone, frame, 4);
    out.y = GetValue(bone, frame, 5);
    out.z = GetValue(bone, frame, 6);
#endif
}

} // namespace anim
} // namespace dice
