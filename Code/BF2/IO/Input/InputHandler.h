// [INFERRED] header placement for ELF FILE InputHandler.cpp.
#ifndef BF2_INPUTHANDLER_H
#define BF2_INPUTHANDLER_H
namespace dice { namespace hfe { namespace io {
class InputHandler
{
public:
    // ELF 0x0849F840: no reads, eax=0. No callers, vtable or receiver use in ELF.
    // [INFERRED] static bool: the image cannot distinguish it from an unused
    // nonstatic receiver and integer zero. No object layout or new vtable is implied.
    static bool mouse(int x, int y, unsigned char buttons);
};
} } }
#endif
