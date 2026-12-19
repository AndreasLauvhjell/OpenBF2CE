// [CHOSEN, not recovered] Looping background video from a file, decoded with Windows Media Foundation.
// Video only; the menu music comes from the engine. Media Foundation is loaded at run time, so the
// client still starts on a Windows edition without it.
#ifndef MENU_MODERN_VIDEOFILE_H
#define MENU_MODERN_VIDEOFILE_H

#include <d3d9.h>

#include <string>

struct IMFSourceReader;
struct IMFSample;

namespace modernmenu {

class VideoFile
{
public:
    VideoFile() {}
    ~VideoFile() { close(); }
    VideoFile(const VideoFile&) = delete;
    VideoFile& operator=(const VideoFile&) = delete;

    // False when the file is missing or cannot be decoded (the reason is in error()).
    bool open(const std::string& path);
    void close();

    // The frame to show now, or null before the first frame. Call once per drawn frame.
    IDirect3DTexture9* frame(IDirect3DDevice9* device);
    int width() const { return m_width; }
    int height() const { return m_height; }
    const std::string& error() const { return m_error; }

private:
    bool readFormat();
    bool readNext();
    void upload(IDirect3DDevice9* device);

    IMFSourceReader*   m_reader = nullptr;
    IMFSample*         m_pending = nullptr;
    IDirect3DTexture9* m_texture = nullptr;
    long long          m_pendingTime = 0;       // 100 ns units
    unsigned long long m_start = 0;             // GetTickCount64 value of movie time 0
    int                m_width = 0;
    int                m_height = 0;
    int                m_offsetX = 0;           // top left of the picture inside the decoded frame
    int                m_offsetY = 0;
    long               m_stride = 0;
    std::string        m_error;
};

} // namespace modernmenu

#endif
