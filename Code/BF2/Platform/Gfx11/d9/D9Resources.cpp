// [CHOSEN, not recovered] DX11 renderer: textures, surfaces and buffers of the D3D9 shaped layer.
#include "D9Device.h"
#include "../../../Core/DepthMode.h"   // BF2_DX_REVDEPTH
#include "../../Gfx/BlockFormats.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>

namespace bf2d9 {

using bf2rhi::Format;

const FormatMap* findFormat(D3DFORMAT format)
{
    static const FormatMap kFormats[] = {
        { D3DFMT_A8R8G8B8, Format::BGRA8, 4, false, Convert::None },
        { D3DFMT_X8R8G8B8, Format::BGRX8, 4, false, Convert::None },
        { D3DFMT_A8B8G8R8, Format::RGBA8, 4, false, Convert::None },
        { D3DFMT_X8B8G8R8, Format::RGBA8, 4, false, Convert::A8B8G8R8X },
        { D3DFMT_R8G8B8, Format::BGRX8, 3, false, Convert::R8G8B8 },
        { D3DFMT_R5G6B5, Format::B5G6R5, 2, false, Convert::None },
        { D3DFMT_A1R5G5B5, Format::BGR5A1, 2, false, Convert::None },
        { D3DFMT_X1R5G5B5, Format::BGR5A1, 2, false, Convert::X1R5G5B5 },
        { D3DFMT_A4R4G4B4, Format::BGRA4, 2, false, Convert::None },
        { D3DFMT_X4R4G4B4, Format::BGRA4, 2, false, Convert::X4R4G4B4 },
        { D3DFMT_L8, Format::BGRA8, 1, false, Convert::L8 },       // D3D9 reads (L, L, L, 1)
        { D3DFMT_A8L8, Format::BGRA8, 2, false, Convert::A8L8 },   // (L, L, L, A)
        { D3DFMT_A8, Format::A8, 1, false, Convert::None },
        { D3DFMT_L16, Format::R16, 2, false, Convert::None },      // replicated by the shader if ever needed
        { D3DFMT_G16R16, Format::RG16, 4, false, Convert::None },
        { D3DFMT_A16B16G16R16, Format::RGBA16, 8, false, Convert::None },
        { D3DFMT_R16F, Format::R16F, 2, false, Convert::None },
        { D3DFMT_G16R16F, Format::RG16F, 4, false, Convert::None },
        { D3DFMT_A16B16G16R16F, Format::RGBA16F, 8, false, Convert::None },
        { D3DFMT_R32F, Format::R32F, 4, false, Convert::None },
        { D3DFMT_G32R32F, Format::RG32F, 8, false, Convert::None },
        { D3DFMT_A32B32G32R32F, Format::RGBA32F, 16, false, Convert::None },
        { D3DFMT_V8U8, Format::RG8Snorm, 2, false, Convert::None },
        { D3DFMT_Q8W8V8U8, Format::RGBA8Snorm, 4, false, Convert::None },
        { D3DFMT_DXT1, Format::BC1, 8, true, Convert::None },
        { D3DFMT_DXT2, Format::BC2, 16, true, Convert::None },
        { D3DFMT_DXT3, Format::BC2, 16, true, Convert::None },
        { D3DFMT_DXT4, Format::BC3, 16, true, Convert::None },
        { D3DFMT_DXT5, Format::BC3, 16, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC4), Format::BC4, 8, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC4Signed), Format::BC4Snorm, 8, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC5), Format::BC5, 16, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC5Signed), Format::BC5Snorm, 16, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC6H), Format::BC6HU, 16, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC6HSigned), Format::BC6HS, 16, true, Convert::None },
        { static_cast<D3DFORMAT>(bf2blocks::BC7), Format::BC7, 16, true, Convert::None },
        { D3DFMT_D16, Format::D16, 2, false, Convert::None },
        { D3DFMT_D16_LOCKABLE, Format::D16, 2, false, Convert::None },
        { D3DFMT_D24S8, Format::D24S8, 4, false, Convert::None },
        { D3DFMT_D24X8, Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '2', '4')), Format::D24S8, 4, false, Convert::None },
        { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '1', '6')), Format::D16, 2, false, Convert::None },
        { D3DFMT_D32, Format::D32F, 4, false, Convert::None },
        { D3DFMT_D32F_LOCKABLE, Format::D32F, 4, false, Convert::None },
    };
    for (const FormatMap& f : kFormats)
        if (f.d3d == format) {
            // BF2_DX_REVDEPTH: the world depth surfaces (D24S8, INTZ, DF24) hold reversed float depth with stencil; D24X8 (shadow maps) and D16 keep their own depth.
            if (bf2depth::reversed() && f.rhi == Format::D24S8 && format != D3DFMT_D24X8) {
                static const FormatMap kInZ = { D3DFMT_D24S8, Format::D32FS8, 8, false, Convert::None };
                static const FormatMap kInZIntz = { static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')), Format::D32FS8, 8, false, Convert::None };
                static const FormatMap kInZDf24 = { static_cast<D3DFORMAT>(MAKEFOURCC('D', 'F', '2', '4')), Format::D32FS8, 8, false, Convert::None };
                return format == D3DFMT_D24S8 ? &kInZ : format == static_cast<D3DFORMAT>(MAKEFOURCC('I', 'N', 'T', 'Z')) ? &kInZIntz : &kInZDf24;
            }
            return &f;
        }
    return nullptr;
}

uint32_t rowBytes(const FormatMap& f, uint32_t width) { return (f.block ? (width + 3) / 4 : width) * f.bytes; }
uint32_t rowCount(const FormatMap& f, uint32_t height) { return f.block ? (height + 3) / 4 : height; }

namespace {

// Bytes per pixel of the uploaded data.
uint32_t uploadBytes(const FormatMap& f)
{
    switch (f.convert) {
    case Convert::L8:
    case Convert::A8L8:
    case Convert::R8G8B8: return 4;
    default: return f.bytes;
    }
}

void convertRow(Convert c, const uint8_t* source, uint8_t* out, uint32_t width)
{
    for (uint32_t x = 0; x < width; ++x) {
        switch (c) {
        case Convert::L8:
            out[0] = out[1] = out[2] = source[x];
            out[3] = 255;
            out += 4;
            break;
        case Convert::A8L8:
            out[0] = out[1] = out[2] = source[x * 2];
            out[3] = source[x * 2 + 1];
            out += 4;
            break;
        case Convert::R8G8B8:
            std::memcpy(out, source + x * 3, 3);
            out[3] = 255;
            out += 4;
            break;
        case Convert::X1R5G5B5:
            out[0] = source[x * 2];
            out[1] = source[x * 2 + 1] | 0x80;
            out += 2;
            break;
        case Convert::X4R4G4B4:
            out[0] = source[x * 2];
            out[1] = source[x * 2 + 1] | 0xF0;
            out += 2;
            break;
        case Convert::A8B8G8R8X:
            std::memcpy(out, source + x * 4, 3);
            out[3] = 255;
            out += 4;
            break;
        default: break;
        }
    }
}

// Where a resource write is recorded. Normally the device's own list (a context's list on a context thread). On the owner thread, while ordered contexts are open and none of them
// bound the resource, the write goes into a job of its own in front of the open places, so that no context job reads the resource before the write (openbf2.mt.drawContexts 3).
// A resource that an open context did bind keeps the owner's order: the context job, which comes first, sees the old contents, as the engine order says.
// Dynamic buffers with discard follow the same rule; render targets, StretchRect and clears are draws of the owner and always keep the owner's order.
class UploadSink {
public:
    UploadSink(Device& device, const CtxStamp& stamp)
        : device_(device), early_(&device.active() == &device && device.uploadsGoEarly(stamp)) {}
    ~UploadSink() { if (early_) device_.queueEarly(local_); }
    UploadSink(const UploadSink&) = delete;
    UploadSink& operator=(const UploadSink&) = delete;
    bf2rhi::CommandList& list() { return early_ ? local_ : device_.active().commands(); }
private:
    Device& device_;
    const bool early_;
    bf2rhi::CommandList local_;
};

// [TEMP] BF2_DX_UPLOADLOG=<frames>: every so many frames the ten resources that copied the most bytes through Unlock, with their size. Finds buffers that are written whole every frame.
// [RETIRE-WHEN: uploads-measured] the per-frame uploads of the game are known and the large ones are gone.
void uploadSeen(Device& device, const void* resource, const char* kind, unsigned a, unsigned b, size_t bytes)
{
    static const unsigned every = []() { const char* const text = std::getenv("BF2_DX_UPLOADLOG"); return text ? static_cast<unsigned>(std::atoi(text)) : 0u; }();
    if (!every) return;
    struct Row { const char* kind; unsigned a, b, count; size_t bytes; };
    static std::mutex lock;
    static std::map<const void*, Row> rows;
    static uint64_t from = 0;
    std::lock_guard<std::mutex> guard(lock);
    const uint64_t now = device.frameCount();
    if (now >= from + every) {
        std::vector<Row> sorted;
        size_t all = 0;
        for (const auto& r : rows) { sorted.push_back(r.second); all += r.second.bytes; }
        std::sort(sorted.begin(), sorted.end(), [](const Row& x, const Row& y) { return x.bytes > y.bytes; });
        const double frames = static_cast<double>(now - from);
        if (from) log("[TEMP upload] %.0f frames, %.1f KB per frame in %u resources", frames, all / 1024.0 / frames, unsigned(sorted.size()));
        for (size_t i = 0; from && i < sorted.size() && i < 10; ++i)
            log("[TEMP upload]   %s %u x %u: %.1f KB and %.2f writes per frame", sorted[i].kind, sorted[i].a, sorted[i].b, sorted[i].bytes / 1024.0 / frames, sorted[i].count / frames);
        rows.clear();
        from = now;
    }
    Row& row = rows[resource];
    row.kind = kind; row.a = a; row.b = b; ++row.count; row.bytes += bytes;
}

} // namespace

void Image::memoryFor(uint32_t sub)
{
    Level& l = data[sub];
    if (!l.memory.empty()) return;
    l.memory.resize(static_cast<size_t>(l.slice) * l.depth);
}

void Image::contents(uint32_t sub)
{
    touched = device->frameCount();
    if (!data[sub].dropped) { memoryFor(sub); return; }
    keepCopy = true;
    data[sub].dropped = false;
    if (download(sub)) return;
    memoryFor(sub);
    log("BF2_DX_DROPCOPY: level %u of a %ux%u texture could not be read back; it is empty now", unsigned(sub), unsigned(data[0].width), unsigned(data[0].height));
}

void Image::upload(uint32_t sub, const RECT* rect)
{
    if (!texture || data[sub].memory.empty()) return;
    const Level& l = data[sub];
    const FormatMap& f = *format;
    RECT r = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    if (rect) r = *rect;
    if (f.block) {
        r.left &= ~3;
        r.top &= ~3;
        r.right = std::min<LONG>(l.width, (r.right + 3) & ~3);
        r.bottom = std::min<LONG>(l.height, (r.bottom + 3) & ~3);
    }
    if (r.right <= r.left || r.bottom <= r.top) return;
    if (sub < 64) uploadedMask |= 1ull << sub;
    const uint32_t width = r.right - r.left, height = r.bottom - r.top;
    const uint32_t columns = rowBytes(f, width), rows = rowCount(f, height);
    const size_t skip = static_cast<size_t>(f.block ? r.top / 4 : r.top) * l.pitch +
                        static_cast<size_t>(f.block ? r.left / 4 : r.left) * f.bytes;
    const uint32_t pitch = f.convert == Convert::None ? columns : width * uploadBytes(f);
    std::vector<uint8_t> packed(static_cast<size_t>(pitch) * rows * l.depth);
    for (uint32_t z = 0; z < l.depth; ++z) {
        for (uint32_t y = 0; y < rows; ++y) {
            const uint8_t* source = l.memory.data() + static_cast<size_t>(z) * l.slice + skip +
                                    static_cast<size_t>(y) * l.pitch;
            uint8_t* out = packed.data() + (static_cast<size_t>(z) * rows + y) * pitch;
            if (f.convert == Convert::None) std::memcpy(out, source, columns);
            else convertRow(f.convert, source, out, width);
        }
    }
    if (faces == 6 && std::getenv("BF2_DX_CUBELOG")) // [TEMP] cube uploads
        std::fprintf(stderr, "[TEMP cube] fmt %u edge %u face %u level %u rect %ldx%ld first bytes %02x %02x %02x %02x\n", unsigned(d3dFormat),
                     unsigned(data[0].width), unsigned(sub / levels), unsigned(sub % levels), long(width), long(height),
                     l.memory[0], l.memory[1], l.memory[2], l.memory[3]);
    bf2rhi::Region region;
    region.face = sub / levels;
    region.level = sub % levels;
    region.x = r.left;
    region.y = r.top;
    region.width = width;
    region.height = height;
    region.depth = l.depth;
    uploadSeen(*device, this, "texture", data[0].width, data[0].height, packed.size());
    UploadSink sink(*device, ctxStamp);
    sink.list().updateTexture(texture, region, packed.data(), pitch, pitch * rows,
                              static_cast<uint32_t>(packed.size()));
}

bool Image::download(uint32_t sub)
{
    if (!texture || format->convert != Convert::None || data[sub].depth > 1) return false;
    if (Device::boundContext()) { Device::refuseInContext("texture read-back"); return false; }
    device->flush("texture read-back");
    device->syncGpu();
    std::vector<uint8_t> pixels;
    {   // the queue is empty after syncGpu(); the lock keeps the submit thread out of the context while it is read
        std::lock_guard<std::mutex> gpu(device->gpuMutex());
        if (!device->gpu().readTexture(texture, sub % levels, sub / levels, pixels)) return false;
    }
    memoryFor(sub);
    Level& l = data[sub];
    const uint32_t columns = rowBytes(*format, l.width), rows = rowCount(*format, l.height);
    for (uint32_t y = 0; y < rows && static_cast<size_t>(y + 1) * columns <= pixels.size(); ++y)
        std::memcpy(l.memory.data() + static_cast<size_t>(y) * l.pitch,
                    pixels.data() + static_cast<size_t>(y) * columns, columns);
    return true;
}

HRESULT Image::lock(uint32_t face, uint32_t level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out || face >= faces || level >= levels || locked) return D3DERR_INVALIDCALL;
    const uint32_t sub = face * levels + level;
    Level& l = data[sub];
    const bool fresh = l.memory.empty();
    if (l.dropped && (flags & D3DLOCK_DISCARD) && !rect) { l.dropped = false; keepCopy = true; }   // everything is written anew
    contents(sub);
    // memory kept from earlier locks is current unless the GPU writes this image
    const bool written = (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) != 0;
    if ((written || (fresh && texture)) && !(flags & D3DLOCK_DISCARD) && written) download(sub);
    lockRect = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    if (rect) lockRect = *rect;
    lockSub = sub;
    lockFlags = flags;
    locked = true;
    out->Pitch = l.pitch;
    out->pBits = l.memory.data() +
                 static_cast<size_t>(format->block ? lockRect.top / 4 : lockRect.top) * l.pitch +
                 static_cast<size_t>(format->block ? lockRect.left / 4 : lockRect.left) * format->bytes;
    return D3D_OK;
}

HRESULT Image::unlock(uint32_t face, uint32_t level)
{
    D9_SHARED_LOCK();
    if (!locked || lockSub != face * levels + level) return D3DERR_INVALIDCALL;
    locked = false;
    if (!(lockFlags & D3DLOCK_READONLY)) { upload(lockSub, &lockRect); device->handOverUploads(); }
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ surfaces

namespace {

void describe(const Image& image, uint32_t level, D3DRESOURCETYPE type, D3DSURFACE_DESC* out)
{
    const Level& l = image.data[level];
    out->Format = image.d3dFormat;
    out->Type = type;
    out->Usage = image.usage;
    out->Pool = image.pool;
    out->MultiSampleType = D3DMULTISAMPLE_NONE;
    out->MultiSampleQuality = 0;
    out->Width = l.width;
    out->Height = l.height;
}

HRESULT surfaceOf(BaseTexture& base, IUnknown* owner, uint32_t face, uint32_t level, IDirect3DSurface9** out)
{
    Image& image = *base.image;
    if (!out || face >= image.faces || level >= image.levels) return D3DERR_INVALIDCALL;
    const size_t at = static_cast<size_t>(face) * image.levels + level;
    // GetSurfaceLevel is called from job threads too: the lazily created surface objects need one narrow lock (two threads could both create and one would free
    // the object the other returned).
    static std::mutex surfaceMutex;
    std::lock_guard<std::mutex> surfaceLock(surfaceMutex);
    if (base.surfaces.size() <= at) base.surfaces.resize(static_cast<size_t>(image.faces) * image.levels);
    if (!base.surfaces[at]) base.surfaces[at].reset(new Surface(base.image, face, level, owner));
    base.surfaces[at]->AddRef();
    *out = base.surfaces[at].get();
    return D3D_OK;
}

template<class T> HRESULT deviceOf(T* device, IDirect3DDevice9** out)
{
    if (!out) return D3DERR_INVALIDCALL;
    device->AddRef();
    *out = device;
    return D3D_OK;
}

} // namespace

HRESULT Surface::GetDevice(IDirect3DDevice9** out) { return deviceOf(image->device, out); }

HRESULT Surface::GetDesc(D3DSURFACE_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    describe(*image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

BaseTexture* fromInterface(IDirect3DBaseTexture9* texture)
{
    if (!texture) return nullptr;
    switch (texture->GetType()) {
    case D3DRTYPE_TEXTURE: return &static_cast<Texture*>(static_cast<IDirect3DTexture9*>(texture))->base;
    case D3DRTYPE_CUBETEXTURE: return &static_cast<CubeTexture*>(static_cast<IDirect3DCubeTexture9*>(texture))->base;
    case D3DRTYPE_VOLUMETEXTURE:
        return &static_cast<VolumeTexture*>(static_cast<IDirect3DVolumeTexture9*>(texture))->base;
    default: return nullptr;
    }
}

HRESULT Texture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }
HRESULT CubeTexture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }
HRESULT VolumeTexture::GetDevice(IDirect3DDevice9** out) { return deviceOf(base.image->device, out); }

HRESULT Texture::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    describe(*base.image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

HRESULT Texture::GetSurfaceLevel(UINT level, IDirect3DSurface9** out) { return surfaceOf(base, this, 0, level, out); }

HRESULT CubeTexture::GetLevelDesc(UINT level, D3DSURFACE_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    describe(*base.image, level, D3DRTYPE_SURFACE, out);
    return D3D_OK;
}

HRESULT CubeTexture::GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out)
{
    return surfaceOf(base, this, face, level, out);
}

HRESULT VolumeTexture::GetLevelDesc(UINT level, D3DVOLUME_DESC* out)
{
    if (!out || level >= base.image->levels) return D3DERR_INVALIDCALL;
    const Level& l = base.image->data[level];
    out->Format = base.image->d3dFormat;
    out->Type = D3DRTYPE_VOLUME;
    out->Usage = base.image->usage;
    out->Pool = base.image->pool;
    out->Width = l.width;
    out->Height = l.height;
    out->Depth = l.depth;
    return D3D_OK;
}

HRESULT VolumeTexture::LockBox(UINT level, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT rect;
    const HRESULT hr = base.image->lock(0, level, &rect, nullptr, flags);
    if (FAILED(hr)) return hr;
    const Level& l = base.image->data[level];
    out->RowPitch = l.pitch;
    out->SlicePitch = l.slice;
    out->pBits = static_cast<uint8_t*>(rect.pBits);
    if (box) {
        const FormatMap& f = *base.image->format;
        out->pBits = static_cast<uint8_t*>(rect.pBits) + static_cast<size_t>(box->Front) * l.slice +
                     static_cast<size_t>(f.block ? box->Top / 4 : box->Top) * l.pitch +
                     static_cast<size_t>(f.block ? box->Left / 4 : box->Left) * f.bytes;
    }
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ buffers

bool lockPlaceOn()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_LOCKPLACE"); return e && e[0] == '1'; }();
    return on;
}

namespace {
std::atomic<uint64_t> g_placeBytes{ 0 };          // all chunks of all rings
constexpr uint64_t kPlaceLimit = 256ull << 20;
constexpr size_t kPlaceChunks = 8;                // of one ring
}

PlaceRing::~PlaceRing()
{
    uint64_t bytes = now.size;
    for (const Chunk& c : idle) bytes += c.size;
    g_placeBytes.fetch_sub(bytes, std::memory_order_relaxed);
}

bool PlaceRing::take(Device& owner, bf2rhi::BufferKind kind, uint32_t size, uint32_t chunk)
{
    const uint32_t next = (base + used + 255u) & ~255u;
    if (now.buffer && next <= now.size && now.size - next >= size) {
        base = next;
        used = 0;
        return true;
    }
    Chunk fresh;
    if (!idle.empty() && idle.front().size >= size && idle.front().frame <= owner.framesDone()) {
        fresh = std::move(idle.front());
        idle.erase(idle.begin());
    } else {
        chunk = std::max((chunk + 65535u) & ~65535u, size);
        if (idle.size() + 1 >= kPlaceChunks || g_placeBytes.load(std::memory_order_relaxed) + chunk > kPlaceLimit) return false;
        fresh.buffer = owner.gpu().createHostBuffer(kind, chunk, fresh.cpu);
        if (!fresh.buffer) return false;
        fresh.size = chunk;
        g_placeBytes.fetch_add(chunk, std::memory_order_relaxed);
    }
    if (now.buffer) {
        now.frame = owner.frameOpen();
        idle.push_back(std::move(now));
    }
    now = std::move(fresh);
    base = used = 0;
    return true;
}

void BufferData::allowPlaces()
{
    canPlace = true;
    views.reset(new View[kContextSlots + 2]);
}

BufferData::View& BufferData::view(Device& on)
{
    const uint32_t at = on.viewIndex();
    View& v = views[at];
    const uint64_t epoch = on.viewEpoch();
    if (v.epoch != epoch || at > kContextSlots) {   // the first use in this recording (the owner: in this frame)
        while (placeLock.test_and_set(std::memory_order_acquire)) YieldProcessor();
        v = newest;
        placeLock.clear(std::memory_order_release);
        v.epoch = epoch;
    }
    return v;
}

// A new place for the whole buffer. keep: with the contents so far (draws recorded before still read the old place).
void BufferData::placeAt(View& v, uint32_t size, bool keep)
{
    const uint8_t* const old = keep && v.placed ? v.cpu : nullptr;
    const uint32_t kept = old ? v.used : 0;
    v.placed = ring.take(*device, buffer->kind, size, size <= (1u << 20) ? size * 4 : size * 2);
    if (kept) std::memcpy(v.placed ? ring.at() : memory.data(), old, kept);   // a full chunk is in ring.idle and stays as it is for this frame
    v.used = v.placed ? kept : 0;
    v.buffer = v.placed ? ring.now.buffer : nullptr;
    v.cpu = v.placed ? ring.at() : nullptr;
    v.base = ring.base;
    if (v.placed) ring.used = kept;
    while (placeLock.test_and_set(std::memory_order_acquire)) YieldProcessor();
    newest = v;
    placeLock.clear(std::memory_order_release);
}

HRESULT BufferData::lock(UINT offset, UINT size, void** out, DWORD flags)
{
    D9_SHARED_LOCK();
    if (!out || offset > memory.size()) return D3DERR_INVALIDCALL;
    if (!size) size = static_cast<UINT>(memory.size()) - offset;
    if (static_cast<size_t>(offset) + size > memory.size()) return D3DERR_INVALIDCALL;
    // nested locks upload the union at the last unlock
    if (!locks) {
        lockOffset = offset;
        lockSize = size;
        lockFlags = flags;
        if (canPlace && !(flags & D3DLOCK_READONLY)) {
            View& v = view(device->active());
            const bool first = !v.placed && !generation;   // never written: nothing to keep, whatever the flags say
            const bool last = v.placed && v.buffer == ring.now.buffer && v.base == ring.base;   // only the last place of the ring may still grow
            if (first || (flags & D3DLOCK_DISCARD) || (v.placed && (!(flags & D3DLOCK_NOOVERWRITE) || !last))) {
                const bool keep = !first && !(flags & D3DLOCK_DISCARD);
                placeAt(v, static_cast<uint32_t>(memory.size()), keep);
                if (keep && !v.placed) { lockOffset = 0; lockSize = static_cast<uint32_t>(memory.size()); lockFlags |= D3DLOCK_DISCARD; }
            }
        }
    } else {
        const uint32_t end = std::max(lockOffset + lockSize, offset + size);
        lockOffset = std::min(lockOffset, offset);
        lockSize = end - lockOffset;
    }
    ++locks;
    *out = const_cast<uint8_t*>(bytes(device->active())) + offset;
    return D3D_OK;
}

void BufferData::lockUsed(UINT size)
{
    D9_SHARED_LOCK();
    if (!size && (lockFlags & D3DLOCK_DISCARD)) size = 4;   // the discard itself counts: a later no-overwrite lock relies on the fresh memory
    if (locks == 1 && size < lockSize) lockSize = size;
}

HRESULT BufferData::unlock()
{
    D9_SHARED_LOCK();
    if (!locks) return D3DERR_INVALIDCALL;
    if (--locks) return D3D_OK;
    if ((lockFlags & D3DLOCK_READONLY) || !lockSize) return D3D_OK;
    ++generation;
    if (canPlace) {
        View& v = view(device->active());
        if (v.placed) {
            v.used = std::max(v.used, lockOffset + lockSize);
            if (v.buffer == ring.now.buffer && v.base == ring.base) ring.used = std::max(ring.used, v.used);
            while (placeLock.test_and_set(std::memory_order_acquire)) YieldProcessor();
            if (newest.buffer == v.buffer && newest.base == v.base) newest.used = std::max(newest.used, v.used);
            placeLock.clear(std::memory_order_release);
            return D3D_OK;
        }
    }
    uploadSeen(*device, this, (usage & D3DUSAGE_DYNAMIC) ? "dynamic buffer" : "buffer", static_cast<unsigned>(memory.size()), 1u, lockSize);
    {
        UploadSink sink(*device, ctxStamp);
        if (usage & D3DUSAGE_DYNAMIC) {
            // D3D11 keeps the contents only with no-overwrite; a discard makes everything outside undefined, as in D3D9.
            sink.list().updateBuffer(buffer, lockOffset, memory.data() + lockOffset, lockSize,
                                     (lockFlags & D3DLOCK_DISCARD) != 0);
        } else {
            sink.list().updateBuffer(buffer, lockOffset, memory.data() + lockOffset, lockSize, false);
        }
    }
    device->handOverUploads();
    return D3D_OK;
}

HRESULT VertexBuffer::GetDevice(IDirect3DDevice9** out) { return deviceOf(data.device, out); }
HRESULT IndexBuffer::GetDevice(IDirect3DDevice9** out) { return deviceOf(data.device, out); }

HRESULT VertexBuffer::GetDesc(D3DVERTEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = { D3DFMT_VERTEXDATA, D3DRTYPE_VERTEXBUFFER, data.usage, data.pool,
             static_cast<UINT>(data.memory.size()), fvf };
    return D3D_OK;
}

HRESULT IndexBuffer::GetDesc(D3DINDEXBUFFER_DESC* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    *out = { format, D3DRTYPE_INDEXBUFFER, data.usage, data.pool, static_cast<UINT>(data.memory.size()) };
    return D3D_OK;
}

} // namespace bf2d9
