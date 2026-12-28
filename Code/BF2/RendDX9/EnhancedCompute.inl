// [CHOSEN, not recovered] dx12-enhanced: steps of the depth passes that a compute shader does faster than a full-screen draw. Part of EnhancedDepthEffects.cpp, draw thread only, inside its anonymous namespace.
//   openbf2.gfx.enhanced.compute 1     Direct3D 12 only. The picture stays the same. Whatever is missing (card, shader, zip older than the program), the pixel shaders draw as before
// The way to the card is Platform/Gfx11/EnhancedCompute.h. The shaders lie in the shader zip as text: openbf2_tiles.hlsl, openbf2_tiles_grass.hlsl, openbf2_taa_resolve.hlsl.

const char* const kTilesShader = "openbf2_tiles.hlsl";
const char* const kTilesGrassShader = "openbf2_tiles_grass.hlsl";
const char* const kResolveShader = "openbf2_taa_resolve.hlsl";
constexpr unsigned int kTileSize = 16;         // TILE in openbf2_tiles.hlsl
constexpr float kTilesFar = 85.0f;             // OBF2_BOUNCE_FADE.y in openbf2_bounce.fx

// One file of the zip with its `#include "shaders/..."` lines filled in, each file once. RaDefines.fx is left out: it is the game's own list for the effects.
bool readComputeText(const std::string& name, std::set<std::string>& seen, std::string& out)
{
    if (name == "RaDefines.fx" || !seen.insert(name).second)
        return true;
    std::string text;
    {
        ::renddx9abi::EngineStream stream;
        const std::string path = "shaders/" + name;
        const int size = stream.open(path.c_str(), 2, 0, 0) ? stream.getSize() : 0;
        text.resize(static_cast<std::size_t>((std::max)(size, 0)));
        if (size <= 0 || stream.read(&text[0], static_cast<unsigned int>(size)) != static_cast<unsigned int>(size))
            return false;
    }
    static const std::string kInclude = "#include \"shaders/";
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t end = (std::min)(text.find('\n', at), text.size());
        const std::size_t first = text.find_first_not_of(" \t", at);
        const std::size_t close = first < end && text.compare(first, kInclude.size(), kInclude) == 0 ? text.find('"', first + kInclude.size()) : std::string::npos;
        if (close == std::string::npos || close >= end)
            out.append(text, at, end - at);
        else if (!readComputeText(text.substr(first + kInclude.size(), close - first - kInclude.size()), seen, out))
            return false;
        out += '\n';
        at = end + 1;
    }
    return true;
}

// The switch is on, the card can do it, and the texts of the shaders are handed over. Reads the zip in the first frame that asks.
bool computeWanted()
{
    if (!switchedOn(::bf2gfx11::enhanced::get().compute) || g_lens.now || !::bf2gfx11::computeAvailable(static_cast<IDirect3DDevice9*>(renderDevice())))
        return false;
    static int given = 0;                      // 1 = handed over, -1 = the zip does not have them all
    if (!given)
    {
        given = 1;
        for (const char* const name : { kTilesShader, kTilesGrassShader, kResolveShader })
        {
            std::string text = "#define OBF2_SM5 1\n";
            std::set<std::string> seen;
            if (readComputeText(name, seen, text))
                ::bf2gfx11::computeGiveText(name, std::move(text));
            else
            {
                ::renddx9abi::logf("[enhanced depth] openbf2.gfx.enhanced.compute does nothing: the shader zip has no whole shaders/%s", name);
                given = -1;
                break;
            }
        }
    }
    return given > 0;
}
bool computeReadyNow(const char* name) { return ::bf2gfx11::computeReady(static_cast<IDirect3DDevice9*>(renderDevice()), name); }

// What counts in each square of 16 x 16 pixels, for the bounce light: things and clouds, distances, the first one again with the marks of the grass
EngineTexture* g_tiles[3] = { 0, 0, 0 };
void releaseTiles()
{
    for (EngineTexture*& target : g_tiles)
        if (target)
            textureReleaseRef(target);
}

struct TileThings
{
    const float* vehicles;                     // VEHICLESHADE, geom::kVehicleShadeFloats numbers
    unsigned int vehicleCount;
    const float* clouds;                       // SMOKEBALLS, 4 numbers for each cloud
    unsigned int cloudCount;
    bool         grass;                        // draw 4 of openbf2_bounce.fx looks for grass, and for nothing else
};
// Fills the squares and gives the texture for TEXLAYER7. 0 = not in this frame, the draws then ask everything in every pixel. ground = the depth without the grass, or g_texture.
EngineTexture* findTiles(const ViewValues& view, const FogValues& fog, EngineTexture* ground, const TileThings& things)
{
    static FailedWidth failedWidth;
    if ((!things.vehicleCount && !things.cloudCount && !things.grass) || !computeWanted() || !computeReadyNow(kTilesShader) || !computeReadyNow(kTilesGrassShader))
        return 0;
    const unsigned int width = (view.width + kTileSize - 1u) / kTileSize, height = (view.height + kTileSize - 1u) / kTileSize;
    if (g_tiles[0] && (g_tiles[0]->width != width || g_tiles[0]->height != height))
        releaseTiles();
    if (!g_tiles[0])
    {
        if (failedWidth.is(width))
            return 0;
        bool made = true;
        for (EngineTexture*& target : g_tiles)
        {
            target = createTarget(width, height, D3DFMT_A32B32G32R32F, D3DUSAGE_RENDERTARGET | ::bf2gfx11::kUsageComputeWrite);
            made = made && target;
        }
        failedWidth.set(made ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] squares of the picture %ux%u %s", width, height, made ? "created" : "FAILED, compute is not used for the bounce light");
        if (!made)
        {
            releaseTiles();
            return 0;
        }
    }

    struct Values { float right[4], up[4], forward[4], sun[4], size[4], count[4], vehicle[geom::kVehicleShadeFloats]; } values = {};
    struct Clouds { float ball[geom::kSmokeShades * 4]; } clouds = {};
    static_assert(sizeof(Values) == 102 * 16 && sizeof(Clouds) == 64 * 16, "cbuffer Tiles and Clouds in openbf2_tiles.hlsl");
    std::copy(fog.right, fog.right + 4, values.right);
    std::copy(fog.up, fog.up + 4, values.up);
    std::copy(fog.forward, fog.forward + 4, values.forward);
    std::copy(fog.sun, fog.sun + 4, values.sun);
    const float size[4] = { view.params[0], view.params[1], static_cast<float>(view.width), static_cast<float>(view.height) };
    std::copy(size, size + 4, values.size);
    const float count[4] = { static_cast<float>(things.vehicleCount), static_cast<float>(things.cloudCount), kTilesFar, things.grass ? 1.0f : 0.0f };
    std::copy(count, count + 4, values.count);
    std::copy(things.vehicles, things.vehicles + things.vehicleCount * 12u, values.vehicle);
    std::copy(things.clouds, things.clouds + things.cloudCount * 4u, clouds.ball);

    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    ::bf2gfx11::ComputeCall find;
    find.name = kTilesShader;
    find.read[0] = g_texture->baseTexture;
    find.read[1] = ground->baseTexture;
    find.write[0] = g_tiles[0]->baseTexture;
    find.write[1] = g_tiles[1]->baseTexture;
    find.constants[0] = &values;
    find.constantSize[0] = sizeof values;
    find.constants[1] = &clouds;
    find.constantSize[1] = sizeof clouds;
    find.groups[0] = width;                    // one group for each square
    find.groups[1] = height;
    if (!::bf2gfx11::compute(device, find))
        return 0;
    if (!things.grass)
        return g_tiles[0];
    ::bf2gfx11::ComputeCall mark;
    mark.name = kTilesGrassShader;
    mark.read[0] = g_tiles[0]->baseTexture;
    mark.read[1] = g_tiles[1]->baseTexture;
    mark.write[0] = g_tiles[2]->baseTexture;
    mark.constants[0] = &values;
    mark.constantSize[0] = offsetof(Values, vehicle);
    mark.groups[0] = (width + 7u) / 8u;
    mark.groups[1] = (height + 7u) / 8u;
    return ::bf2gfx11::compute(device, mark) ? g_tiles[2] : g_tiles[0];
}

// The step OpenBF2TaaResolve of openbf2_taa.fx. `textures` = its TEXLAYER0 to 6, `values` = ten constants of four numbers in the order of openbf2_taa_resolve.hlsl.
// Only for a finished picture of the size of the scene, and `fresh` must be made with kUsageComputeWrite. False: nothing was written.
bool computeResolve(const ViewValues& view, EngineTexture* const (&textures)[7], const float* const (&values)[10], EngineTexture* fresh)
{
    if (!computeReadyNow(kResolveShader))
        return false;
    float all[10][4];
    for (int i = 0; i < 10; ++i)
        std::copy(values[i], values[i] + 4, all[i]);
    ::bf2gfx11::ComputeCall call;
    call.name = kResolveShader;
    for (int i = 0; i < 7; ++i)
        call.read[i] = textures[i] ? textures[i]->baseTexture : 0;
    call.read[7] = call.read[1];               // the scene again: the shader reads it between its pixels too
    call.write[0] = fresh->baseTexture;
    call.constants[0] = all;
    call.constantSize[0] = sizeof all;
    call.groups[0] = (view.width + 7u) / 8u;
    call.groups[1] = (view.height + 7u) / 8u;
    return ::bf2gfx11::compute(static_cast<IDirect3DDevice9*>(renderDevice()), call);
}
