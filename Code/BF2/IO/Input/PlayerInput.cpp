// Input template definitions kept out of the widely included header to isolate Debug dependencies.
// [INFERRED] File placement; explicit instantiations provide the required specializations.

#include "PlayerInput.h"
#include "GameInput.h"
#include "../../Core/Debug.h"
#include "../../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace io {

#if !DEDICATED
// BF2.exe 0x00404580; [INFERRED] name and source placement. __allshl83D6A0
// inspects only CL and returns zero for counts64..255. The signed upper-bound
// check does not reject negatives; callers must not supply an unsafe negative.
bool GameInput::getInputAsBool(GameInputMap index) const
{
    const int value = static_cast<int>(index);
    if (value >= 74) return false;
    const unsigned char shift = static_cast<unsigned char>(value);
    if (shift >= 64 || !(mappingFlags & (1ULL << shift))) return false;
    return bf2x87::greater(bf2x87::wideQuiet(inputs[value]), bf2x87::wide(0.5f));
}
#endif

// IO/Input/Input.h:191, message prefix "1 " - the overload number.
template <class T, unsigned int N>
void Input<T, N>::setInput(T index, float value)
{
    // [PLATFORM] Client4FD960 diagnoses negatives as well as the upper bound;
    // dedicated ELF80F9AA0 has only the original one-sided diagnostic.
    if (static_cast<int>(index) > static_cast<int>(N - 1)
#if !DEDICATED
        || (N == 64 && static_cast<int>(index) < 0)
#endif
        )
    {
        Debug(DEBUGTYPE_6, "IO/Input/Input.h", 191, __FILE__)
            << "1 setInput out of range: " << static_cast<int>(index) << ". Max is: " << N;
    }
    if (static_cast<int>(index) <= static_cast<int>(N - 1))
    {
        if ((mappingFlags >> (static_cast<unsigned int>(index) & 0x3F)) & 1ULL)
            inputs[index] = value;
    }
}

// IO/Input/Input.h:203, message prefix "2 ".
// the bool is converted to A float and stored in the same array (cvtsi2ss) - there is no separate
// digital state. "Pressed" is 1.0f in the same slot an axis writes, which is why every reader in
// this tree tests `> 0.5f`.
template <class T, unsigned int N>
void Input<T, N>::setInput(T index, bool value)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 080889EF / 084A1575 / AIDLL 001C6F9E: unsigned diagnostic bound.
    if (static_cast<unsigned int>(index) > N - 1)
#else
    // [PLATFORM] Client4FD880 also diagnoses negative indices.
    if (static_cast<int>(index) > static_cast<int>(N - 1)
#if !DEDICATED
        || (N == 64 && static_cast<int>(index) < 0)
#endif
        )
#endif
    {
        Debug(DEBUGTYPE_6, "IO/Input/Input.h", 203, __FILE__)
            << "2 setInput out of range: " << static_cast<int>(index) << ". Max is: " << N;
    }
    if (static_cast<int>(index) <= static_cast<int>(N - 1))
    {
        if ((mappingFlags >> (static_cast<unsigned int>(index) & 0x3F)) & 1ULL)
            inputs[index] = value ? 1.0f : 0.0f;
    }
}

// the two instantiations the binary has, and no others.
template class Input<PlayerInputMap, 64>;
template class Input<GameInputMap, 74>;

} // namespace io
} // namespace hfe
} // namespace dice
