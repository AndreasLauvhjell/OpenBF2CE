// [INFERRED] source placement beside the attested IProjectileObject header.
#include "IProjectileObject.h"

namespace dice { namespace hfe { namespace world {
// ELF 0x08329520 / 0x08329540: vptr and a null control block.
IProjectileObject::IProjectileObject() : m_weakControl(0) {}

// ELF 0x08329560 / 0x083295A0 / 0x083295E0: invalidate handles before dropping ownership.
IProjectileObject::~IProjectileObject()
{
    WeakPtr<IProjectileObject>::Ctrl* control = m_weakControl;
    if (control)
    {
        control->target = 0;
        if (--control->refCount == 0)
            ::operator delete(control);
    }
}

// ELF 0x08329630: retain an existing block or create the owner's reference first.
WeakPtr<IProjectileObject> IProjectileObject::getWeakPtr()
{
    if (!m_weakControl)
    {
        m_weakControl = static_cast<WeakPtr<IProjectileObject>::Ctrl*>(
            ::operator new(sizeof(WeakPtr<IProjectileObject>::Ctrl)));
        m_weakControl->refCount = 1;
        m_weakControl->target = this;
    }
    WeakPtr<IProjectileObject> result;
    result.m_ctrl = m_weakControl;
    ++m_weakControl->refCount;
    return result;
}
} } }
