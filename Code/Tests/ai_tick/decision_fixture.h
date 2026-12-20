// [TEMP] [CHOSEN, not recovered] Drive the real get-in refusal and its radio queue.
#pragma once
namespace retail_seam { namespace access {
using RadioInboxes=std::vector<std::list<AIRadioMessageInfo>>;
RETAIL_MEMBER(RadioReceived,CommunicationAgent,RadioInboxes,m_receivedMessages)
}}
namespace decision_fixture {
struct Vehicle : squad_fixture_checks::InformationView {
    explicit Vehicle(IAIObject* object):InformationView(object) {}
    Vec3* alter=nullptr;
    Vec3& getPosition() override {if(alter)*alter={0,0,0};return position;}
};
static void run(Timer& timer,InformationManager& registry,AISettings& settings)
{
    settings.setMaxNBots(2); // BBChange allocates both per-bot arrays at construction.
    squad_fixture_checks::Object callerObject,vehicleObject;
    auto* caller=new squad_fixture_checks::InformationView(&callerObject);
    const unsigned handle=registry.getPool()->acquire(caller);
    Vehicle vehicle(&vehicleObject);CommunicationAgent radio(nullptr);
    BBChange behaviour(0,0,nullptr,nullptr,nullptr);
    auto& inbox=(radio.*member(retail_seam::access::RadioReceived{}))[1];
    inbox.emplace_back();
    unsigned different=0;
    for(unsigned i=0;i<128;++i)for(int direction:{-1,0,1}) {
        volatile float x=14.9f+i*.000137f,z=.37f;
        float y=std::sqrt(225.f-x*x-z*z);
        if(direction)y=std::nextafter(y,direction<0 ? 0.f:std::numeric_limits<float>::infinity());
        vehicle.position={x,y,z};caller->position={0,0,0};
        const long double square=squad_fixture_checks::squareInstructions(vehicle.position,caller->position);
        const bool expected=225.L>square;
        inbox.front().m_flag16=false;timer.time+=1;
        behaviour.denyGetIn(&vehicle,handle,&radio);
        CommunicationAgent::CAPrioMessage message={};
        const bool sent=radio.dequeueRadioMessage(message);
        equal("002036E6 production live distance refusal",sent,expected);
        equal("00203639 confirmation precedes distance",inbox.front().m_flag16,true);
        if(sent) {
            equal("00203724 refusal type",static_cast<int>(message.m_type),7);
            equal("00203724 refusal channel",static_cast<int>(message.m_channel),6);
            equal("00203724 refusal priority",message.m_priority,3u);
            equal("00203724 refusal receiver",message.m_receiverPlayerId,-1);
        }
        volatile float xx=x*x,yy=y*y,zz=z*z,xy=xx+yy,old=xy+zz;
        different+=expected!=(old<225.f);
    }
    equal("002036E6 corpus distinguishes scratch delta/product stores",different>0,true);
    caller->position={100,0,0};vehicle.position={0,0,0};vehicle.alter=&caller->position;
    inbox.front().m_flag16=false;timer.time+=1;
    behaviour.denyGetIn(&vehicle,handle,&radio);
    CommunicationAgent::CAPrioMessage message={};
    equal("0020368F production reads caller after vehicle callback",radio.dequeueRadioMessage(message),true);
    vehicle.alter=nullptr;vehicle.position.x=std::numeric_limits<float>::quiet_NaN();
    inbox.front().m_flag16=false;timer.time+=1;
    behaviour.denyGetIn(&vehicle,handle,&radio);
    equal("002036E6 unordered distance refuses radio",radio.dequeueRadioMessage(message),false);
}
struct Soldier : squad_fixture_checks::Object {
    std::vector<int>* trace=nullptr;
    unsigned getInformation(int side) override {if(side!=1)std::abort();trace->push_back(4);return 0;}
};
struct Player : squad_fixture_checks::Player {
    std::vector<int>* trace=nullptr;Soldier* soldier=nullptr;
    IAIObject* getSoldier() override {trace->push_back(3);return soldier;}
};
struct BailBot : BotProbe {
    explicit BailBot(io::PlayerInput& input):BotProbe(input) {}
    std::vector<int>* trace=nullptr;Player* player=nullptr;
    unsigned getCurrentEquipment() const override {trace->push_back(0);return 0;}
    int getSide() const override {trace->push_back(1);return 1;}
    IAIPlayer* getPlayer() const override {trace->push_back(2);return player;}
};
static void bail(io::PlayerInput& input,AISettings& settings)
{
    settings.setMaxNBots(2);BBChange behaviour(0,0,nullptr,nullptr,nullptr);
    std::vector<int> trace;Soldier soldier;Player player;BailBot bot(input);
    soldier.trace=&trace;player.trace=&trace;player.soldier=&soldier;bot.trace=&trace;bot.player=&player;
    equal("00203390 missing soldier declines bail",behaviour.isBailAllowed(&bot),false);
    equal("002032F7..00203362 production callback count",trace.size(),std::size_t(5));
    for(unsigned i=0;i<5;++i)equal("0020333E side precedes player and soldier callbacks",trace[i],static_cast<int>(i));
}
}
