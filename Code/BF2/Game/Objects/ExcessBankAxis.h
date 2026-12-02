// Which axis of the excess-input bank the network state carries.

#ifndef GAME_OBJECTS_EXCESSBANKAXIS_H
#define GAME_OBJECTS_EXCESSBANKAXIS_H

#include "RotationalBundleTemplate.h"

namespace dice {
namespace hfe {
namespace world {

// Returns the replicated component of m_excessInput: 1 (pitch) for a bundle that can pitch, else
// 2 (roll). Retail replicates pitch, which carries the jet elevators' bank. This code base sent roll,
// so a client never got the server's pitch bank back and its elevators drifted from the server.
// Retail: the bank element read and written is y in Linux ia32 reset 0x0823F140, updateStateMask
// 0x0823F1C0 and setNetUpdate 0x0823FB30 (bundle +0x168), in Linux amd64 0x005D4600, 0x005D4680 and
// 0x005D5440 (+0x268), and in setNetUpdate of BF2.exe 0x006322E0 and bf2_w32ded.exe 0x005E42C0
// (+0x180). Both ends of a connection must agree; the packet layout is the same.
// [CHOSEN, not recovered] A roll-only bundle (the RIB steering wheel) keeps sending roll. Retail
// sends pitch for it too, so retail never replicates that bank.
inline int replicatedBankAxis(const RotationalBundleTemplate& t)
{
    return t.m_maxSpeed.y != 0.0f ? 1 : 2;
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_EXCESSBANKAXIS_H
