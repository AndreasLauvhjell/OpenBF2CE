#include "InputHandler.h"
namespace dice { namespace hfe { namespace io {
// ELF 0x0849F840..0x0849F846: xor eax,eax; ret, without argument reads.
// [INFERRED] bool return/staticness; see the declaration.
bool InputHandler::mouse(int, int, unsigned char) { return false; }
} } }
