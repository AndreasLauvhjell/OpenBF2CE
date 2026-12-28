// [CHOSEN, not recovered] DX12 renderer: compute shaders with textures for the passes of the engine. The calls are in ../EnhancedCompute.h; this is what the layer itself needs.
#pragma once

namespace bf2rhi { class Device; }

namespace bf2d9 {

// The device ends: waits for a pipeline that is just being made on it, and lets go of the others. The compiled code stays for the next device.
void computeForget(bf2rhi::Device* gpu);

} // namespace bf2d9
