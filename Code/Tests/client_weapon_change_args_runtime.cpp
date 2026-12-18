// [TEMP] [CHOSEN, not recovered] The real argument builder over a bare interpreter: the host is only
// flagged initialized and no bf2 module or handler exists. Two light objects stand in for weapons;
// each answers the Python-component query with its own cached Python object.
// Production source: Game/Python/PythonHost.cpp
#include <cstdio>
#include <cstdlib>
#define private public
#include "../BF2/Game/Python/PythonHost.h"
#undef private
#include "../BF2/Game/Python/PyRef.h"
#include "../BF2/Game/Python/PythonComp.h"
#include "../BF2/Game/Objects/Visual/LightSource.h"
#include "../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#include "../BF2/Core/Ids.h"

using namespace dice::hfe;

namespace {
int checks = 0, failures = 0;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)

// wrapObject returns the cached object of an attached Python component unchanged.
struct WrappedObject : world::LightSource
{
    WrappedObject(const world::LightSourceTemplate* value, PyObject* cached)
        : LightSource(value), component(cached) {}
    python::PythonComp component;
    IBase* queryComponent(unsigned int classId, unsigned int iid) override
    {
        if (classId == IID_IPythonComp && iid == IID_IPythonComp)
            return &component;
        return LightSource::queryComponent(classId, iid);
    }
};
} // namespace

extern "C" int bf2ClientCheckMain(int, char**)
{
    Py_NoSiteFlag = 1;
    Py_FrozenFlag = 1;                           // no prefix search warnings: there is no library
    Py_Initialize();
    // isInitialized() returns the first byte of the host state (PythonHostData +0x00).
    *reinterpret_cast<bool*>(python::pythonHost()->m_data) = true;

    auto* lightTemplate = new world::LightSourceTemplate;
    PyObject* const previousWrapper = PyString_FromString("previous");
    PyObject* const newWrapper = PyString_FromString("new");
    auto* previous = new WrappedObject(lightTemplate, previousWrapper);
    auto* next = new WrappedObject(lightTemplate, newWrapper);

    // Soldier::setActiveWeapon's PlayerChangeWeapon arguments, with the same static types:
    // (IPlayer*, previous IObject*, new IObject*). A Boolean builder would put an integer in the
    // third slot; a swapped or unwrapped object would show up as the wrong or a None item.
    world::IPlayer* const player = nullptr;
    world::IObject* const previousWeapon = previous;
    world::IObject* const newWeapon = next;
    python::PyRef args = python::buildArgs(player, previousWeapon, newWeapon);
    PyObject* const tuple = args.get();
    CHECK(tuple != nullptr && PyTuple_Check(tuple) && PyTuple_Size(tuple) == 3);
    if (tuple && PyTuple_Check(tuple) && PyTuple_Size(tuple) == 3)
    {
        CHECK(PyTuple_GetItem(tuple, 1) == previousWrapper);
        CHECK(PyTuple_GetItem(tuple, 2) == newWrapper);
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
