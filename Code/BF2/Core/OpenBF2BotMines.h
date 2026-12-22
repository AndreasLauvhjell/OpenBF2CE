// [CHOSEN, not recovered] Personal mod: tuning for bot C4 detonation and bot claymore / AT mine
// placement, set by the openbf2.sv.ai.c4.* and openbf2.sv.ai.mines.* console properties on the
// dedicated server (Game/Main/OpenBF2Console.cpp).
// The block lives in the host image and is shared with the AI DLL the same way retail shares DebugOn:
// the host registers the pointer as the "OpenBF2BotMines" singleton (Core/Module.cpp) and the DLL's
// initDll rebinds its own pointer to it (Core/DllModule.cpp). Until then, and when a host has no such
// singleton, each image uses its own defaults (Core/Debug.cpp).
// Readers: AI/AIDLL/AI/AIBotBehaviour/BBC4.cpp, AI/AIDLL/AI/AIBotBehaviourPattern/BBPC4.cpp,
// AI/AIDLL/AI/AIBot/BotMain.cpp (C4 memory time), AI/AIDLL/AI/Main/BotMines.h and
// AI/AIDLL/AI/AIBotActionPlan/BAPAMoveToObjectFinding.cpp (C4 / mine sprint).

#ifndef CORE_OPENBF2BOTMINES_H
#define CORE_OPENBF2BOTMINES_H

namespace dice {
namespace hfe {

struct BotMineTuning
{
    bool  c4Improved;         // openbf2.sv.ai.c4.improved: 0 = retail BBC4 placement and detonation
    float c4TriggerRadius;    // openbf2.sv.ai.c4.triggerRadius: enemy this close to the charge blows it
    float c4SafeRadius;       // openbf2.sv.ai.c4.safeRadius: no friendly (the bot included) this close
    float c4LifeTime;         // openbf2.sv.ai.c4.lifeTime: seconds the bot remembers its charge (retail 240)
    float c4PlaceMin;         // openbf2.sv.ai.c4.placeMin: charge distance from the flag centre, metres
    float c4PlaceMax;         // openbf2.sv.ai.c4.placeMax
    bool  mines;              // openbf2.sv.ai.mines.enabled: bots place claymores and AT mines
    int   claymoresPerFlag;   // openbf2.sv.ai.mines.claymoresPerFlag: per side and control point
    int   atMinesPerFlag;     // openbf2.sv.ai.mines.atMinesPerFlag
    float claymoreMin;        // openbf2.sv.ai.mines.claymoreMin / claymoreMax: distance from the flag
    float claymoreMax;
    float atMineMin;          // openbf2.sv.ai.mines.atMineMin / atMineMax
    float atMineMax;
    float mineSpacing;        // openbf2.sv.ai.mines.spacing: minimum distance between bot mines
    float mineLifeTime;       // openbf2.sv.ai.mines.lifeTime: seconds a placed mine counts for its flag
    bool  log;                // openbf2.sv.ai.mines.log: the [AI mine] lines (default 0)
    float c4SprintDistance;   // openbf2.sv.ai.c4.sprintDistance: sprint at a C4 target closer than this (path metres)
    bool  ambush;             // openbf2.sv.ai.mines.ambush: engineer AT mine and sniper claymore ambushes
    float ambushMin;          // openbf2.sv.ai.mines.ambushMin / ambushMax: claymore ambush range to the enemy
    float ambushMax;
    float ambushRoadMin;      // openbf2.sv.ai.mines.ambushRoadMin / ambushRoadMax: AT mine road block range
    float ambushRoadMax;
    float ambushCloseMax;     // openbf2.sv.ai.mines.ambushCloseMax: AT mine close attack range
    float ambushAngle;        // openbf2.sv.ai.mines.ambushAngle: corridor half angle, degrees
    float ambushCooldown;     // openbf2.sv.ai.mines.ambushCooldown: seconds between one bot's ambushes
    float spawnMineChance;    // openbf2.sv.ai.mines.spawnChance: sniper claymore / engineer AT mine right after spawning on an owned flag
    float c4BridgeRadius;     // openbf2.sv.ai.c4.bridgeRadius: an intact bridge segment this close gets 2 C4
    float c4BridgeWaitChance; // openbf2.sv.ai.c4.bridgeWaitChance: wait for an enemy on the bridge (else blow at once)
    float c4FlagEscape;       // openbf2.sv.ai.c4.flagEscape: metres toward a friendly flag before lying down
    float c4VehicleRadius;    // openbf2.sv.ai.c4.vehicleRadius: enemy ground vehicle this close to the flag gets C4
    float c4ThreatRadius;     // openbf2.sv.ai.c4.threatRadius: enemies seen this close to the flag count as a threat
    float routeMineChance;    // openbf2.sv.ai.mines.routeChance: sniper / engineer drops one claymore / AT mine on the way from a friendly to an enemy flag (once per life)
    float routeClaymoreChance; // openbf2.sv.ai.mines.routeClaymoreChance: as routeChance, for snipers' claymores
};

extern BotMineTuning* openBf2BotMines;   // Core/Debug.cpp; never null

inline BotMineTuning& botMines() { return *openBf2BotMines; }

inline float clampMin(float v, float lo) { return v < lo ? lo : v; }
inline int   clampMin(int v, int lo)     { return v < lo ? lo : v; }

// Console accessors (values are clamped to sane ranges on set).
inline bool  getBotC4Improved()                { return botMines().c4Improved; }
inline void  setBotC4Improved(bool on)         { botMines().c4Improved = on; }
inline float getBotC4TriggerRadius()           { return botMines().c4TriggerRadius; }
inline void  setBotC4TriggerRadius(float m)    { botMines().c4TriggerRadius = clampMin(m, 0.0f); }
inline float getBotC4SafeRadius()              { return botMines().c4SafeRadius; }
inline void  setBotC4SafeRadius(float m)       { botMines().c4SafeRadius = clampMin(m, 0.0f); }
inline float getBotC4LifeTime()                { return botMines().c4LifeTime; }
inline void  setBotC4LifeTime(float s)         { botMines().c4LifeTime = clampMin(s, 10.0f); }
inline float getBotC4PlaceMin()                { return botMines().c4PlaceMin; }
inline void  setBotC4PlaceMin(float m)         { botMines().c4PlaceMin = clampMin(m, 0.0f); }
inline float getBotC4PlaceMax()                { return botMines().c4PlaceMax; }
inline void  setBotC4PlaceMax(float m)         { botMines().c4PlaceMax = clampMin(m, 0.0f); }
inline bool  getBotMinesEnabled()              { return botMines().mines; }
inline void  setBotMinesEnabled(bool on)       { botMines().mines = on; }
inline int   getBotClaymoresPerFlag()          { return botMines().claymoresPerFlag; }
inline void  setBotClaymoresPerFlag(int n)     { botMines().claymoresPerFlag = clampMin(n, 0); }
inline int   getBotAtMinesPerFlag()            { return botMines().atMinesPerFlag; }
inline void  setBotAtMinesPerFlag(int n)       { botMines().atMinesPerFlag = clampMin(n, 0); }
inline float getBotClaymoreMin()               { return botMines().claymoreMin; }
inline void  setBotClaymoreMin(float m)        { botMines().claymoreMin = clampMin(m, 0.0f); }
inline float getBotClaymoreMax()               { return botMines().claymoreMax; }
inline void  setBotClaymoreMax(float m)        { botMines().claymoreMax = clampMin(m, 0.0f); }
inline float getBotAtMineMin()                 { return botMines().atMineMin; }
inline void  setBotAtMineMin(float m)          { botMines().atMineMin = clampMin(m, 0.0f); }
inline float getBotAtMineMax()                 { return botMines().atMineMax; }
inline void  setBotAtMineMax(float m)          { botMines().atMineMax = clampMin(m, 0.0f); }
inline float getBotMineSpacing()               { return botMines().mineSpacing; }
inline void  setBotMineSpacing(float m)        { botMines().mineSpacing = clampMin(m, 0.0f); }
inline float getBotMineLifeTime()              { return botMines().mineLifeTime; }
inline void  setBotMineLifeTime(float s)       { botMines().mineLifeTime = clampMin(s, 10.0f); }
inline bool  getBotMinesLog()                  { return botMines().log; }
inline void  setBotMinesLog(bool on)           { botMines().log = on; }
inline float getBotC4SprintDistance()          { return botMines().c4SprintDistance; }
inline void  setBotC4SprintDistance(float m)   { botMines().c4SprintDistance = clampMin(m, 0.0f); }
inline bool  getBotAmbush()                    { return botMines().ambush; }
inline void  setBotAmbush(bool on)             { botMines().ambush = on; }
inline float getBotAmbushMin()                 { return botMines().ambushMin; }
inline void  setBotAmbushMin(float m)          { botMines().ambushMin = clampMin(m, 0.0f); }
inline float getBotAmbushMax()                 { return botMines().ambushMax; }
inline void  setBotAmbushMax(float m)          { botMines().ambushMax = clampMin(m, 0.0f); }
inline float getBotAmbushRoadMin()             { return botMines().ambushRoadMin; }
inline void  setBotAmbushRoadMin(float m)      { botMines().ambushRoadMin = clampMin(m, 0.0f); }
inline float getBotAmbushRoadMax()             { return botMines().ambushRoadMax; }
inline void  setBotAmbushRoadMax(float m)      { botMines().ambushRoadMax = clampMin(m, 0.0f); }
inline float getBotAmbushCloseMax()            { return botMines().ambushCloseMax; }
inline void  setBotAmbushCloseMax(float m)     { botMines().ambushCloseMax = clampMin(m, 0.0f); }
inline float getBotAmbushAngle()               { return botMines().ambushAngle; }
inline void  setBotAmbushAngle(float d)        { botMines().ambushAngle = clampMin(d, 1.0f); }
inline float getBotAmbushCooldown()            { return botMines().ambushCooldown; }
inline void  setBotAmbushCooldown(float s)     { botMines().ambushCooldown = clampMin(s, 0.0f); }
inline float getBotSpawnMineChance()           { return botMines().spawnMineChance; }
inline void  setBotSpawnMineChance(float p)    { botMines().spawnMineChance = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }
inline float getBotC4BridgeRadius()            { return botMines().c4BridgeRadius; }
inline void  setBotC4BridgeRadius(float m)     { botMines().c4BridgeRadius = clampMin(m, 0.0f); }
inline float getBotC4BridgeWaitChance()        { return botMines().c4BridgeWaitChance; }
inline void  setBotC4BridgeWaitChance(float p) { botMines().c4BridgeWaitChance = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }
inline float getBotC4FlagEscape()              { return botMines().c4FlagEscape; }
inline void  setBotC4FlagEscape(float m)       { botMines().c4FlagEscape = clampMin(m, 5.0f); }
inline float getBotC4VehicleRadius()           { return botMines().c4VehicleRadius; }
inline void  setBotC4VehicleRadius(float m)    { botMines().c4VehicleRadius = clampMin(m, 0.0f); }
inline float getBotC4ThreatRadius()            { return botMines().c4ThreatRadius; }
inline void  setBotC4ThreatRadius(float m)     { botMines().c4ThreatRadius = clampMin(m, 0.0f); }
inline float getBotRouteMineChance()           { return botMines().routeMineChance; }
inline void  setBotRouteMineChance(float p)    { botMines().routeMineChance = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }
inline float getBotRouteClaymoreChance()       { return botMines().routeClaymoreChance; }
inline void  setBotRouteClaymoreChance(float p) { botMines().routeClaymoreChance = p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p); }

} // namespace hfe
} // namespace dice

#endif // CORE_OPENBF2BOTMINES_H
