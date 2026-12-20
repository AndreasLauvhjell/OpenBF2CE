// [INFERRED] interface name and path. BF2.exe 68CF71 uses the renderer's text queue.
#ifndef GEOMMISC_IDEBUGTEXTDRAWER_H
#define GEOMMISC_IDEBUGTEXTDRAWER_H
#include "../Core/IBase.h"
#include <string>
namespace dice { namespace hfe { namespace geom {
// Functional prefix of the six-slot renderer table; no virtual destructor.
class IDebugTextDrawer : public IBase
{
public:
    virtual void drawText(int x, int y, const std::string& text) = 0; // +10, renderer 10097820
};
} } }
#endif
