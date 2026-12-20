// [TEMP] [CHOSEN, not recovered] Adapter from the oracle's interchange to the engine evaluator.
#pragma once
#include "reference.h"
namespace x87ref {
struct FastWork {std::uint64_t calls=0,fallbacks=0;};
Result fast(Op,Input,FastWork* =nullptr);
}
