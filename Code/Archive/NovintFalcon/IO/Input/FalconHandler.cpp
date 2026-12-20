// ELF FILE is FalconDevice.cpp; [INFERRED] split into this separate archive file.
// ELF 0x08499D10: the dormant callback reads no arguments and returns eax=1.
// [INFERRED] int return; no caller or callback installation exists in that ELF.
// Kept in the archive under issue #17, never registered or built by a game image.
namespace dice { namespace hfe { namespace io {
int falconHandler(void*, int, int, int, unsigned char) { return 1; }
} } }
