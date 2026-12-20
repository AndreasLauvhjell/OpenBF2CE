// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include <Python.h>
namespace retail_seam {
bool extractDoubleField(PyObject* object, const char* name, double& value);
bool extractIntField(PyObject* object, const char* name, int& value);
}
