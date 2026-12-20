// [TEMP] [CHOSEN, not recovered] Real state codecs; no game startup, audio or sockets.
#include "history_network_state.h"
#include "fixture_blocks.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../BF2/Game/Objects/Object.h"
#include "../../BF2/IO/BitStream.h"
#include <cstdio>
#include <cstring>
#include <string>
using namespace retail_seam;
using namespace dice::hfe;
namespace {
unsigned checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
struct WireObject : world::Object {
    explicit WireObject(const world::IObjectTemplate* t) : Object(t) {}
    void armor(world::IObjectComponent* value) { m_armorComponent=value; }
    ~WireObject() { m_armorComponent=nullptr; Object::destroy(false); }
};
struct WireCamera : world::OverheadCamera {
    explicit WireCamera(const world::OverheadCameraTemplate* t) : OverheadCamera(t) {}
    ~WireCamera() { Object::destroy(false); }
};
struct WireArmor : world::ArmorGLComp {
    float health=-2.75f,applied=0;
    Vec3 direction{1,2,3},appliedDirection{};
    std::string applications;
    mutable std::string queries;
    explicit WireArmor(world::ArmorGLCompTemplate* t) : ArmorGLComp(t) {}
    float getHitPoints() override { queries+='h'; return health; }
    float getMaxHitPoints() override { queries+='m'; return 100.9f; }
    float getMaxWreckHitPoints() override { queries+='w'; return 10.75f; }
    const Vec3& getLastHitDirection() const override { queries+='d'; return direction; }
    void setHitPoints(float value) override { applications+='h'; applied=value; }
    void setLastHitDirection(const Vec3& value,bool forced) override
    { check(forced,"08232DF4 forces direction"); applications+='d'; appliedDirection=value; }
};
}
int fixture(bool truncated)
{
    PhysicsNodeFixture physicsEnvironment;
    // Identical environment setup to network_state_fixture.cpp.
    world::EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor(&anchorTemplate);
    world::ArmorGLCompTemplate armorTemplate;
    WireArmor armor(&armorTemplate);
    WireObject object(&anchorTemplate); object.armor(&armor);
    DestroyableObjectNetworkable sender,receiver;
    check(sender.init(&object)&&receiver.init(&object),"real destroyable initializers");
    check(destroyableHealth(sender,0)==-2,"082325BA initializer ceils to integer");
#if DEDICATED && !defined(_MSC_VER)
    const auto initialRing=networkRingState(sender);
    sender.m_baselines[0].time=0; sender.m_baselines[1].time=1;
    setNetworkRingState(sender,{false,3,1,0,0,1,0});
    io::INetworkable* const timing=&sender;
    const auto interval=timing->getAverageUpdateDeltaTime();
    check(interval==bf2x87::div(bf2x87::wide(1),bf2x87::wide(3))
        && interval!=bf2x87::wide(bf2x87::store(interval)),"08233416 typed virtual return stays extended");
    setNetworkRingState(sender,initialRing);
#endif
    armor.health=4.9f; armor.queries.clear();
    unsigned mask=0; sender.updateStateMask(&mask);
    const unsigned slot=networkRingState(sender).next;
    check(mask==3&&destroyableHealth(sender,slot)==4&&armor.queries=="hd","0823261F integer snapshot and direction order");
    if (truncated) {
        unsigned char buffer[1]={3}; io::BitStream stream(buffer,sizeof buffer);
        stream.setBitSize(8); stream.setReadMode();
        receiver.setNetUpdate(stream,1,false,nullptr,0);
        std::fprintf(stderr,"FAIL truncated stream returned\n"); return 1;
    }
    unsigned char buffer[64]={}; io::BitStream stream(buffer,sizeof buffer);
    armor.queries.clear();
    check(sender.getNetUpdate(stream,nullptr,3,0),"real destroyable sender");
    check(armor.queries=="wwwmw"&&stream.getBitPosition()==107,"082328F1 ordered range queries and payload widths");
    stream.setReadMode(); unsigned value=0;
    stream.readBits(&value,2); check(value==3,"destroyable mask first");
    value=0; stream.readBits(&value,7); check(value==14,"08232913 integer health plus truncated wreck band");
    io::BSPosition start{}; start.m_readWriteSwitch=1; check(stream.setPosition(start),"rewind destroyable payload");
    setNetworkRingState(receiver,{false,0,0,0,0,0,0}); armor.queries.clear();
    receiver.setNetUpdate(stream,25,false,nullptr,0);
    check(destroyableHealth(receiver,0)==4&&armor.applied==4,"08233099 signed integer health reception");
    check(armor.queries=="wwmww"&&armor.applications=="dh","08232E0C direction applied before hit points");
    check(armor.appliedDirection.x==1&&armor.appliedDirection.y==2&&armor.appliedDirection.z==3
        &&stream.getBitPosition()==107&&!stream.hasError(),"destroyable raw direction round trip");
    unsigned char small[1]={}; io::BitStream overflow(small,sizeof small);
    check(!sender.getNetUpdate(overflow,nullptr,3,0)&&!overflow.hasError(),"destroyable sender clears overflow");

    world::OverheadCameraTemplate cameraTemplate;
    WireCamera camera(&cameraTemplate);
    setOverheadMotion(camera,1,{0,0,0},0);
    OverheadCameraNetworkable cameraSender,cameraReceiver;
    check(cameraSender.init(&camera)&&cameraReceiver.init(&camera),"real camera initializers");
    check(static_cast<io::INetworkable*>(&cameraSender)->getAverageUpdateDeltaTime()==0,
        "080F8D21 inherited default interval");
    setOverheadMotion(camera,1,{-10,0,10},-3);
    cameraSender.m_records[0].panX=-10; cameraSender.m_records[0].panZ=10;
    cameraSender.m_records[0].position={1,2,3}; cameraSender.m_records[0].defaultTeam=-3;
    cameraSender.m_records[0].enabled=true;
    const bool previousEnabled=world::OverheadCamera::m_enabled;
    unsigned char cameraBuffer[64]={}; io::BitStream cameraStream(cameraBuffer,sizeof cameraBuffer);
    check(cameraSender.getNetUpdate(cameraStream,nullptr,15,0),"real camera sender");
    check(cameraStream.getBitPosition()==128,"0823C578 camera mask4 pan16 position99 team8 enable1");
    cameraStream.setReadMode(); value=0; cameraStream.readBits(&value,4); check(value==15,"camera mask first");
    value=0; cameraStream.readBits(&value,8); check(value==0,"0823C838 minimum pan code");
    value=0; cameraStream.readBits(&value,8); check(value==255,"0823C7B5 maximum pan code");
    check(cameraStream.setPosition(start),"rewind camera payload");
    setNetworkRingState(cameraReceiver,{false,0,0,0,0,0,0});
    cameraReceiver.setNetUpdate(cameraStream,50,false,nullptr,0);
    const auto& decoded=cameraReceiver.m_records[0];
    check(decoded.panX==-10&&decoded.panZ==10&&decoded.defaultTeam==-3&&decoded.enabled,"camera scalar round trip");
    check(decoded.position.x==1&&decoded.position.y==2&&decoded.position.z==3
        &&cameraStream.getBitPosition()==128&&!cameraStream.hasError(),"camera vector round trip");
    world::OverheadCamera::m_enabled=previousEnabled;
    std::printf("history network fixture: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
int main(int argc,char** argv)
{
    if (argc==2 && std::strcmp(argv[1],"--truncated")==0) return fixture(true);
#if !defined(_WIN32)
    return runFixtureBlocks(argc,argv,"history network fixture",{{"replay",[]{fixture(false);}}},checks,failures);
#else
    return fixture(false);
#endif
}
