// [TEMP] [CHOSEN, not recovered] Real codec replay without game startup or sockets.
#include "object_network_state.h"
#include "fixture_blocks.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Object.h"
#include "../../BF2/Game/Objects/RotationalBundleTemplate.h"
#include "../../BF2/IO/BitStream.h"
#include "../../BF2/IO/Network/NetworkManager.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace retail_seam;
using namespace dice::hfe;
namespace {
unsigned checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
struct WireObject : world::Object
{
    explicit WireObject(const world::IObjectTemplate* objectTemplate) : Object(objectTemplate) {}
    ~WireObject() { Object::destroy(false); }
};
}
int fixture(bool truncated)
{
    PhysicsNodeFixture physicsEnvironment;
    // Same real ObjectManager/culler environment as sampler_fixture.cpp's Environment.
    world::EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor(&anchorTemplate);
    world::RotationalBundleTemplate objectTemplate;
    objectTemplate.m_maxSpeed={1,2,3};
    // Only getTemplate is reached: delta reception skips the bundle apply arm.
    WireObject object(&objectTemplate);
    RotationalBundleNetworkable sender,receiver;
    sender.m_object=&object; receiver.m_object=&object;
    sender.m_records=new RotationalBundleNetworkable::Record[4]{};
    receiver.m_records=new RotationalBundleNetworkable::Record[4]{};
    rotationNetworkMask(sender)=127;
    auto* source=rotationNetworkUpdates(sender);
    source[0].rotation[0]=-180; source[0].rotation[1]=0; source[0].rotation[2]=180;
    source[0].speed[0]=-16; source[0].speed[1]=0; source[0].speed[2]=48;
    source[0].excessInput=0;
    if (truncated) {
        unsigned char buffer[1]={127};
        io::BitStream stream(buffer,sizeof buffer);
        stream.setBitSize(8); stream.setReadMode();
        setNetworkRingState(receiver,{false,0,0,0,0,0,0});
        receiver.setNetUpdate(stream,0,false,nullptr,io::StatePrecisionFull);
        std::fprintf(stderr,"FAIL truncated stream returned\n");
        return 1;
    }
    for (int precision : {0,io::StatePrecisionFull}) {
        const unsigned width=precision==io::StatePrecisionFull?16:12;
        const unsigned maximum=(1u<<width)-1;
        unsigned char buffer[32]={};
        io::BitStream stream(buffer,sizeof buffer);
        check(sender.getNetUpdate(stream,nullptr,127,precision),"real rotational sender");
        check(stream.getBitPosition()==7+6*width+16,"ELF 0823F530 field widths");
        stream.setReadMode();
        unsigned q=0; stream.readBits(&q,7);
        check(q==127,"mask first");
        // ELF 0823F61C/6BE/760 and 0823F817/8CE/985: truncating FISTP.
        for (unsigned expected : {0u,maximum/2,maximum,0u,maximum/2,maximum}) {
            q=0; stream.readBits(&q,width); check(q==expected,"recorded channel order and endpoint code");
        }
        q=0; stream.readBits(&q,16); check(q==32767,"0823F9FB excess input code");
        io::BSPosition start{}; start.m_readWriteSwitch=1;
        check(stream.setPosition(start),"rewind recorded stream");
        setNetworkRingState(receiver,{false,0,0,0,0,0,0});
        receiver.setNetUpdate(stream,25,false,nullptr,precision);
        const auto& decoded=rotationNetworkUpdates(receiver)[0];
        check(decoded.rotation[0]==-180&&decoded.rotation[1]==0&&decoded.rotation[2]==180,"real rotation decode");
        check(decoded.speed[0]==-16&&decoded.speed[1]==0&&decoded.speed[2]==48,"real speed decode");
        check(decoded.excessInput==0&&!stream.hasError(),"stored-magnitude deadzone and complete stream");
        check(stream.getBitPosition()==7+6*width+16,"receiver consumes complete payload");
    }
    unsigned char small[1]={}; io::BitStream overflow(small,sizeof small);
    check(!sender.getNetUpdate(overflow,nullptr,127,io::StatePrecisionFull)&&!overflow.hasError(),"sender clears overflow and refuses success");
    std::printf("network state fixture: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
int main(int argc,char** argv)
{
    if (argc==2 && std::strcmp(argv[1],"--truncated")==0) return fixture(true);
#if !defined(_WIN32)
    return runFixtureBlocks(argc,argv,"network state fixture",{{"replay",[]{fixture(false);}}},checks,failures);
#else
    return fixture(false);
#endif
}
