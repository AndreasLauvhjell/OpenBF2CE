// [CHOSEN, not recovered] DX11 renderer: the decoder of RhiReplay.h for any sink.
#include "RhiReplay.h"
#include <cstdio>

namespace bf2rhi {

void CommandSink::dispatch(Pipeline*, Buffer* const*, Buffer* const*, const uint32_t*, uint32_t, const uint32_t[3])
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: a compute dispatch reached a backend without compute (the command is dropped; the caller must check Device::supportsCompute)\n"); }
}
void CommandSink::dispatchTextures(const TextureDispatch&)
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: a compute dispatch with textures reached a backend without it (the command is dropped; the caller must check Device::supportsTextureCompute)\n"); }
}
void CommandSink::foreign(ForeignWork*, Texture* const*, Texture* const*, const void*, uint32_t)
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: work of another library reached a backend that cannot take it (it is dropped; the caller must check Device::supportsForeignWork)\n"); }
}
void CommandSink::drawIndexedIndirect(Buffer*, uint32_t, uint32_t)
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: an indirect draw reached a backend without it (the command is dropped)\n"); }
}

bool replay(const CommandList& list, CommandSink& sink) { return replayInto(list, sink); }

} // namespace bf2rhi
