/* Retail libdice_py.so uses hardcode_getpath.c (ELF file symbol), rather than
 * CPython's host-installation search. ia-32 0x000B42B0..0x000B4307 returns these
 * four strings directly; PythonHost supplies the game paths after startup. */
#include "Python.h"

char *Py_GetPath(void)
{
    static char path[] = "pylib-2.3.4.zip:scripts";
    return path;
}

char *Py_GetPrefix(void)
{
    return "<prefix>";
}

char *Py_GetExecPrefix(void)
{
    return "<exec prefix>";
}

char *Py_GetProgramFullPath(void)
{
    return "<full path>";
}
