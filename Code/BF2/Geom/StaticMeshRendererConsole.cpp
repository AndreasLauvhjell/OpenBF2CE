// Native StaticMeshRenderer console bindings: the two object-lightmap atlas builders,
// loadAllLightMapFiles and loadAllLightMapFilesDLL. [INFERRED] file placement; 1.50 registers these
// rows in ModuleGeom's list after the StaticMeshRenderer properties, published first below.
// Compatibility builds cannot share host ConsoleObject layouts and omit these bindings.

#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/PluginAbi.h"

#include "StaticMeshRenderer.h"

#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include <string>
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"

#include <string>

namespace dice {
namespace hfe {
namespace geom {

bool registerStaticMeshRendererPropertyConsoleObjects();
bool unregisterStaticMeshRendererPropertyConsoleObjects();

// [CHOSEN, not recovered] openbf2.renderer.forceLodStatics: -1 = off (default), 0 = every static
// mesh at its best LOD, 1, 2, ... = coarser; above a mesh's last LOD it gets its last. Read by
// StaticMesh::drawVanilla and staticMeshDrawExpansion, so the main view and the PiP lens both follow.
int g_forceLodStatics = -1;

namespace {

// Stands in for the original's list (ModuleGeom's, which also holds this module's other rows) -
// the tree keeps one keyed list per binding TU.
const char kStaticMeshRendererConsoleTag[] = "geom.staticMeshRenderer";

// The renderer as both rows' activity tests and executors find it: the ClassManager singleton
// "StaticMeshRenderer", looked up by name on every call.
StaticMeshRenderer* staticMeshRendererSingleton()
{
    IBase* const found = classManager->getSingleton(::renddx9abi::HostString("StaticMeshRenderer"));
    return static_cast<StaticMeshRenderer*>(static_cast<void*>(found));
}

// Both executors copy their two arguments, then call the builder on the singleton without a null
// check of their own.
bool consoleLoadAllLightMapFiles(const std::string& directory, const std::string& extension)
{
    const std::string directoryCopy(directory.c_str());
    const std::string extensionCopy(extension.c_str());
    return staticMeshRendererLoadAllLightMapFiles(staticMeshRendererSingleton(), directoryCopy,
                                                  extensionCopy);
}

bool consoleLoadAllLightMapFilesDll(const std::string& directory, const std::string& extension)
{
    const std::string directoryCopy(directory.c_str());
    const std::string extensionCopy(extension.c_str());
    return staticMeshRendererLoadAllLightMapFilesDll(staticMeshRendererSingleton(), directoryCopy,
                                                     extensionCopy);
}

// [CHOSEN, not recovered] openbf2.renderer.forceLodStatics.
int  getForceLodStatics()      { return g_forceLodStatics; }
void setForceLodStatics(int v) { g_forceLodStatics = v < 0 ? -1 : v; }

} // anonymous namespace

// `SetConsoleClassDefaults("StaticMeshRenderer", 2, 0)`.
BF2_CONSOLE_OBJECT("StaticMeshRenderer", 2, 0)

// StaticMeshRenderer.loadAllLightMapFiles <directory> <extension> - the batched atlas builder.
// PE 0x100BB02A, 0x100BB11C, 0x100BB0B7: constructor, argument conversion, executor.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(loadAllLightMapFiles, consoleLoadAllLightMapFiles, bool,
                                staticMeshRendererSingleton() != 0, std::string, std::string,
                                kStaticMeshRendererConsoleTag)
// StaticMeshRenderer.loadAllLightMapFilesDLL <directory> <extension> - the single-atlas builder.
// PE 0x100BB1F1, 0x100BB2E3, 0x100BB27E: constructor, argument conversion, executor.
BF2_CONSOLE_METHOD_2_RET_ACTIVE(loadAllLightMapFilesDLL, consoleLoadAllLightMapFilesDll, bool,
                                staticMeshRendererSingleton() != 0, std::string, std::string,
                                kStaticMeshRendererConsoleTag)

// [CHOSEN, not recovered] The console splits a command at its first dot: object "openbf2".
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.forceLodStatics", int, true, getForceLodStatics(),
                              setForceLodStatics, kStaticMeshRendererConsoleTag)

bool registerStaticMeshRendererConsoleObjects()
{
    registerStaticMeshRendererPropertyConsoleObjects();
    return mainConsoleObjects->registerConsoleObjects(
        consoleBindingList(kStaticMeshRendererConsoleTag));
}

bool unregisterStaticMeshRendererConsoleObjects()
{
    unregisterStaticMeshRendererPropertyConsoleObjects();
    return mainConsoleObjects->unregisterConsoleObjects(
        consoleBindingList(kStaticMeshRendererConsoleTag));
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
