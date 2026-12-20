// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "../../BF2/Game/Python/PythonHost.cpp"
#include "python_fields.h"

template bool dice::hfe::python::extractField<double>(PyObject*, const char*, double&);
template bool dice::hfe::python::extractField<int>(PyObject*, const char*, int&);
namespace retail_seam {
bool extractDoubleField(PyObject* object, const char* name, double& value)
{ return dice::hfe::python::extractField<double>(object, name, value); }
bool extractIntField(PyObject* object, const char* name, int& value)
{ return dice::hfe::python::extractField<int>(object, name, value); }
}
