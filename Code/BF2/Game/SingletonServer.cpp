// Publishes the null nametag manager during engine singleton setup.
// The shared INametagManager declaration preserves the prefix used by control points
// and spectator code; the differing implementation tails remain outside that interface.

#include "SingletonServer.h"

#include "../Core/ClassManager.h"

#include <map>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;
namespace geom { class NametagItem; }

// Fallback nametag implementation for images without a registered HUD manager.
// Operations are no-ops; reference counting is inert and the object lives until
// process exit, matching dedicated-server behavior.
namespace {

class NullNametagManager : public INametagManager
{
public:
    NullNametagManager() {}

    // The IBase quartet - all stubs in the binary (7-10 bytes each).
    virtual void  addRef()                                  {}
    virtual int   getRef()                                  { return 1; }
    virtual int   release()                                 { return 1; }
    virtual void* queryInterface(unsigned int) const        { return 0; }   // 7 B: `xor eax,eax`

    // The nametag surface - every one a no-op, in the vtable's own order.
    virtual void  init(const std::string&, const std::string&)      {}
    virtual void  update()                                          {}
    virtual void  draw()                                            {}
    //  xor eax,eax / PE 0x7318E0 xor al,al; ret 4.
    virtual bool  addTouchItem(world::IPlayer*)                     { return false; }
    virtual void  addTouchItem(world::ControlPoint*)                {}
    virtual void  addTouchItem(world::IObject*)                     {}
    virtual void  addTouchItem(SquadOrder*, int, const Vec3&)       {}
    virtual void  addTouchItem(SquadOrder*, int, world::IObject*)   {}
    virtual void  addTouchItem(world::IObject*, int)                {}
    virtual void* getColors(int)                                    { return 0; }
    virtual void* getTransformations(int)                           { return 0; }
    virtual void* getAlphaArray(int)                                { return 0; }
    virtual void  rebufferAll()                                     {}
    virtual void  enableBuffering()                                 {}
    virtual void  clearAll()                                        {}
    virtual void  removeItem(int, void*)                            {}
    virtual void  removeItem(int, void*, int)                       {}
    // ELF 0x08303FE7: returns this +4, the address of the empty map.
    // [INFERRED] pointer spelling rather than reference; the shared interface erases its type.
    virtual const void* getItems() const                            { return &m_nametags; }
    virtual bool  get3dMapOn() const                                { return false; }
    virtual void  set3dMapOn(bool)                                  {}
    //  / BF2.exe 0x5AB2A0 `ret 4`.
    virtual void  setSpectatedPlayer(world::IPlayer*)               {}
    //  xor eax,eax / BF2.exe 0x80D430 `xor eax,eax; ret`.
    virtual world::IPlayer* getSpectatedPlayer() const              { return 0; }
    //  / BF2.exe 0x5AB2B0 `xor al,al; ret`.
    virtual bool  isDemoPlayback() const                            { return false; }

    // ELF 0x08303D60/0x08303DE0, table 0x088C8C94/0x088C8C98: map destruction,
    // then optional delete; followed by null-only methods.
    // These are not part of the renderer's shared INametagManager prefix.
    virtual ~NullNametagManager() {}
    // ELF 0x08303F00 / table 0x088C8C9C: no reads, eax=0.
    // BF2.exe 0x455400 / table 0x89C660: xor al,al; ret 4 establishes bool.
    // Dedicated PE table 0x78EE30 points to the same-shaped body at 0x7318E0.
    virtual bool addTouchItem(world::TargetObject*) { return false; }
    // ELF 0x08303FC0/0x08303FD0 / table 0x088C8CA0/0x088C8CA4: eax=0.
    // BF2.exe table 0x89C664/0x89C668 both point at 0x80D430 (xor eax,eax).
    // Dedicated PE table 0x78EE34/0x78EE38 both point at 0x723A40 (xor eax,eax).
    // [INFERRED] opaque pointer types; neither getter has a caller in this image.
    virtual void* getNametagRenderer() { return 0; }
    virtual void* getOrderMarkertagRenderer() { return 0; }
    // ELF 0x08303FF0 / table 0x088C8CA8: no reads, eax=0.
    // BF2.exe 0x455420 / table 0x89C66C: xor al,al; ret 8 establishes bool.
    // Dedicated PE table 0x78EE3C points to 0x46F8E0 with the same instructions.
    virtual bool testAngleToCrosshair(world::IObject*, float) const { return false; }

private:
    // ELF destructor 0x08303DAD calls _Rb_tree<int, pair<int const, geom::NametagItem*>>::_M_erase.
    /* +0x04 */ std::map<int, geom::NametagItem*> m_nametags;
};

} // anonymous namespace

// Installs the registered NametagManager or a process-lifetime null implementation.
// There is no matching SingletonServer teardown.
INametagManager* SingletonServer::m_iNametagManager = 0;     // ds:0x8AB0980 - attested class-static

void SingletonServer::init()
{
    m_iNametagManager = static_cast<INametagManager*>(
        classManager->getSingleton("NametagManager"));

    if (!m_iNametagManager)
        m_iNametagManager = new NullNametagManager();
}

} // namespace hfe
} // namespace dice
