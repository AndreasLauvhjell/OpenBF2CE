// [TEMP] [CHOSEN, not recovered] Real formation selection, waiting and normalization.
#pragma once
#include "formation_observer.h"
namespace formation_fixture {
using namespace squad_fixture_checks;
static void setDraw(unsigned draw)
{
    const auto right=[](unsigned v,unsigned n){unsigned x=v;for(unsigned i=0;i<32;++i)x=v^(x>>n);return x;};
    const auto left=[](unsigned v,unsigned n,unsigned mask){unsigned x=v;for(unsigned i=0;i<32;++i)x=v^((x<<n)&mask);return x;};
    unsigned value=right(draw,18);value=left(value,15,0xDB8B0000u);
    value=left(value,7,0x2B5B2500u);value=right(value,11);
    auto* random=AIRandom::m_instance;
    random->*member(retail_seam::access::RandomIndex{})=0;
    (random->*member(retail_seam::access::RandomState{}))[0]=value;
}
static void run(unsigned block,AISettings& settings)
{
    Game game;game.members=3;CommonSingletonServer::m_iaiGame=&game;
    settings.setMaxNBots(-1);auto* bots=new BotManager;IBotManager::instance=bots;
    Players players;Player player[3];
    for(int i=0;i<3;++i){player[i].id=i;players.entries[i]=&player[i];}
    CommonSingletonServer::m_iaiPlayerFactory=&players;
    auto* coordinator=new SquadCoordinator(0,0);coordinator->m_squadLeaderIndex=0;
    for(int i=0;i<3;++i) {
        auto* entry=new SquadMember(coordinator,&player[i],0,0,i);
        entry->m_request->m_handle=~0u;entry->m_bot=nullptr;
        entry->m_positionValid=true;entry->m_position={.13f,.37f,.91f};
        entry->m_estimatedArrival=300;coordinator->m_squadMembers.push_back(entry);
    }
    auto* formation=coordinator->m_formation;
    for(int i=0;i<3;++i) {
        formation->m_slots[i]->hasSquadMemberAssigned=true;
        formation->m_slots[i]->m_memberIndex=i;
    }
    coordinator->m_v108={.13f,.37f,.91f};coordinator->m_v28={0,0,0};
    if(block==84) {
        unsigned different=0;
        for(unsigned i=0;i<128;++i) {
            volatile float x=.13f+i*.00137f,z=.91f+i*.007f;
            const Vec3 point={x,.37f,z};
            coordinator->m_squadMembers[1]->m_position=point;
            coordinator->m_squadMembers[2]->m_position=point;
            const long double square=squareInstructions(point,coordinator->m_v108);
            volatile float first=square;
            // 001AAF99 compares each live square with the float best. An
            // identical later point replaces an upward-rounded first best.
            const int expected=static_cast<long double>(first)>square ? 2:1;
            equal("001AAF99 production closest-slot comparison",formation->getClosestSlotIndex(0),expected);
            different+=expected==2;
        }
        equal("001AAF99 corpus distinguishes comparison before store",different>0,true);
        for(int i=1;i<3;++i)coordinator->m_squadMembers[i]->m_position.x=std::numeric_limits<float>::quiet_NaN();
        equal("001AAF9B unordered candidates have no closest slot",formation->getClosestSlotIndex(0),-1);
        return;
    }
    if(block==85) {
        formation->m_slots[2]->hasSquadMemberAssigned=false;
        auto* slot=formation->m_slots[1];auto* entry=coordinator->m_squadMembers[1];
        unsigned different=0;
        for(unsigned i=0;i<128;++i) {
            volatile float x=.13f+i*.00137f;
            entry->m_position={x,.37f,.91f};coordinator->m_v108=entry->m_position;
            const long double square=squareInstructions(entry->m_position,{0,0,0});
            volatile float stored=square;
            const bool expected=static_cast<long double>(stored)>square;
            slot->m_b24=true;slot->m_i28=1000;
            formation->updateWaitForSquadMembers(0);
            equal("001AB203 production stored-member/live-squad comparison",slot->m_b24,expected);
            equal("001AB233 production movement flag",formation->m_b36,!expected);
            different+=expected;
        }
        equal("001AB203 corpus distinguishes two stored distances",different>0,true);
        entry->m_position={2,0,0};coordinator->m_v108={1,0,0};
        slot->m_b24=false;slot->m_i28=0;setDraw(66921831u);
        volatile double time=.37;volatile float ten=10,scale=0x1p-32f;
        const unsigned long long draw=66921831u;float storedTime,expected;
        __asm__ volatile("fildll %2; fmuls %3; fmuls %4; fadds %4; "
            "fldl %5; fstps %0; flds %0; faddp; fstps %1"
            :"=&m"(storedTime),"=m"(expected):"m"(draw),"m"(scale),"m"(ten),"m"(time)
            :"st","st(1)");
        equal("001AB2E6 instruction deadline",expected,0x1.50d37ap+3f);
        formation->updateWaitForSquadMembers(time);
        equal("001AB2E6 production random deadline",slot->m_i28,expected);
        equal("001AB25B production wait starts",slot->m_b24,true);
        equal("001AB251 production waits before moving",formation->m_b36,false);
        return;
    }
    auto* slot=formation->m_slots[0];slot->m_offset={0,0,0};
    unsigned different=0;
    for(unsigned i=0;i<128;++i) {
        volatile float x=.13f+i*.00137f,y=.91f;float expected;
        __asm__ volatile("flds %2; fmul %%st; flds %1; fmul %%st; faddp; fsqrt; "
            "fld1; .byte 0xde,0xf1; fmuls %2; fstps %0"
            :"=m"(expected):"m"(x),"m"(y):"st","st(1)");
        formation->m_forward={x,y};retail_seam::ai_tick::formationAcosCalls=0;
        Vec3 position={};
        equal("001AC81E production leader slot",formation->getSlotWorldPos(0,position),true);
        equal("001AC75F production normalized argument",retail_seam::ai_tick::formationAcosArgument,expected);
        equal("001AC75F production acos call",retail_seam::ai_tick::formationAcosCalls,1u);
        equal("001AC814 production zero-offset position",position.x,coordinator->m_v108.x);
        volatile float xx=x*x,yy=y*y,sum=xx+yy,inverse=1.f/std::sqrt(sum),old=y*inverse;
        different+=old!=expected;
    }
    equal("001AC9AE corpus distinguishes stored reciprocal",different>0,true);
    formation->m_forward={std::numeric_limits<float>::quiet_NaN(),.37f};Vec3 position={};
    formation->getSlotWorldPos(0,position);
    equal("001AC752 production unordered clamp propagates",std::isnan(retail_seam::ai_tick::formationAcosArgument),true);
    equal("001AC814 production unordered X",std::isnan(position.x),true);
    equal("001AC81B production unordered Z",std::isnan(position.z),true);
    equal("001AC818 height is independent of unordered rotation",position.y,coordinator->m_v108.y);
    formation->m_forward={0,1};coordinator->m_squadMembers[0]->m_position={17,.13f,.37f};
    different=0;
    for(unsigned i=0;i<4096;++i) {
        volatile float x=(i+1)*(.03f/4096),y=std::sqrt(.001f-x*x);
        coordinator->m_v108={x,y,0};
        const long double square=squareInstructions(coordinator->m_v108,{0,0,0});
        const bool fallback=static_cast<long double>(.001f)>square;
        formation->getSlotWorldPos(0,position);
        equal("001AC625 production live squad-position gate",position.x,fallback ? 17.f:float(x));
        volatile float xx=x*x,yy=y*y,old=xx+yy;
        different+=fallback!=(old<.001f);
    }
    equal("001AC625 corpus distinguishes stored position square",different>0,true);
}
}
