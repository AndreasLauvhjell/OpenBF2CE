// [TEMP] [CHOSEN, not recovered] Device-free Windows x64 D3DX arithmetic measurement.
// Run with an absolute path to the x64 D3DX DLL used by the client. An optional text file
// supplies additional captured {fov, D3DX aspect, near, far} rows, in decimal or hexadecimal.
#include <windows.h>
#include <float.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "../BF2/Math/PortableX87.h"

extern "C" void render_reference_perspective(const float* inputs, float* output);
extern "C" void render_reference_enter_pc24(unsigned short* saved);
extern "C" void render_reference_restore_control(unsigned int saved);
extern "C" void render_reference_stored_sincos(float angle, float* output);
using Perspective = float* (WINAPI *)(float*, float, float, float, float);
struct Inputs { float fov, aspect, nearDistance, farDistance; };
static unsigned int word(float value)
{ unsigned int result; std::memcpy(&result, &value, 4); return result; }

int main(int argc, char** argv)
{
    if (argc == 1 || (argc == 2 && !argv[1][0]))
    { std::puts("D3DX perspective SKIP: configure BF2_D3DX_PERSPECTIVE_DLL"); return 77; }
    if (argc < 2 || argc > 3)
    { std::fprintf(stderr, "usage: bf2_d3dx_perspective_compare <absolute x64 D3DX DLL> [captured-inputs.txt]\n"); return 2; }
    HMODULE library = LoadLibraryExA(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!library) { std::fprintf(stderr, "D3DX load failed: %lu\n", GetLastError()); return 2; }
    auto perspective = reinterpret_cast<Perspective>(GetProcAddress(library, "D3DXMatrixPerspectiveFovLH"));
    if (!perspective) { std::fprintf(stderr, "D3DX perspective export missing\n"); FreeLibrary(library); return 2; }
    std::vector<Inputs> inputs;
    // Spot projections start at near=0.1; fitted light projections vary all four inputs.
    // Include the angular bounds in XpLightManager and a dense sweep of fitted FOVs.
    const float aspects[] = {0.5f, 0.75f, 1.0f, 1.33333337f, 2.0f};
    const float nearValues[] = {0.1f, 1.0f, 5.0f};
    const float farValues[] = {10.0f, 50.0f, 100.0f, 300.0f, 1000.0f};
    for (float fov : {0.5f, 0.5278660655f, 1.04719758f, 1.57000006f, 1.57079637f})
        for (float aspect : aspects) for (float nearValue : nearValues) for (float farValue : farValues)
            inputs.push_back({fov, aspect, nearValue, farValue});
    for (int i = 1; i < 4096; ++i)
        inputs.push_back({static_cast<float>(i * (3.141592653589793 / 4096.0)), 1.0f, 0.1f, 300.0f});
    if (argc == 3)
    {
        std::ifstream stream(argv[2]);
        if (!stream) { std::fprintf(stderr, "cannot read captured inputs\n"); FreeLibrary(library); return 2; }
        std::string line;
        while (std::getline(stream, line))
        {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream row(line);
            std::string fields[4];
            Inputs value;
            float* output[] = {&value.fov, &value.aspect, &value.nearDistance, &value.farDistance};
            for (int i = 0; i < 4; ++i)
            {
                if (!(row >> fields[i])) { std::fprintf(stderr, "invalid captured row\n"); FreeLibrary(library); return 2; }
                char* end;
                *output[i] = std::strtof(fields[i].c_str(), &end);
                if (*end) { std::fprintf(stderr, "invalid captured number\n"); FreeLibrary(library); return 2; }
            }
            inputs.push_back(value);
        }
    }
    unsigned int saved;
    _controlfp_s(&saved, 0, 0);
    unsigned int ignored;
    _controlfp_s(&ignored, _RC_NEAR, _MCW_RC);
    unsigned short savedX87;
    // The DLL sees the same x87 control word as retail rendering; SSE2 precision is
    // independent of that word. _controlfp_s cannot select PC24 in an x64 process.
    render_reference_enter_pc24(&savedX87);
    unsigned int differences = 0, differingCases = 0;
    std::printf("library,%s\ncase,fov,aspect,near,far,element,x86_pc24,x64_d3dx\n", argv[1]);
    for (std::size_t i = 0; i < inputs.size(); ++i)
    {
        const Inputs& in = inputs[i];
        const float packed[] = {in.fov, in.aspect, in.nearDistance, in.farDistance};
        float reference[16], actual[16];
        render_reference_perspective(packed, reference);
        perspective(actual, in.fov, in.aspect, in.nearDistance, in.farDistance);
        bool differs = false;
        for (int element = 0; element < 16; ++element)
            if (word(reference[element]) != word(actual[element]))
            {
                ++differences; differs = true;
                std::printf("%zu,%a,%a,%a,%a,%d,%08x,%08x\n", i, in.fov, in.aspect,
                    in.nearDistance, in.farDistance, element, word(reference[element]), word(actual[element]));
            }
        differingCases += differs;
    }
    std::printf("D3DX perspective: cases=%zu differing_cases=%u differing_elements=%u %s\n",
        inputs.size(), differingCases, differences, differences ? "DIFFERENT" : "EQUAL");
    std::size_t trigCases = 0, trigDifferences = 0;
    const auto compareTrig = [&](float angle) {
        float reference[2], sine, cosine;
        render_reference_stored_sincos(angle, reference);
        bf2x87::trig(angle, sine, cosine); // production x64 CRT sine/cosine, then float stores
        ++trigCases;
        if (word(sine) != word(reference[0]) || word(cosine) != word(reference[1]))
        {
            if (trigDifferences < 32)
                std::printf("sincos,%a,sin=%08x/%08x,cos=%08x/%08x\n", angle,
                            word(reference[0]), word(sine), word(reference[1]), word(cosine));
            ++trigDifferences;
        }
    };
    for (const Inputs& in : inputs)
        compareTrig(bf2x87::store(bf2x87::mul(in.fov, 0.5f)));
    // Uniform sweep across a full turn, inclusive, plus each projection's actual half-angle.
    for (int i = 0; i <= 1048576; ++i)
        compareTrig(static_cast<float>((i - 524288) * (6.283185307179586 / 1048576.0)));
    render_reference_restore_control(savedX87);
    _controlfp_s(&ignored, saved, _MCW_RC);
    std::printf("SINCOS cases=%zu differing=%zu %s\n", trigCases, trigDifferences,
                trigDifferences ? "DIFFERENT" : "EQUAL");
    FreeLibrary(library);
    return 0; // Both measurement outcomes are valid; a load/input failure returns 2.
}
