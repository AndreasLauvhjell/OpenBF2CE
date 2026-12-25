// [CHOSEN, not recovered] A small picture of the depth of the world for the processor (openbf2.gfx.hideCovered, Geom/HiddenObjects.h). DX11 and DX12.
//
// The graphics card makes it from its depth buffer: 128 squares across, and for each square the nearest and the farthest depth in it. The copy comes back some frames later;
// nobody waits for it. What it says is only right for the camera of its own frame, so that camera comes back with it.
#pragma once
#include <memory>
#include <vector>

struct IDirect3DDevice9;

namespace bf2gfx11 {

struct DepthPicture {
    unsigned across = 0, down = 0;
    unsigned serial = 0;               // what the caller gave
    long long asked = 0;               // steady clock, nanoseconds: when it was recorded
    float worldToClip[16] = {};        // row vectors, as D3D9
    std::vector<float> depths;         // two for each square, row by row from the top: nearest, farthest. 0 = near plane, 1 = far plane, whatever the depth buffer holds
};

// Draw thread, with the depth buffer of the world bound, outside any context: records the draw that makes the picture. At most one in 4 ms, and only while an older one is not still on its way in all
// places. False: not now, or not possible (the log says so once: a multisampled depth buffer in DX11).
bool askDepthPicture(IDirect3DDevice9* owner, const float worldToClip[16], unsigned serial);
// Any thread: the newest picture that has come back. Empty: none yet.
std::shared_ptr<const DepthPicture> newestDepthPicture();
void forgetDepthPictures();            // draw thread: the switch is off, or the device is reset

} // namespace bf2gfx11
