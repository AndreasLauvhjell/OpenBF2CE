// [CHOSEN, not recovered] See ModernMenuVideoFile.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>

#include "ModernMenuVideoFile.h"

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <cstring>

namespace modernmenu {
namespace {

struct MediaFoundation
{
    decltype(&::MFStartup)                   startup = nullptr;
    decltype(&::MFCreateMediaType)           createMediaType = nullptr;
    decltype(&::MFCreateAttributes)          createAttributes = nullptr;
    decltype(&::MFCreateSourceReaderFromURL) createReader = nullptr;
    bool ready = false;
};

template <class T>
void load(T& function, HMODULE module, const char* name)
{
    function = module ? reinterpret_cast<T>(GetProcAddress(module, name)) : nullptr;
}

const MediaFoundation& mediaFoundation()
{
    static const MediaFoundation instance = [] {
        MediaFoundation mf;
        const HMODULE platform = LoadLibraryA("mfplat.dll");
        const HMODULE readwrite = LoadLibraryA("mfreadwrite.dll");
        load(mf.startup, platform, "MFStartup");
        load(mf.createMediaType, platform, "MFCreateMediaType");
        load(mf.createAttributes, platform, "MFCreateAttributes");
        load(mf.createReader, readwrite, "MFCreateSourceReaderFromURL");
        if (mf.startup && mf.createMediaType && mf.createAttributes && mf.createReader)
        {
            // Fails harmlessly when the thread already has a COM mode.
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            mf.ready = SUCCEEDED(mf.startup(MF_VERSION, MFSTARTUP_LITE));
        }
        return mf;
    }();
    return instance;
}

const DWORD kVideoStream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);

} // namespace

bool VideoFile::open(const std::string& path)
{
    close();
    const MediaFoundation& mf = mediaFoundation();
    if (!mf.ready)
    {
        m_error = "Media Foundation is not available";
        return false;
    }

    wchar_t wide[MAX_PATH] = {};
    wchar_t full[MAX_PATH] = {};
    if (!MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, wide, MAX_PATH)
        || !GetFullPathNameW(wide, MAX_PATH, full, nullptr))
    {
        m_error = "bad path";
        return false;
    }

    IMFAttributes* attributes = nullptr;
    if (SUCCEEDED(mf.createAttributes(&attributes, 1)))
        attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    const HRESULT opened = mf.createReader(full, attributes, &m_reader);
    if (attributes)
        attributes->Release();
    if (FAILED(opened))
    {
        m_reader = nullptr;
        m_error = "cannot open the file";
        return false;
    }

    IMFMediaType* type = nullptr;
    bool ok = SUCCEEDED(mf.createMediaType(&type));
    if (ok)
    {
        type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        m_reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
        m_reader->SetStreamSelection(kVideoStream, TRUE);
        ok = SUCCEEDED(m_reader->SetCurrentMediaType(kVideoStream, nullptr, type));
        type->Release();
    }
    if (!ok || !readFormat() || !readNext())
    {
        close();
        m_error = "cannot decode the video";
        return false;
    }
    m_start = GetTickCount64();
    return true;
}

void VideoFile::close()
{
    if (m_pending)
        m_pending->Release();
    if (m_texture)
        m_texture->Release();
    if (m_reader)
        m_reader->Release();
    m_pending = nullptr;
    m_texture = nullptr;
    m_reader = nullptr;
    m_width = m_height = 0;
}

bool VideoFile::readFormat()
{
    IMFMediaType* type = nullptr;
    if (FAILED(m_reader->GetCurrentMediaType(kVideoStream, &type)))
        return false;
    UINT32 width = 0, height = 0;
    const bool ok = SUCCEEDED(MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &width, &height));
    UINT32 stride = 0;
    m_stride = SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))
        ? static_cast<long>(static_cast<INT32>(stride)) : static_cast<long>(width * 4);
    m_width = static_cast<int>(width);
    m_height = static_cast<int>(height);
    m_offsetX = m_offsetY = 0;
    // Codecs pad the frame (1080 lines decode as 1088); the aperture is the real picture.
    MFVideoArea area = {};
    if (ok && SUCCEEDED(type->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&area),
                                      sizeof(area), nullptr))
        && area.Area.cx > 0 && area.Area.cy > 0
        && area.OffsetX.value + area.Area.cx <= static_cast<int>(width)
        && area.OffsetY.value + area.Area.cy <= static_cast<int>(height))
    {
        m_offsetX = area.OffsetX.value;
        m_offsetY = area.OffsetY.value;
        m_width = area.Area.cx;
        m_height = area.Area.cy;
    }
    type->Release();
    return ok && m_width > 0 && m_height > 0;
}

// Fills m_pending; restarts the movie at its end.
bool VideoFile::readNext()
{
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        DWORD stream = 0, flags = 0;
        LONGLONG time = 0;
        IMFSample* sample = nullptr;
        if (FAILED(m_reader->ReadSample(kVideoStream, 0, &stream, &flags, &time, &sample)))
            return false;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)
            readFormat();
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
        {
            if (sample)
                sample->Release();
            PROPVARIANT position;
            PropVariantInit(&position);
            position.vt = VT_I8;
            position.hVal.QuadPart = 0;
            if (FAILED(m_reader->SetCurrentPosition(GUID_NULL, position)))
                return false;
            m_start = GetTickCount64();
            continue;
        }
        if (sample)
        {
            m_pending = sample;
            m_pendingTime = time;
            return true;
        }
    }
    return false;
}

void VideoFile::upload(IDirect3DDevice9* device)
{
    if (m_texture)
    {
        D3DSURFACE_DESC desc = {};
        m_texture->GetLevelDesc(0, &desc);
        if (static_cast<int>(desc.Width) != m_width || static_cast<int>(desc.Height) != m_height)
        {
            m_texture->Release();
            m_texture = nullptr;
        }
    }
    if (!m_texture && FAILED(device->CreateTexture(m_width, m_height, 1, 0, D3DFMT_X8R8G8B8,
                                                   D3DPOOL_MANAGED, &m_texture, nullptr)))
    {
        m_texture = nullptr;
        return;
    }

    IMFMediaBuffer* buffer = nullptr;
    if (FAILED(m_pending->ConvertToContiguousBuffer(&buffer)))
        return;
    BYTE* data = nullptr;
    DWORD length = 0;
    LONG pitch = m_stride;
    IMF2DBuffer* planar = nullptr;
    const bool locked2d = SUCCEEDED(buffer->QueryInterface(IID_PPV_ARGS(&planar)))
        && SUCCEEDED(planar->Lock2D(&data, &pitch));
    bool locked = false;
    if (!locked2d && SUCCEEDED(buffer->Lock(&data, nullptr, &length)))
    {
        locked = true;
        const size_t size = static_cast<size_t>(pitch < 0 ? -pitch : pitch);
        if (!size || length < size * (m_offsetY + m_height))
            data = nullptr;
        else if (pitch < 0)
            data += size * (length / size - 1);        // bottom-up: start at the top line
    }
    D3DLOCKED_RECT target = {};
    if ((locked2d || locked) && data && SUCCEEDED(m_texture->LockRect(0, &target, nullptr, 0)))
    {
        const BYTE* source = data + static_cast<ptrdiff_t>(pitch) * m_offsetY + m_offsetX * 4;
        for (int y = 0; y < m_height; ++y)
            std::memcpy(static_cast<BYTE*>(target.pBits) + y * target.Pitch,
                        source + static_cast<ptrdiff_t>(pitch) * y, static_cast<size_t>(m_width) * 4);
        m_texture->UnlockRect(0);
    }
    if (locked2d)
        planar->Unlock2D();
    if (locked)
        buffer->Unlock();
    if (planar)
        planar->Release();
    buffer->Release();
}

IDirect3DTexture9* VideoFile::frame(IDirect3DDevice9* device)
{
    if (!m_reader)
        return nullptr;
    const unsigned long long now = GetTickCount64();
    // After a pause (a round was played) continue from here instead of catching up.
    if (m_pending && static_cast<long long>(now - m_start) * 10000 - m_pendingTime > 5000000)
        m_start = now - static_cast<unsigned long long>(m_pendingTime / 10000);
    if (m_pending && (!m_texture || static_cast<long long>(now - m_start) * 10000 >= m_pendingTime))
    {
        upload(device);
        m_pending->Release();
        m_pending = nullptr;
        readNext();
    }
    return m_texture;
}

} // namespace modernmenu
