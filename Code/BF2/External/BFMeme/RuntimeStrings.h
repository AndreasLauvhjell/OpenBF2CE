// [INFERRED] helper names and source grouping for the client menu runtime.
#ifndef BFMEME_RUNTIMESTRINGS_H
#define BFMEME_RUNTIMESTRINGS_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED
#include <new>
namespace dice { namespace meme {
// BF2.exe 0x00737D60; source helper name [INFERRED].
inline void* allocateRuntimeObject(std::size_t size) { return ::operator new(size); }
// Copies forward in four-byte groups followed by the remaining bytes.
void copyRuntimeBytes(void* destination, const void* source, unsigned int count);
// Narrow text must be terminated. These helpers do not check capacity or null.
unsigned int runtimeStringLength(const char* text);
void copyRuntimeString(char* destination, const char* source);
void appendRuntimeString(char* destination, const char* source);
// Compares unsigned bytes and returns exactly -1, zero or 1.
int compareRuntimeStrings(const char* first, const char* second);
// Counts native wide characters; a null pointer has length zero.
unsigned int runtimeWideStringLength(const wchar_t* text);
} }
#endif
#endif
