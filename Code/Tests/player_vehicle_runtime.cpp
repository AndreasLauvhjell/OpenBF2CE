// [TEMP] [CHOSEN, not recovered] Typed observers model only the setter's collaborators.
// Expectations: PE 4FDC30..4FDDD6 / dedicated 474D60..474F06 / ELF 80EB850..80EBAE9.
// In particular 4FDCD4 / 474E04 / 80EBA80 reload the weak handle after the virtual call.
#include "Core/WeakPtr.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using dice::hfe::WeakPtr;
static void require(bool value) { if (!value) std::abort(); }
namespace world {
enum { IID_IPlayerControlObject = 17, CID_FreeCameraTemplate = 29 };
enum TemplateMessage { Message2 = 2, Message4 = 4 };
struct ICameraObject { int resets = 0; void resetCameraView(bool value) { require(value); ++resets; } };
struct IPlayerControlObject { ICameraObject* camera = nullptr; void* getActiveCamera() { return camera; } };
struct Template { unsigned id = 0; unsigned getClassID() { return id; } };
struct IObject
{
    IObject* parent = nullptr;
    IPlayerControlObject* control = nullptr;
    WeakPtr<IObject>::Ctrl weak{2, this};
    Template objectTemplate;
    std::vector<int> messages;
    virtual ~IObject() {}
    void* queryInterface(unsigned iid) { require(iid == IID_IPlayerControlObject); return control; }
    WeakPtr<IObject> getWeakPtr() { WeakPtr<IObject> result; ++weak.refCount; result.m_ctrl = &weak; return result; }
    Template* getTemplate() { return &objectTemplate; }
    virtual bool isObjectDestroyed() { return false; }
    void handleMessage(TemplateMessage message, void*, bool flag) { require(!flag); messages.push_back(message); }
};
namespace object_detail { struct LayoutAccess { static IObject* parent(IObject* object) { return object->parent; } }; }
}
struct Player;
struct Game
{
    world::IObject* target = nullptr;
    Player* owner = nullptr;
    int calls = 0;
    void enterVehicle(Player* player, world::IObject* vehicle, bool flag)
    { require(!flag); target = vehicle; owner = player; ++calls; }
};
static Game* game;
struct Player
{
    void* m_vehicleWeak = nullptr;
    void* m_freeCameraWeak = nullptr;
    int m_inputId = -1;
    world::ICameraObject* m_camera = nullptr;
    world::IObject* defaultVehicle = nullptr;
    int clears = 0;
    world::IObject* getDefaultVehicle() { return defaultVehicle; }
    void setDefaultVehicle(world::IObject* object) { require(!object); defaultVehicle = object; ++clears; }
    bool _setVehicle(world::IObject*, int);
};
// VEHICLE_DEFINITION

struct ChangingCamera : world::IObject
{
    Player* player = nullptr;
    void* replacement = nullptr;
    bool destroyed = false;
    bool isObjectDestroyed() override { player->m_freeCameraWeak = replacement; return destroyed; }
};

int main()
{
    Game observer;
    game = &observer;
    world::IObject old, replacement, parent, child;
    world::ICameraObject camera;
    world::IPlayerControlObject control;
    control.camera = &camera;
    parent.control = &control;
    child.parent = &parent;
    Player player;
    player.m_vehicleWeak = &old.weak;
    require(player._setVehicle(&child, 7));
    require(player.m_inputId == 7 && player.m_camera == &camera && camera.resets == 1);
    require(child.messages == std::vector<int>({2, 4}) && old.weak.refCount == 1);
    require(static_cast<WeakPtr<world::IObject>::Ctrl*>(player.m_vehicleWeak)->target == &child);

    ChangingCamera freeCamera;
    freeCamera.player = &player;
    freeCamera.replacement = &replacement.weak;
    player.m_freeCameraWeak = &freeCamera.weak;
    player.defaultVehicle = &child;
    require(player._setVehicle(nullptr, 0));
    require(observer.calls == 1 && observer.target == &replacement && observer.owner == &player);
    require(!player.m_vehicleWeak && !player.m_camera && player.clears == 1);

    // A cleared handle forwards null, and a destroyed camera does not enter anything.
    freeCamera.replacement = nullptr;
    player.m_freeCameraWeak = &freeCamera.weak;
    require(player._setVehicle(nullptr, 0));
    require(observer.calls == 2 && observer.target == nullptr);
    freeCamera.destroyed = true;
    player.m_freeCameraWeak = &freeCamera.weak;
    require(player._setVehicle(nullptr, 0) && observer.calls == 2);
    // An existing free camera returns before any clears, checks or game calls.
    old.objectTemplate.id = world::CID_FreeCameraTemplate;
    player.m_vehicleWeak = &old.weak;
    const int clears = player.clears;
    require(player._setVehicle(nullptr, 0));
    require(player.m_vehicleWeak == &old.weak && player.clears == clears && observer.calls == 2);
    std::puts("player vehicle: parent lookup, messages, camera reset, clear and live weak-handle reload passed");
}
