// [TEMP] [CHOSEN, not recovered] Content-free texture-load selection checks.
// Only image metadata and backend eligibility are modelled; no D3D device or decoder.
#include "../BF2/Geom/SwiffTextureLoadPolicy.h"
#include <cstdio>

namespace {
struct ImageInfo {
    unsigned Format, MipLevels, Width, Height;
};
const unsigned dxt1 = 0x31545844u, dxt3 = 0x33545844u, dxt5 = 0x35545844u;
const unsigned argb = 21u;
unsigned checks = 0, failures = 0;
void expect(bool backend, bool success, const ImageInfo& info, bool uncompressed,
            const char* name)
{
    ++checks;
    if (dice::hfe::geom::swiffTextureNeedsUncompressedMips(backend, success, info) != uncompressed) {
        ++failures;
        std::printf("FAIL: %s\n", name);
    }
}
}

int main()
{
    expect(true, true, {dxt1, 1, 1024, 1024}, true, "single-level DXT1");
    expect(true, true, {dxt1, 0, 1024, 1024}, true, "zero mip count denotes one stored level");
    expect(true, true, {dxt1, 11, 1024, 1024}, false, "full mip chain");
    expect(true, true, {dxt1, 2, 1024, 1024}, false, "partial chain with more than one stored level");
    expect(true, true, {dxt3, 1, 1024, 1024}, false, "DXT3");
    expect(true, true, {dxt5, 1, 1024, 1024}, false, "DXT5");
    expect(true, true, {argb, 1, 1024, 1024}, false, "A8R8G8B8");
    expect(true, true, {dxt1, 1, 1, 1}, false, "1x1 needs no missing mips");
    expect(true, true, {dxt1, 1, 1, 1024}, true, "height needs mips");
    expect(true, true, {dxt1, 1, 1024, 1}, true, "width needs mips");
    expect(true, false, {dxt1, 1, 1024, 1024}, false, "failed image query");
    // The loader passes false for every backend but 64-bit Windows with the real D3DX;
    // that selection happens at compile time and is not exercised here.
    expect(false, true, {dxt1, 1, 1024, 1024}, false, "backend without the rule");
    expect(true, true, {dxt1, 1, 1000, 600}, true, "sizes that are not powers of two");
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
