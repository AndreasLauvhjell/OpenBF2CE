// [TEMP] [CHOSEN, not recovered] Device-free golden packet and record checks.
#ifndef TESTS_RETAIL_RECORD_CHECKS_H
#define TESTS_RETAIL_RECORD_CHECKS_H
#include "../BF2/Game/MapList.h"
#include "../BF2/Game/Objects/Networkables/Networkables.h"
#include "../BF2/Scene/Object/ObjectPredicator.h"
#include "../BF2/VoipServer/VoipPackets.h"
namespace {
template<class Check> void checkRetailRecordChecks(Check check)
{
    using namespace dice::hfe;
    namespace P = BF2VoipPacketData;
    P::FullRoutingDataSet empty(nullptr);
    unsigned char zero[260] = {};
    check(std::memcmp(empty.players, zero, sizeof(zero)) == 0, "routing constructor clears all 65 slots");
    unsigned char payload[260];
    for (unsigned i = 0; i < sizeof(payload); ++i) payload[i] = static_cast<unsigned char>(i);
    P::FullRoutingDataSet copied(reinterpret_cast<const char*>(payload));
    check(std::memcmp(copied.players, payload, sizeof(payload)) == 0, "routing constructor copies entire payload");
    P::SetPlayerData data = {2, 1, 1, 0x1f, 0xbeef, 7};
    P::RoutingDataPlayer entry = {0xff, 0xa5, 0};
    copied.setData(&entry, data);
    check(entry.m_flags == 0xff && entry.m_reserved == 0xa5 && entry.m_sessionId == 0xbeef,
          "routing pack preserves reserved byte and does not mask squad bits");
    data.m_team = 1; data.m_isCommander = data.m_isSquadLeader = data.m_squadIndex = 0;
    copied.setData(&entry, data);
    copied.setData(nullptr, data);
    check(entry.m_flags == 0 && entry.m_reserved == 0xa5, "routing pack replaces old flags; null is accepted");

    TriggerableTargetNetworkable::UPDATE update;
    check(update.time == 0 && update.used == 0 && update.field14C == 0 && update.field154 == 0 &&
          update.position[0] == 0 && update.position[1] == 0 && update.position[2] == 0 &&
          update.rotation[0] == 0 && update.rotation[1] == 0 && update.rotation[2] == 0,
          "triggerable UPDATE initializes every logical field");
    world::PCOPredicator pred;
    pred.m_flags = 0x12345678;
    check(pred.getFlags() == 0x12345678 && pred.performCulling(nullptr), "PCO predicate owns mask and accepts culling");

    // ELF 0x08063189 reads an unsigned short; 0x0806304A writes the same bits.
    // [TEMP] Complete raw payload, including embedded NUL and map size 65535.
    const unsigned char block[] = {1,0,255,255,3,0,'a',0,'b',1,0,'m',255,255};
    MapList maps;
    maps.updateFromDataBlock(block, sizeof(block));
    const MapList::Entry* const map = maps.getEntry(0);
    check(maps.getCurrentMap() == 65535 && map && map->name == std::string("a\0b",3) &&
          map->gameMode == "m" && map->mapSize == 65535, "map-list raw readers preserve all bytes and unsigned size");
    unsigned char* const encoded = maps.generateDataBlock();
    check(std::memcmp(encoded, block, sizeof(block)) == 0, "map-list raw writers reproduce the payload");
    delete[] encoded;
}
}
#endif
