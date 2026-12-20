// [TEMP] Only the two Win32 constants and import observed by the callback fixture.
#pragma once
#define MB_ICONERROR 0x10
#define MB_CANCELTRYCONTINUE 0x06
int MessageBoxA(void*, const char*, const char*, unsigned int);
