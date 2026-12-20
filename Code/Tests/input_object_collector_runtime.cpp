// [TEMP] [CHOSEN, not recovered] Synthetic hierarchy and changing virtual answers for the production collector.
// BF2.exe 5AA1D0 (class checks5AA1F6..5AA253), dedicated5544F0 and ELF81A1960
// require six separate, short-circuited getClassID calls, then breadth-first traversal.
#include "Game/Objects/Object.h"
#include "Game/Objects/ObjectTemplate.h"
#include "Scene/Object/ObjectManager.h"
#include "Core/Ids.h"
#include "Core/ClassManager.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/QuadTreeCuller.h"
#include <cstdio>
#include <cstdlib>
#include <list>
#include <vector>

namespace dice { namespace hfe { namespace world {
void findPlayerInputObjects(IObject*, std::list<IObject*>&, bool);
}}}
namespace dice { namespace hfe { extern ClassManager* classManager; }}

namespace {
using namespace dice::hfe;
using namespace dice::hfe::world;
void require(bool condition)
{
    if (!condition) {
        std::fprintf(stderr, "input-object collector check failed\n");
        std::abort();
    }
}

class Registry : public ObjectManager {
public:
    void unregisterObject(IObject*) override {}
};

class Classes : public ClassManager {
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        if (cid == CID_BinTreeCuller) return BinTreeCuller::create(iid, outer);
        if (cid == CID_QuadTreeCuller) return QuadTreeCuller::create(iid, outer);
        std::abort();
    }
};

class Template : public ObjectTemplate {
public:
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { std::abort(); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    IObject* createObject() const override { std::abort(); }
    mutable int calls = 0;
    int match = 0;
    unsigned int answer = 0;
    unsigned int getClassID() const override
    {
        ++calls;
        return calls == match ? answer : 0xffffffffu;
    }
    void objectCreated(IObject*) override {}
    void objectDestroyed(IObject*) override {}
};

class Node : public Object {
public:
    explicit Node(const IObjectTemplate* t) : Object(t)
    {
        m_flags = 0;
        m_isObjectDestroyed = true;
    }
    void children(Node* first) { m_child = first; }
    void sibling(Node* next) { m_sibling = next; }
    void nullTemplate() { m_template = nullptr; }
    ~Node() { static Template fallback; if (!m_template) m_template = &fallback; }
};
}

int main()
{
    Classes classes;
    auto* const previousClasses = classManager;
    classManager = &classes;
    Registry registry;
    auto* const previous = objectManager;
    auto* const previousStatic = Object::mObjectManager;
    objectManager = nullptr;
    Object::mObjectManager = &registry;
    {
        const unsigned int types[] = {CID_CameraTemplate, CID_WingTemplate, CID_EngineTemplate,
            CID_ForceObjectTemplate, CID_FloatingBundleTemplate, CID_RotationalBundleTemplate};
        for (int index = 0; index < 6; ++index) {
            Template t;
            t.match = index + 1;
            t.answer = types[index];
            Node root(&t);
            std::list<IObject*> out;
            findPlayerInputObjects(&root, out, true);
            require(t.calls == index + 1 && out.size() == 1 && out.front() == &root);
        }

        Template ordinary, camera, wing, grandCamera;
        camera.match = 1; camera.answer = CID_CameraTemplate;
        wing.match = 2; wing.answer = CID_WingTemplate;
        grandCamera.match = 1; grandCamera.answer = CID_CameraTemplate;
        Node root(&ordinary), first(&camera), second(&wing), grandchild(&grandCamera);
        root.children(&first); first.sibling(&second); first.children(&grandchild);
        std::list<IObject*> out;
        out.push_back(&root);
        findPlayerInputObjects(&root, out, false);
        require(std::vector<IObject*>(out.begin(), out.end()) ==
                std::vector<IObject*>({&root, &first, &second, &grandchild}));
        require(ordinary.calls == 6 && camera.calls == 1 && wing.calls == 2 && grandCamera.calls == 1);
        findPlayerInputObjects(nullptr, out, true);
        require(out.size() == 4);
        root.nullTemplate();
        root.children(nullptr);
        std::list<IObject*> empty;
        findPlayerInputObjects(&root, empty, true);
        require(empty.empty());
    }
    Object::mObjectManager = previousStatic;
    objectManager = previous;
    classManager = previousClasses;
    std::puts("input-object collector: changing class IDs, short-circuit order, breadth-first append and null inputs passed");
}
