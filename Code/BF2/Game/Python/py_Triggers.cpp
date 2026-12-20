// Original FILE basename py_Triggers.cpp; directory [INFERRED] beside PythonHost.cpp.
#include "py/PyArg.h"

namespace dice { namespace hfe { namespace python {

// ELF 0x0815BB70: sticky exception, tuple lookup, then the ObjectToken parser.
int py_argot(PyObject* args, int index, ObjectToken*& out)
{
    if (PyErr_Occurred())
        return 1;
    if (!args)
    {
        PyErr_SetString(PyExc_RuntimeError, "no arguments");
        return 1;
    }
    PyObject* const item = PyTuple_GetItem(args, index);
    if (!item)
        return 1;
    return parse_arg(item, out);
}

} } }
