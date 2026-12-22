// [CHOSEN, not recovered] Personal mod: the bot aircraft sortie log (see OpenBF2AiPlaneSortieLog.h). No
// retail image has it. Dedicated server image only. Logging only.
//
// Lines (stderr, numbers with at most one decimal; every line has p= and t=):
//
//   [AI plane] ev=sortie p= t= team= id= bot= veh= dur= airborneSec= attackSec= idleSec= maxSpeed=
//       avgSpeed= pullUps= climbLimitSec= minAgl= outsideCentre= returns= passes= kills= kGun= kMis=
//       kBomb= kOth= kInf= kVeh= kAir= tkKills= end= killer= oob=
//       one line when an AI pilot's sortie in a jet (vehicle category 2) ends
//   [AI plane] ev=heliSortie <same fields>   the same for a helicopter (category 3); the fields the
//       AIDLL fills from the jet controller (attackSec idleSec pullUps climbLimitSec outsideCentre
//       returns passes) print "-"; after oob= it appends heliClass= seatsStart= avgTravelSpeed= slow10s=
//       turnSlowed= climbCutSec= hitType= gunnerKills= aimSec=:
//         heliClass      attack / transport / other / - (AIDLL: the pilot seat's AI equipment type,
//                        Helicopter / TransportHelicopter; "-" when moveToPoint never ran)
//         seatsStart     players seated in the helicopter when the bot pilot's sortie started
//         avgTravelSpeed mean speed (m/s) of moveToPoint calls while airborne and more than 50 m
//                        (horizontal) from the move goal, or "-"; calls made by aimAtDirection
//                        are not counted (see aimSec)
//         slow10s        1 Hz seconds above 5 m over the terrain and below 10 m/s
//         turnSlowed     moveToPoint turn slow-downs (heading error > heliTurnSlowAngle), counted per run
//         climbCutSec    seconds of moveToPoint calls with altitudeFactor > 0.5
//         hitType        as jetDestroyed when the helicopter was destroyed during the sortie, else "-"
//         gunnerKills    enemy kills by the other seats of the helicopter during the sortie
//         aimSec         seconds of moveToPoint calls made by aimAtDirection (aiming turns)
//   [AI plane] ev=crashSnap p= t= team= id= veh= i= dt= pos= agl= ahm= terr= spd= vs= pitch= bank=
//       wantedBank= altF= thr= stick= plan= beh= tgt=
//       up to 10 lines (1 Hz ring of the last 10 airborne seconds, i=0 oldest) before the sortie line
//       of a jet sortie that ends by death (crash, midair, shotdown, tk) or outside the combat area
//   [AI plane] ev=jetDestroyed p= t= team= id= veh= pilot= pilotAlive= hitType= pos=
//       one line for every jet that is destroyed, flown by a bot or not
//   [AI plane] ev=nearMiss p= t= team1= veh1= p2= team2= veh2= dist= pos=
//       two airborne aircraft, at least one AI-piloted, within 30 m; at most 1 per pair per 10 s
//   [AI plane] ev=returnCentre / ev=pass   printed by OpenBF2AiPlaneSortieStats (AIDLL or here)
//
// Sources of each fact:
// - clock t=: WorldPref::getWorldTime (bf2 ia32 0x83D2730 returns mWorldTime), published in the
//   sortie block every frame for the AIDLL lines.
// - sortie start: ECGame 9 from GameServer::enterVehicle (the AI player in a jet's or helicopter's
//   root seat); id= = round-local counter per entry, restarted when the clock goes back (level load),
//   published as OpenBF2AiPlaneSortieStats::Entry::sortieId for the take-off log.
// - kills: ECGameLogic 3 (KilledByData) from serverGiveDamage. Weapon class from the name of the
//   template KilledByData::someObjTemplateId names (fillKilledByData: weapon->getTemplate()->getId()),
//   looked up with ObjectTemplateManager::getTemplate(unsigned int); victim class from the victim's
//   vehicle at the event (its default vehicle = infantry, category 2/3 = air, else vehicle).
// - jet deaths: openbf2PlaneSortieVehicleDied at the VehicleDestroyed script event.
// - 1 Hz samples: the jet's absolute transformation and its physics node speed; terrain height =
//   IAITerrain::getTerrainAltitude (BFTerrain, bf2 ia32 0x840BFA0: max of ground and water).
// - controller fields (wantedBank altF thr stick plan beh tgt ahm), minAgl, pullUps, climbLimitSec,
//   attackSec, idleSec, returns: OpenBF2AiPlaneSortieStats, written by AIDLL PlaneControl and BBPFire3d.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "OpenBF2AiPlaneSortieLog.h"

#include "../../AI/AIInterface/BFKnowledge/BFTerrain.h"
#include "../../AI/AIInterface/OpenBF2AiPlaneSortieStats.h"
#include "../../Core/ClassManager.h"
#include "../../Core/EventManager.h"
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Core/WeakPtr.h"
#include "../GameEvents/KilledByEvent.h"
#include "../IEventListener.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IPlayerControlObjectTemplate.h"
#include "../Objects/ObjectLayoutAccess.h"
#include "../../Physics/IPhysicsNode.h"
#include "../../Physics/Material.h"
#include "../../Physics/MaterialManager.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;
namespace world { extern IBase* materialManager; }   // Core/Globals.cpp

namespace {

using world::IObject;
using world::IPlayer;
typedef OpenBF2AiPlaneSortieStats Stats;

// ECGame / ECGameLogic event ids this log listens to (posted by GameServer / GameLogicDamage).
const unsigned int kEventEnterVehicle = 9;    // ECGame, userData = IPlayer*
const unsigned int kEventExitVehicle = 11;    // ECGame, userData = IPlayer*
const unsigned int kEventKilledBy = 3;        // ECGameLogic, userData = KilledByData*

// IPlayerControlObjectTemplate::getVehicleCategory values (CombatArea: 5 = "categories 2 and 3").
const int kVehicleCategoryAir = 2;
const int kVehicleCategoryHelicopter = 3;

/// A bot leaving its aircraft alive below this speed (m/s) has landed, at or above it it bailed out.
const float kLandedSpeed = 15.0f;
/// [CHOSEN, not recovered] Airborne for the 1 Hz samples: above this height over the terrain (m) and at
/// or above kLandedSpeed (a jet parked on a carrier deck is not airborne).
const float kAirborneAgl = 5.0f;
/// [CHOSEN, not recovered] heliSortie slow10s: airborne (above kAirborneAgl) below this speed (m/s).
const float kHeliSlowSpeed = 10.0f;
/// Near-miss distance (m) and the repeat interval per pair (s).
const float kNearMissDistance = 30.0f;
const double kNearMissRepeat = 10.0;
/// Samples in the crash snapshot ring (1 Hz).
const int kRing = 10;
/// A controller value older than this (s) prints "-" in a snapshot sample.
const double kControlStale = 2.0;

struct Sample
{
    double t;
    float pos[3];
    float agl, ahm, terr, speed, vs, pitch, bank;
    bool control;   // the controller fields below are fresh
    float wantedBank, altitudeFactor, throttle, stickPitch, stickRoll;
    char plan[Stats::kTagLength];
    char behaviour[Stats::kTagLength];
    char target[Stats::kTagLength];
};

struct Sortie
{
    bool open;
    bool heli;
    WeakPtr<IObject> jet;
    IObject* jetRoot;           // identity only, never dereferenced (the WeakPtr guards access)
    int team;
    int id;
    std::string bot;
    std::string vehicle;
    double start;
    int kills, kGun, kMissile, kBomb, kOther, kInfantry, kVehicle, kAir, teamKills;
    float airborneSec, maxSpeed, distance, minAgl;
    // helicopter only (appended heliSortie fields)
    int seatsStart;             // occupied seats of the helicopter when the pilot's sortie started
    float slowSec;              // 1 Hz seconds above kAirborneAgl and below kHeliSlowSpeed
    int gunnerKills;            // enemy kills by the other seats of the same helicopter
    const char* hitTypeAtDeath; // hitType when the helicopter was destroyed, "-" = not destroyed
    double lastSample;
    Sample ring[kRing];
    int ringCount, ringNext;
};

Sortie g_sorties[Stats::kMaxPlayers];
Stats g_stats;                                       // zero-initialised static storage
std::map<unsigned int, int> g_lastPilot;             // jet object id -> last bot pilot's player id
bool g_installed = false;
bool g_published = false;
bool g_enabled = false;                              // openbf2.sv.ailog.plane
int g_nextSortieId = 0;
double g_lastClock = 0.0;
double g_lastTick = 0.0;

struct Track { float pos[3]; double t; };
std::map<unsigned int, Track> g_tracks;                         // aircraft object id -> last 1 Hz sample
std::map<std::pair<unsigned int, unsigned int>, double> g_nearMisses;   // pair -> clock of last line

double now() { return WorldPref::getWorldTime(); }

/// The terrain interface the server registers (BFTerrain), or null between levels.
const ai::IAITerrain* terrain()
{
    return classManager ? static_cast<const ai::IAITerrain*>(classManager->getSimpleSingleton(std::string("IAITerrain")))
                        : 0;
}

/// The vehicle category of an object's own template, or -1 for an object that is no vehicle.
int vehicleCategory(const IObject* object)
{
    if (!object || !object->getTemplate())
        return -1;
    const world::IPlayerControlObjectTemplate* const pco =
        static_cast<const world::IPlayerControlObjectTemplate*>(
            object->getTemplate()->queryInterface(world::IID_IPlayerControlObjectTemplate));
    return pco ? pco->getVehicleCategory() : -1;
}

bool isAircraftCategory(int category)
{
    return category == kVehicleCategoryAir || category == kVehicleCategoryHelicopter;
}

/// The aircraft a seat object belongs to (its root, when that is a jet or a helicopter), or null.
IObject* aircraftOf(const IObject* seat)
{
    if (!seat)
        return 0;
    IObject* const root = world::getRootParent(seat);
    return isAircraftCategory(vehicleCategory(root)) ? root : 0;
}

/// The jet a seat object belongs to (its root, when that is a vehicle of category 2), or null.
IObject* jetOf(const IObject* seat)
{
    if (!seat)
        return 0;
    IObject* const root = world::getRootParent(seat);
    return vehicleCategory(root) == kVehicleCategoryAir ? root : 0;
}

bool isAircraft(const IObject* object)
{
    return object && isAircraftCategory(vehicleCategory(world::getRootParent(object)));
}

world::IPlayerControlObject* pcoOf(const IObject* object)
{
    return object ? static_cast<world::IPlayerControlObject*>(
                        object->queryInterface(world::IID_IPlayerControlObject))
                  : 0;
}

/// The player in the aircraft's root seat (the pilot), or null.
IPlayer* pilotOf(const IObject* jet)
{
    world::IPlayerControlObject* const pco = pcoOf(jet);
    return pco ? pco->getOccupingPlayer() : 0;
}

/// The number of players seated anywhere in `aircraft` (the pilot included).
int occupiedSeats(const IObject* aircraft)
{
    if (!aircraft || !world::playerManager)
        return 0;
    int count = 0;
    const std::list<IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
        if (*it && aircraftOf((*it)->getVehicle()) == aircraft)
            ++count;
    return count;
}

/// A name as one log token: spaces become underscores, an empty name becomes "-".
std::string token(const std::string& name)
{
    if (name.empty())
        return "-";
    std::string out = name;
    for (std::string::size_type i = 0; i < out.size(); ++i)
        if (out[i] == ' ' || out[i] == '\t')
            out[i] = '_';
    return out;
}

std::string templateName(const IObject* object)
{
    return object && object->getTemplate() ? token(object->getTemplate()->getName()) : "-";
}

Sortie* openSortie(int playerId)
{
    if (playerId < 0 || playerId >= Stats::kMaxPlayers)
        return 0;
    Sortie& sortie = g_sorties[playerId];
    return sortie.open ? &sortie : 0;
}

float speedOf(IObject* object, float* vertical)
{
    if (vertical)
        *vertical = 0.0f;
    const world::IPhysicsNode* const node = object ? static_cast<const world::IPhysicsNode*>(
                                                         world::object_detail::LayoutAccess::physicsNode(object))
                                                   : 0;
    if (!node)
        return 0.0f;
    const Vec3& v = node->getPositionalSpeed();
    if (vertical)
        *vertical = v.y;
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

/// [CHOSEN, not recovered] Weapon class by the weapon template's name (vanilla names: *Bomb*, *Launcher*,
/// *Sidewinder*, *Gun*, ...). Returns 1 gun, 2 missile/rocket, 3 bomb, 0 unknown.
int weaponClass(unsigned int templateId)
{
    if (!templateId || !world::objectTemplateManager)
        return 0;
    const world::IObjectTemplate* const weapon = world::objectTemplateManager->getTemplate(templateId);
    if (!weapon)
        return 0;
    std::string name = weapon->getName();
    for (std::string::size_type i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    const char* const bombs[] = {"bomb", "jdam", "lgb", "kab"};
    const char* const missiles[] = {"missile", "missle", "launcher", "sidewinder", "maverick", "hellfire",
                                    "rocket", "hydra"};
    const char* const guns[] = {"gun", "cannon", "gsh", "vulcan", "m61", "gau"};
    for (unsigned int i = 0; i < sizeof(bombs) / sizeof(bombs[0]); ++i)
        if (name.find(bombs[i]) != std::string::npos)
            return 3;
    for (unsigned int i = 0; i < sizeof(missiles) / sizeof(missiles[0]); ++i)
        if (name.find(missiles[i]) != std::string::npos)
            return 2;
    for (unsigned int i = 0; i < sizeof(guns) / sizeof(guns[0]); ++i)
        if (name.find(guns[i]) != std::string::npos)
            return 1;
    return 0;
}

/// 0 infantry, 1 ground or sea vehicle, 2 aircraft.
int victimClass(IPlayer* victim)
{
    IObject* const vehicle = victim->getVehicle();
    if (!vehicle || vehicle == victim->getDefaultVehicle())
        return 0;
    return isAircraft(vehicle) ? 2 : 1;
}

/// Prints one crash snapshot sample line.
void printSample(int playerId, const Sortie& sortie, int index, const Sample& s, double end)
{
    char control[96];
    if (s.control)
        std::snprintf(control, sizeof(control), "wantedBank=%.2f altF=%.2f thr=%.2f stick=%.2f/%.2f",
                      s.wantedBank, s.altitudeFactor, s.throttle, s.stickPitch, s.stickRoll);
    else
        std::snprintf(control, sizeof(control), "wantedBank=- altF=- thr=- stick=-");
    char ahm[16] = "-";
    if (s.ahm < Stats::noAgl())
        std::snprintf(ahm, sizeof(ahm), "%.0f", s.ahm);
    std::fprintf(stderr,
                 "[AI plane] ev=crashSnap p=%d t=%.1f team=%d id=%d veh=%s i=%d dt=%.1f pos=%.0f,%.0f,%.0f agl=%.0f "
                 "ahm=%s terr=%.0f spd=%.0f vs=%.0f pitch=%.0f bank=%.0f %s plan=%s beh=%s tgt=%s\n",
                 playerId, g_stats.clock, sortie.team, sortie.id, sortie.vehicle.c_str(), index, end - s.t,
                 s.pos[0], s.pos[1], s.pos[2], s.agl, ahm, s.terr, s.speed, s.vs, s.pitch, s.bank, control,
                 s.control ? s.plan : "-", s.behaviour, s.control ? s.target : "-");
}

/// Prints the sortie line (and the snapshot before it) and closes the sortie.
void endSortie(int playerId, const char* end, const IPlayer* killer, bool outsideWorld)
{
    Sortie* const sortie = openSortie(playerId);
    if (!sortie)
        return;
    const Stats::Entry& entry = g_stats.players[playerId];
    const bool died = std::strcmp(end, "crash") == 0 || std::strcmp(end, "midair") == 0
                   || std::strcmp(end, "shotdown") == 0 || std::strcmp(end, "tk") == 0;

    if (!sortie->heli)
    {
        g_stats.endReturn(playerId, sortie->team, "sortie");
        g_stats.endPass(playerId, sortie->team, "abort", died ? "death" : "left");
    }

    if (g_enabled && !sortie->heli && (died || outsideWorld))
    {
        const int first = sortie->ringCount < kRing ? 0 : sortie->ringNext;
        for (int i = 0; i < sortie->ringCount; ++i)
            printSample(playerId, *sortie, i, sortie->ring[(first + i) % kRing], g_stats.clock);
    }

    const double duration = g_stats.clock - sortie->start;
    // minAgl: the AIDLL's per-control-tick value for a jet, else the 1 Hz server value
    const float lowest = !sortie->heli && entry.minAgl < Stats::noAgl() ? entry.minAgl : sortie->minAgl;
    char minAgl[16] = "-";
    if (lowest < Stats::noAgl())
        std::snprintf(minAgl, sizeof(minAgl), "%.0f", lowest);
    char avgSpeed[16] = "-";
    if (sortie->airborneSec > 0.0f)
        std::snprintf(avgSpeed, sizeof(avgSpeed), "%.0f", sortie->distance / sortie->airborneSec);
    char control[160];
    if (sortie->heli)
        std::snprintf(control, sizeof(control),
                      "attackSec=- idleSec=- maxSpeed=%.0f avgSpeed=%s pullUps=- climbLimitSec=- minAgl=%s "
                      "outsideCentre=- returns=- passes=-",
                      sortie->maxSpeed, avgSpeed, minAgl);
    else
        std::snprintf(control, sizeof(control),
                      "attackSec=%.0f idleSec=%.0f maxSpeed=%.0f avgSpeed=%s pullUps=%d climbLimitSec=%.1f "
                      "minAgl=%s outsideCentre=%.1f returns=%d passes=%d",
                      entry.attackSec, entry.idleSec, sortie->maxSpeed, avgSpeed, entry.pullUps, entry.climbLimitSec,
                      minAgl, entry.returnSeconds, entry.returns, entry.passes);
    // heliSortie only: fields appended after oob= (heliClass .. gunnerKills); a jet line ends at oob=
    char heli[224] = "";
    if (sortie->heli)
    {
        const char* const classes[] = {"-", "attack", "transport", "other"};
        const char* const heliClass =
            entry.heliClass >= 0 && entry.heliClass <= 3 ? classes[entry.heliClass] : "-";
        char travel[16] = "-";
        if (entry.heliTravelSec > 0.0f)
            std::snprintf(travel, sizeof(travel), "%.0f", entry.heliTravelDist / entry.heliTravelSec);
        std::snprintf(heli, sizeof(heli),
                      " heliClass=%s seatsStart=%d avgTravelSpeed=%s slow10s=%.0f turnSlowed=%d climbCutSec=%.1f "
                      "hitType=%s gunnerKills=%d aimSec=%.1f",
                      heliClass, sortie->seatsStart, travel, sortie->slowSec, entry.heliTurnSlowed,
                      entry.heliClimbCutSec, sortie->hitTypeAtDeath, sortie->gunnerKills, entry.heliAimSec);
    }
    if (g_enabled)
    {
        std::fprintf(stderr,
                     "[AI plane] ev=%s p=%d t=%.1f team=%d id=%d bot=%s veh=%s dur=%.1f airborneSec=%.0f %s kills=%d "
                     "kGun=%d kMis=%d kBomb=%d kOth=%d kInf=%d kVeh=%d kAir=%d tkKills=%d end=%s killer=%s oob=%d%s\n",
                     sortie->heli ? "heliSortie" : "sortie", playerId, g_stats.clock, sortie->team, sortie->id,
                     sortie->bot.c_str(), sortie->vehicle.c_str(), duration > 0.0 ? duration : 0.0,
                     sortie->airborneSec, control, sortie->kills, sortie->kGun, sortie->kMissile, sortie->kBomb,
                     sortie->kOther, sortie->kInfantry, sortie->kVehicle, sortie->kAir, sortie->teamKills, end,
                     killer ? token(killer->getName()).c_str() : "-", outsideWorld ? 1 : 0, heli);
        std::fflush(stderr);
    }
    sortie->open = false;
    sortie->jet = WeakPtr<IObject>();
    sortie->jetRoot = 0;
    g_stats.players[playerId].sortieId = 0;       // the AIDLL stops writing this player's entry
    g_stats.players[playerId].heliSortieId = 0;
}

/// The end of a pilot killed by `killer` (null = no killer), from the killer's side.
const char* endByKiller(const IPlayer* pilot, const IPlayer* killer)
{
    if (!killer || killer == pilot)
        return "crash";
    return killer->getTeam() == pilot->getTeam() ? "tk" : "shotdown";
}

void onEnterVehicle(IPlayer* player)
{
    if (!player)
        return;
    const int id = player->getId();
    IObject* const aircraft = aircraftOf(player->getVehicle());
    if (Sortie* const sortie = openSortie(id))
    {
        if (aircraft && aircraft == sortie->jetRoot && pilotOf(aircraft) == player)
            return;                                  // still the pilot of the same aircraft
        endSortie(id, "left", 0, player->getTimeOutSideWorld() > 0.0f);
    }
    if (!aircraft || !player->getIsAIPlayer() || pilotOf(aircraft) != player)
        return;
    if (id < 0 || id >= Stats::kMaxPlayers)
        return;

    Sortie& sortie = g_sorties[id];
    sortie.open = true;
    sortie.heli = vehicleCategory(aircraft) == kVehicleCategoryHelicopter;
    sortie.jet = aircraft->getWeakPtr();
    sortie.jetRoot = aircraft;
    sortie.team = player->getTeam();
    sortie.id = ++g_nextSortieId;
    sortie.bot = token(player->getName());
    sortie.vehicle = templateName(aircraft);
    sortie.start = g_stats.clock;
    sortie.kills = sortie.kGun = sortie.kMissile = sortie.kBomb = sortie.kOther = 0;
    sortie.kInfantry = sortie.kVehicle = sortie.kAir = sortie.teamKills = 0;
    sortie.airborneSec = sortie.maxSpeed = sortie.distance = 0.0f;
    sortie.minAgl = Stats::noAgl();
    sortie.seatsStart = occupiedSeats(aircraft);
    sortie.slowSec = 0.0f;
    sortie.gunnerKills = 0;
    sortie.hitTypeAtDeath = "-";
    sortie.lastSample = 0.0;
    sortie.ringCount = sortie.ringNext = 0;
    g_stats.reset(id, sortie.heli ? 0 : sortie.id);   // the AIDLL fills the jet fields of jet entries only
    if (sortie.heli)
        g_stats.players[id].heliSortieId = sortie.id; // and the heli* fields of helicopter entries
    else
        g_lastPilot[aircraft->getObjectId()] = id;
}

void onExitVehicle(IPlayer* player)
{
    if (!player)
        return;
    const int id = player->getId();
    Sortie* const sortie = openSortie(id);
    if (!sortie)
        return;
    const bool outsideWorld = player->getTimeOutSideWorld() > 0.0f;
    IObject* const jet = sortie->jet.get();
    if (!jet || !player->getIsAlive())
    {
        // A death without a KilledBy (round end, team change, kill command) or a jet that is gone.
        endSortie(id, "left", 0, outsideWorld);
        return;
    }
    endSortie(id, speedOf(jet, 0) < kLandedSpeed ? "landed" : "bailed", 0, outsideWorld);
}

void onKilledBy(const KilledByData* data)
{
    if (!data || !world::playerManager)
        return;
    IPlayer* const victim = world::playerManager->getPlayerFromId(data->victimPlayerId);
    IPlayer* const killer =
        data->isKillerPlayerAlive ? world::playerManager->getPlayerFromId(data->killerPlayerId) : 0;

    // a kill credited to a bot that is still in the aircraft of its open sortie
    if (killer && victim && killer != victim)
    {
        Sortie* const sortie = openSortie(killer->getId());
        if (sortie && aircraftOf(killer->getVehicle()) == sortie->jetRoot)
        {
            if (killer->getTeam() == victim->getTeam())
                ++sortie->teamKills;
            else
            {
                ++sortie->kills;
                switch (weaponClass(data->someObjTemplateId))
                {
                case 1: ++sortie->kGun; break;
                case 2: ++sortie->kMissile; break;
                case 3: ++sortie->kBomb; break;
                default: ++sortie->kOther; break;
                }
                switch (victimClass(victim))
                {
                case 0: ++sortie->kInfantry; break;
                case 1: ++sortie->kVehicle; break;
                default: ++sortie->kAir; break;
                }
            }
        }
    }

    // an enemy killed from another seat of a helicopter with an open bot pilot sortie (heliSortie gunnerKills)
    if (killer && victim && killer != victim && killer->getTeam() != victim->getTeam())
    {
        IObject* const aircraft = aircraftOf(killer->getVehicle());
        IPlayer* const pilot = aircraft ? pilotOf(aircraft) : 0;
        Sortie* const sortie = pilot && pilot != killer ? openSortie(pilot->getId()) : 0;
        if (sortie && sortie->heli && sortie->jetRoot == aircraft)
            ++sortie->gunnerKills;
    }

    // a pilot killed while the aircraft lives on (an aircraft death already ended the sortie)
    if (victim && openSortie(victim->getId()))
        endSortie(victim->getId(), endByKiller(victim, killer), killer, victim->getTimeOutSideWorld() > 0.0f);
}

/// One 1 Hz sample of an open sortie: airborne time and speeds, and the crash snapshot ring for jets.
void sampleSortie(int playerId, Sortie& sortie, const ai::IAITerrain* ground, double dt)
{
    IObject* const jet = sortie.jet.get();
    if (!jet)
        return;
    const Mat4& m = jet->getAbsoluteTransformation();
    const float x = m.m[12], y = m.m[13], z = m.m[14];
    const float terr = ground ? ground->getTerrainAltitude(x, z) : 0.0f;
    const float agl = y - terr;
    float vs = 0.0f;
    const float speed = speedOf(jet, &vs);
    if (sortie.heli && ground && agl > kAirborneAgl && speed < kHeliSlowSpeed)
        sortie.slowSec += static_cast<float>(dt);
    const bool airborne = ground && agl > kAirborneAgl && speed >= kLandedSpeed;
    if (!airborne)
        return;
    sortie.airborneSec += static_cast<float>(dt);
    sortie.distance += static_cast<float>(speed * dt);
    if (speed > sortie.maxSpeed)
        sortie.maxSpeed = speed;
    if (agl < sortie.minAgl)
        sortie.minAgl = agl;
    if (sortie.heli)
        return;

    Stats::Entry& entry = g_stats.players[playerId];
    if (entry.passOpen && g_stats.clock - entry.passLastAim > Stats::passGap())
        g_stats.endPass(playerId, sortie.team, "timeout", "timeout");

    Sample& s = sortie.ring[sortie.ringNext];
    sortie.ringNext = (sortie.ringNext + 1) % kRing;
    if (sortie.ringCount < kRing)
        ++sortie.ringCount;
    const float toDegrees = 57.29578f;
    s.t = g_stats.clock;
    s.pos[0] = x;
    s.pos[1] = y;
    s.pos[2] = z;
    s.agl = agl;
    s.terr = terr;
    s.speed = speed;
    s.vs = vs;
    const float forwardY = m.m[9] < -1.0f ? -1.0f : (m.m[9] > 1.0f ? 1.0f : m.m[9]);
    s.pitch = std::asin(forwardY) * toDegrees;
    s.bank = std::atan2(m.m[1], m.m[5]) * toDegrees;   // right.y over up.y: + = right wing up
    s.control = entry.controlTime > 0.0 && g_stats.clock - entry.controlTime <= kControlStale;
    s.ahm = s.control ? entry.ahm : Stats::noAgl();
    s.wantedBank = entry.wantedBank;
    s.altitudeFactor = entry.altitudeFactor;
    s.throttle = entry.throttle;
    s.stickPitch = entry.stickPitch;
    s.stickRoll = entry.stickRoll;
    Stats::copy(s.plan, entry.plan);
    Stats::copy(s.target, entry.target);
    if (!entry.airborne && s.control)
        Stats::copy(s.behaviour, "takeoff");
    else if (entry.returnOpen && g_stats.clock - entry.lastTick <= Stats::returnGap())
        Stats::copy(s.behaviour, "returnCentre");
    else
        Stats::copy(s.behaviour, s.control ? entry.behaviour : "-");
}

struct Flyer
{
    unsigned int objectId;
    IObject* aircraft;
    IPlayer* pilot;
    float pos[3];
    float prev[3];
    bool hasPrev;
};

/// Closest distance of two straight segments flown over the same interval (prev -> pos for both).
float closestApproach(const Flyer& a, const Flyer& b)
{
    float r0[3], r1[3];
    for (int i = 0; i < 3; ++i)
    {
        r1[i] = a.pos[i] - b.pos[i];
        r0[i] = a.hasPrev && b.hasPrev ? a.prev[i] - b.prev[i] : r1[i];
    }
    const float d[3] = {r1[0] - r0[0], r1[1] - r0[1], r1[2] - r0[2]};
    const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    float s = 1.0f;
    if (dd > 0.0f)
    {
        s = -(r0[0] * d[0] + r0[1] * d[1] + r0[2] * d[2]) / dd;
        s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
    }
    const float c[3] = {r0[0] + d[0] * s, r0[1] + d[1] * s, r0[2] + d[2] * s};
    return std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
}

/// 1 Hz: every airborne piloted aircraft against every other one.
void checkNearMisses(const ai::IAITerrain* ground)
{
    if (!world::playerManager || !ground)
        return;
    std::vector<Flyer> flyers;
    const std::list<IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        IPlayer* const player = *it;
        IObject* const aircraft = player ? aircraftOf(player->getVehicle()) : 0;
        if (!aircraft || pilotOf(aircraft) != player)
            continue;
        const Vec3& p = aircraft->getAbsolutePosition();
        if (p.y - ground->getTerrainAltitude(p.x, p.z) <= kAirborneAgl || speedOf(aircraft, 0) < kLandedSpeed)
            continue;
        Flyer f;
        f.objectId = aircraft->getObjectId();
        f.aircraft = aircraft;
        f.pilot = player;
        f.pos[0] = p.x;
        f.pos[1] = p.y;
        f.pos[2] = p.z;
        std::map<unsigned int, Track>::const_iterator track = g_tracks.find(f.objectId);
        f.hasPrev = track != g_tracks.end() && g_stats.clock - track->second.t <= 2.0;
        if (f.hasPrev)
            std::memcpy(f.prev, track->second.pos, sizeof(f.prev));
        flyers.push_back(f);
    }
    g_tracks.clear();
    for (unsigned int i = 0; i < flyers.size(); ++i)
    {
        Track& track = g_tracks[flyers[i].objectId];
        std::memcpy(track.pos, flyers[i].pos, sizeof(track.pos));
        track.t = g_stats.clock;
    }
    for (unsigned int i = 0; i < flyers.size(); ++i)
        for (unsigned int j = i + 1; j < flyers.size(); ++j)
        {
            const Flyer* a = &flyers[i];
            const Flyer* b = &flyers[j];
            if (!a->pilot->getIsAIPlayer() && !b->pilot->getIsAIPlayer())
                continue;
            const float distance = closestApproach(*a, *b);
            if (!(distance < kNearMissDistance))
                continue;
            const std::pair<unsigned int, unsigned int> key(a->objectId < b->objectId ? a->objectId : b->objectId,
                                                            a->objectId < b->objectId ? b->objectId : a->objectId);
            std::map<std::pair<unsigned int, unsigned int>, double>::iterator last = g_nearMisses.find(key);
            if (last != g_nearMisses.end() && g_stats.clock - last->second < kNearMissRepeat)
                continue;
            g_nearMisses[key] = g_stats.clock;
            if (!a->pilot->getIsAIPlayer())
                std::swap(a, b);   // p= is an AI pilot
            if (g_enabled)
                std::fprintf(stderr,
                             "[AI plane] ev=nearMiss p=%d t=%.1f team1=%d veh1=%s p2=%d team2=%d veh2=%s dist=%.0f "
                             "pos=%.0f,%.0f,%.0f\n",
                             a->pilot->getId(), g_stats.clock, a->pilot->getTeam(), templateName(a->aircraft).c_str(),
                             b->pilot->getId(), b->pilot->getTeam(), templateName(b->aircraft).c_str(), distance,
                             a->pos[0], a->pos[1], a->pos[2]);
        }
}

/// Listens to the enter / exit / KilledBy events. Read-only: it changes no game state.
class SortieListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void* userData)
    {
        if (category == ECGame && id == kEventEnterVehicle)
            onEnterVehicle(static_cast<IPlayer*>(userData));
        else if (category == ECGame && id == kEventExitVehicle)
            onExitVehicle(static_cast<IPlayer*>(userData));
        else if (category == ECGameLogic && id == kEventKilledBy)
            onKilledBy(static_cast<const KilledByData*>(userData));
    }
};

SortieListener g_listener;

/// [CHOSEN, not recovered] hitType of a destroyed jet from serverGiveDamage's own arguments.
/// The weapon argument is not used: for a collision ServerGameLogic fills it from
/// armor->getLastHitWeapon(), so a jet hit earlier carries that weapon into its terrain crash.
/// Collision paths (GameLogicCollision): land/water passes no source object and the surface material;
/// object-vs-object passes the other object. ArmorGLComp water damage and PlayerControlObject's own
/// kills pass no source and material -1 ("-").
const char* hitType(const IObject* jet, const IObject* sourceObject, int material)
{
    if (sourceObject)
    {
        if (sourceObject->queryInterface(world::IID_IProjectileObject))
            return "weapon";
        const IObject* const root = world::getRootParent(sourceObject);
        if (root == jet)
            return "-";
        if (isAircraftCategory(vehicleCategory(root)))
            return "plane";
        if (pcoOf(root))
            return "vehicle";
        return "static";
    }
    if (material < 0 || !world::materialManager)
        return "-";
    world::MaterialManager* const materials = static_cast<world::MaterialManager*>(world::materialManager);
    const world::Material* const surface = materials->getMaterialPtr(static_cast<unsigned int>(material));
    if (!surface)
        return "-";
    return surface->getHasWaterPhysics() ? "water" : "terrain";
}

} // anonymous namespace

void openbf2PlaneSortieLogInstall()
{
    if (!g_published && classManager)
    {
        g_stats.logPlane = g_enabled ? 1 : 0;
        classManager->registerSimpleSingleton(std::string(kOpenBF2AiPlaneSortieStatsName), &g_stats);
        g_published = true;
    }
    if (g_installed || !eventManager)
        return;
    eventManager->registerEventHandler(ECGame, &g_listener, 0);
    eventManager->registerEventHandler(ECGameLogic, &g_listener, 0);
    g_installed = true;
}

void openbf2PlaneSortieLogUninstall()
{
    for (int id = 0; id < Stats::kMaxPlayers; ++id)
        endSortie(id, "left", 0, false);
    g_lastPilot.clear();
    g_tracks.clear();
    g_nearMisses.clear();
    if (!g_installed || !eventManager)
        return;
    eventManager->unregisterEventHandler(ECGame, &g_listener);
    eventManager->unregisterEventHandler(ECGameLogic, &g_listener);
    g_installed = false;
}

void openbf2PlaneSortieLogSetEnabled(bool enabled)
{
    g_enabled = enabled;
    g_stats.logPlane = enabled ? 1 : 0;
}

bool openbf2PlaneSortieLogEnabled()
{
    return g_enabled;
}

void openbf2PlaneSortieLogUpdate()
{
    const double clock = now();
    if (clock < g_lastClock)
    {
        // a level load restarted the world clock: new round-local ids and 1 Hz phase
        g_nextSortieId = 0;
        g_lastTick = 0.0;
        g_tracks.clear();
        g_nearMisses.clear();
    }
    g_lastClock = clock;
    g_stats.clock = clock;
    g_stats.logPlane = g_enabled ? 1 : 0;
    if (clock - g_lastTick < 1.0)
        return;
    const double dt = g_lastTick > 0.0 && clock - g_lastTick <= 2.0 ? clock - g_lastTick : 1.0;
    g_lastTick = clock;

    const ai::IAITerrain* const ground = terrain();
    for (int id = 0; id < Stats::kMaxPlayers; ++id)
        if (Sortie* const sortie = openSortie(id))
            sampleSortie(id, *sortie, ground, dt);
    checkNearMisses(ground);
}

void openbf2PlaneSortieVehicleDied(world::IObject* vehicle, world::IPlayer* attacker,
                                   world::IObject* sourceObject, world::IObject* weapon, int material,
                                   const std::list<world::IPlayer*>& victims, bool victimsKilled)
{
    // a helicopter: only remember hitType for its bot pilot's heliSortie line (the pilot's KilledBy
    // still ends the sortie as before; no jetDestroyed line)
    if (vehicle && vehicleCategory(vehicle) == kVehicleCategoryHelicopter)
    {
        IObject* const heli = world::getRootParent(vehicle);
        IPlayer* const pilot = pilotOf(heli);
        Sortie* const sortie = pilot ? openSortie(pilot->getId()) : 0;
        if (sortie && sortie->heli && sortie->jetRoot == heli)
            sortie->hitTypeAtDeath = hitType(heli, sourceObject, material);
        return;
    }

    // the armor owner itself must be the jet (a seated soldier's root is the jet too)
    if (!vehicle || vehicleCategory(vehicle) != kVehicleCategoryAir)
        return;
    IObject* const jet = world::getRootParent(vehicle);

    IPlayer* pilot = pilotOf(jet);
    bool pilotDies = false;
    if (pilot)
    {
        for (std::list<IPlayer*>::const_iterator it = victims.begin(); it != victims.end(); ++it)
            if (*it == pilot)
                pilotDies = victimsKilled;
    }
    else if (world::playerManager)
    {
        std::map<unsigned int, int>::const_iterator last = g_lastPilot.find(jet->getObjectId());
        if (last != g_lastPilot.end())
            pilot = world::playerManager->getPlayerFromId(last->second);
    }
    const bool pilotAlive = pilot ? (pilotDies ? false : pilot->getIsAlive()) : true;
    int team = 0;
    if (pilot)
        team = pilot->getTeam();
    else if (world::IPlayerControlObject* const pco = pcoOf(jet))
        team = pco->getTeam();
    const Sortie* const pilotSortie = pilot ? openSortie(pilot->getId()) : 0;

    const char* const hit = hitType(jet, sourceObject, material);
    const Vec3& position = jet->getAbsolutePosition();
    if (g_enabled)
    {
        std::fprintf(stderr,
                     "[AI plane] ev=jetDestroyed p=%d t=%.1f team=%d id=%d veh=%s pilot=%s pilotAlive=%d hitType=%s "
                     "pos=%.0f,%.0f,%.0f\n",
                     pilot ? pilot->getId() : -1, g_stats.clock, team,
                     pilotSortie && pilotSortie->jetRoot == jet ? pilotSortie->id : 0, templateName(jet).c_str(),
                     pilot ? token(pilot->getName()).c_str() : "-", pilotAlive ? 1 : 0, hit, position.x, position.y,
                     position.z);
        std::fflush(stderr);
    }
    g_lastPilot.erase(jet->getObjectId());
    g_tracks.erase(jet->getObjectId());

    if (!pilotDies || !pilot)
        return;
    Sortie* const sortie = openSortie(pilot->getId());
    if (!sortie || sortie->jetRoot != jet)
        return;

    // A collision has no weapon and no projectile as its source (terrain: no source at all).
    const bool collision =
        !weapon && (!sourceObject || !sourceObject->queryInterface(world::IID_IProjectileObject));
    const IPlayer* const killer = attacker == pilot ? 0 : attacker;
    const char* end;
    if (collision && sourceObject && isAircraft(sourceObject) && world::getRootParent(sourceObject) != jet)
        end = "midair";
    else if (collision)
        end = "crash";
    else
        end = endByKiller(pilot, killer);
    endSortie(pilot->getId(), end, killer, pilot->getTimeOutSideWorld() > 0.0f);
}

} // namespace hfe
} // namespace dice

#endif // DEDICATED
