// Built like the portable D3DX files: D9D3dxNames.h is force-included, so every name below is the portable one.
#include "d9testd3dx.h"
#include <cstring>

const std::vector<std::pair<const char*, void*>>& portableD3dx()
{
#define ENTRY(name) { "D3DX" #name, reinterpret_cast<void*>(&D3DX##name) } // ## stops nothing: D3DX##name is renamed
    static const std::vector<std::pair<const char*, void*>> table = {
        ENTRY(CreateTextureFromFileInMemoryEx),
        ENTRY(CreateTextureFromFileExA),
        ENTRY(LoadSurfaceFromSurface),
        ENTRY(LoadSurfaceFromMemory),
        ENTRY(FilterTexture),
        ENTRY(FillTexture),
        ENTRY(CreateSphere),
        ENTRY(CreateBox),
        ENTRY(CreateCylinder),
        ENTRY(CreatePolygon),
        ENTRY(CreateTorus),
        ENTRY(ComputeNormals),
        ENTRY(CreateLine),
        ENTRY(SaveTextureToFileA),
        ENTRY(SaveSurfaceToFileA),
        ENTRY(GetImageInfoFromFileInMemory),
        ENTRY(CreateRenderToSurface),
    };
    return table;
}
