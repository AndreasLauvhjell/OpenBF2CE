// [TEMP] [CHOSEN, not recovered] Device-free lifetime fixture. Uses real constructors,
// interface tables, release bodies and destructors; never initializes the engine or audio.
#include "../BF2/Geom/StaticMesh.h"
#include "../BF2/Geom/StaticMeshTemplate.h"
#include "../BF2/IO/File/ZipArchive.h"
#include "../BF2/Core/Ids.h"
#include "../RendDX9Abi/BfMemory.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !__has_feature(address_sanitizer)
#error This fixture must run with AddressSanitizer instrumentation.
#endif

using namespace dice::hfe;

namespace {
int checks;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

void mesh(bool secondary)
{
    geom::StaticMeshTemplate* objectTemplate = new geom::StaticMeshTemplate;
    check(!objectTemplate->m_loaded, "template stays unloaded without a device");
    // createInstance's allocation, construction and registry insertion, without its load():
    // the deleting destructor frees with engineFree, so the storage comes from engineAlloc.
    geom::StaticMesh* object = geom::staticMeshConstruct(
        ::renddx9abi::engineAlloc(sizeof(geom::StaticMesh)), objectTemplate);
    check(object != nullptr, "engine heap provides the instance storage");
    objectTemplate->m_instances.insert(object);
    object->m_name = "device-free geometry instance with allocated name storage";
    object->m_vector2F0.resize(2);
    object->m_map260[1] = geom::StaticMeshLightmapEntry{};
    IBase* face = static_cast<IBase*>(object->queryInterface(
        secondary ? geom::IID_ILightSampleable : IID_IBase));
    check(face != nullptr, "mesh publishes the requested public interface");
    check(face->getRef() == 1, "mesh starts with one reference");
    face->addRef();
    check(face->release() == 1, "mesh nonfinal release returns one");
    check(objectTemplate->m_instances.size() == 1, "nonfinal release preserves the mesh");
    check(face->release() == 0, "mesh final release returns zero after freeing storage");
    check(objectTemplate->m_instances.empty(), "real mesh destructor unregisters its instance");
    objectTemplate->destroy(1);
}

void handler()
{
    IBase* face = io::ZipArchiveHandler::create(IID_IBase, nullptr);
    check(face != nullptr, "archive-handler factory returns its public interface");
    check(face->getRef() == 1, "archive handler starts with one reference");
    face->addRef();
    check(face->release() == 1, "archive-handler nonfinal release returns one");
    check(face->release() == 0, "archive-handler final release returns zero after freeing storage");
}
}

int main(int argc, char** argv)
{
    // Each mode also lets the runner demonstrate that its own pre-fix body fails ASan.
    const bool onlyMesh = argc > 1 && std::strcmp(argv[1], "mesh") == 0;
    const bool onlyHandler = argc > 1 && std::strcmp(argv[1], "handler") == 0;
    for (int i = 0; i < 8; ++i)
    {
        if (!onlyHandler) { mesh(false); mesh(true); }
        if (!onlyMesh) handler();
    }
    std::printf("PASS: release lifetime: %d checks; StaticMesh and ZipArchiveHandler; ASan\n", checks);
    return 0;
}
