// Reference-count helpers for engine objects whose count can change on the render thread and the game thread at the
// same time (openbf2.mt.render 4: the draw of frame N overlaps the tick of frame N+1). [CHOSEN, not recovered]
// The fields keep their retail type and offset (plain int); only the instruction becomes a locked one. On x86 a plain
// `++x` is a non-locked read-modify-write and loses counts when both threads touch the same object.
#ifndef RENDDX9_ATOMICREF_H
#define RENDDX9_ATOMICREF_H

#if defined(_MSC_VER)
#  include <intrin.h>
#endif

namespace renddx9ref {

static_assert(sizeof(int) == sizeof(long), "refInc/refDec treat int as long");

/// Locked increment; returns the new count.
inline int refInc(int& count)
{
#if defined(_MSC_VER)
    return static_cast<int>(_InterlockedIncrement(reinterpret_cast<volatile long*>(&count)));
#else
    return __atomic_add_fetch(&count, 1, __ATOMIC_ACQ_REL);
#endif
}

/// Locked decrement; returns the new count.
inline int refDec(int& count)
{
#if defined(_MSC_VER)
    return static_cast<int>(_InterlockedDecrement(reinterpret_cast<volatile long*>(&count)));
#else
    return __atomic_sub_fetch(&count, 1, __ATOMIC_ACQ_REL);
#endif
}

} // namespace renddx9ref

#endif // RENDDX9_ATOMICREF_H
