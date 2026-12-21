#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// [INFERRED] split in the attested BF2HudManager.cpp family. Complete PE755870
// and every local helper read.
#include "BF2HudManager.h"
#include "GrenadeSpotSettings.h"   // [CHOSEN, not recovered] openbf2.spot.grenadeRange
#include "../Game/Objects/CalloutSettings.h"   // [CHOSEN, not recovered] isLauncherName
#if !defined(_MSC_VER) || !defined(_M_IX86)
#include "../Math/PortableX87.h"
#endif
#if !DEDICATED
#include "Ref2System.h"
#include "../Core/ClassManager.h"
#include "../Core/SmartItf.h"
#include "../Core/Ids.h"
#include "../Game/Main/BF2ClientSeams.h"
#include "../Game/HudInformationLayer.h"
#include "../Game/Utility/Vars.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectTemplate.h"
#include "../Game/Objects/Projectiles/IProjectileObject.h"
#include "../Game/Objects/Projectiles/GenericProjectile.h"
#include "../Core/System.h" // WorldPref::getTickCount
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>
#if defined(__has_include)
#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define GRENADESPOT_HAS_TEMPLOG 1
#endif
#endif
#ifndef GRENADESPOT_HAS_TEMPLOG
#define GRENADESPOT_HAS_TEMPLOG 0
#endif
#include <cstdlib>
#include <string>
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/ICameraObject.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include "../Scene/Object/PlayerManager.h"
#include "../Physics/HeightmapCluster.h"
#include "../RendMisc/IRenderView.h"
#include "../Math/Frustum.h"
#include <cmath>
#include <vector>

namespace dice { namespace hfe { namespace hud {
namespace {
// [INFERRED] local names. Full four-slot tables925CA8/925CB8. These are not
// ObjectFlagPredicator's layout: root precedes the mask, at native +4/+8.
class SpottedRayPredicator : public world::ObjectPredicator {
public:
    explicit SpottedRayPredicator(world::IObject* root)
        : m_root(root), m_flags(0x100), m_ignoreSoldiers(false) {}
    bool predicate(world::IObject* object) override {
        if (world::getRootParent(object) == m_root) return false;
        if (m_ignoreSoldiers && object && object->getTemplate()
            && object->getTemplate()->getClassID() == world::CID_SoldierTemplate)
            return false;
        return (object->getFlags() & m_flags) == m_flags;
    }
    unsigned int getFlags() const override { return m_flags; }
    bool performCulling(world::IObject*) override { return true; }
    bool predicateSurface(int) override { return true; }
private:
    world::IObject* m_root;
    unsigned int m_flags;
    bool m_ignoreSoldiers;
};
class SpottedPcoPredicator : public SpottedRayPredicator {
public:
    explicit SpottedPcoPredicator(world::IObject* root) : SpottedRayPredicator(root) {}
    bool predicate(world::IObject* object) override {
        if (!SpottedRayPredicator::predicate(object)) return false;
        return object->queryInterface(world::IID_IPlayerControlObject)
            && world::getRootParent(object) == object;
    }
};
#if defined(_M_IX86)
static_assert(sizeof(SpottedRayPredicator)==16 && sizeof(SpottedPcoPredicator)==16,
              "native client spotted-query predicate storage");
#endif

float multiplyAdd(float value, float factor, float translation)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
#if defined(_M_IX86)
    float result;
    __asm {
        fld value
        fmul factor
        fadd translation
        fstp result
    }
    return result;
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    return static_cast<float>(static_cast<double>(value) * factor + translation);
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    float result;
    // [CHOSEN, not recovered] Preserve x87 retained multiply/add.
    result = bf2x87::multiplyAdd(value, factor, translation);
    return result;
#endif
}

// PE755A60/755B1E retain all differences through sqrt; helper464660 instead
// stores the X difference first. Both sums are Z^2 + X^2 + Y^2.
float targetDistance(const Vec3& from, const Vec3& to, float scale, bool storeX)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    const float fromX=from.x, fromY=from.y, fromZ=from.z;
    const float toX=to.x, toY=to.y, toZ=to.z;
    float x, result;
#if defined(_M_IX86)
    if (storeX) {
        __asm {
            fld toX
            fsub fromX
            fstp x
        }
        __asm {
            fld toZ
            fsub fromZ
            fmul st(0), st(0)
            fld x
            fmul st(0), st(0)
            faddp st(1), st(0)
            fld toY
            fsub fromY
            fmul st(0), st(0)
            faddp st(1), st(0)
            fsqrt
            fmul scale
            fstp result
        }
    } else {
        __asm {
            fld toZ
            fsub fromZ
            fmul st(0), st(0)
            fld toX
            fsub fromX
            fmul st(0), st(0)
            faddp st(1), st(0)
            fld toY
            fsub fromY
            fmul st(0), st(0)
            faddp st(1), st(0)
            fsqrt
            fmul scale
            fstp result
        }
    }
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    // Sum order Z^2 + X^2 + Y^2; only the storeX arm rounds the X difference to float first.
    const double dz = static_cast<double>(toZ) - fromZ;
    double dx = static_cast<double>(toX) - fromX;
    if (storeX) {
        x = static_cast<float>(dx);
        dx = x;
    }
    const double dy = static_cast<double>(toY) - fromY;
    result = static_cast<float>(std::sqrt(dz * dz + dx * dx + dy * dy) * scale);
#endif
    return result;
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    const float fromX=from.x, fromY=from.y, fromZ=from.z;
    const float toX=to.x, toY=to.y, toZ=to.z;
    float x, result;
    if (storeX) {
        // [CHOSEN, not recovered] Preserve x87 explicit X difference float store.
        x = bf2x87::store(bf2x87::sub(bf2x87::wide(toX), bf2x87::wide(fromX)));
        // [CHOSEN, not recovered] Preserve x87 Z/X/Y squared sum with rounded X.
        result = bf2x87::distanceWithX(bf2x87::wide(x), fromY, fromZ, toY, toZ, scale);
    } else {
        // [CHOSEN, not recovered] Preserve x87 Z/X/Y squared sum without rounded X.
        result = bf2x87::distance(fromX, fromY, fromZ, toX, toY, toZ, scale);
    }
    return result;
#endif
}

// PE755D11..755DCA biases from the captured shared zero, not the camera.
// The distance comparison uses retained x87 precision; the divisor and Y/Z
// differences are stored floats, X's difference is retained until its product.
void pullHitTowardOrigin(const Vec3& hit, const Vec3& origin, Vec3& output)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    const float hx=hit.x, hy=hit.y, hz=hit.z;
    const float ox=origin.x, oy=origin.y, oz=origin.z;
    const float bias=0.2f;
    float dy, dz, magnitude, scale, offsetX;
#if defined(_M_IX86)
    float* result=&output.x;
    __asm {
        fld hz
        fsub oz
        fst dz
        fmul st(0), st(0)
        fld hy
        fsub oy
        fst dy
        fmul st(0), st(0)
        faddp st(1), st(0)
        fld hx
        fsub ox
        fmul st(0), st(0)
        faddp st(1), st(0)
        fsqrt
        fst magnitude
        fcomp bias
        fnstsw ax
        test ah, 41h
        jnz pullDone
        fld bias
        fdiv magnitude
        fstp scale
        fld hx
        fsub ox
        fmul scale
        fstp offsetX
        fld hx
        fsub offsetX
        mov edx, result
        fstp dword ptr [edx]
        fld dy
        fmul scale
        fsubr hy
        fstp dword ptr [edx+4]
        fld dz
        fmul scale
        fsubr hz
        fstp dword ptr [edx+8]
    pullDone:
    }
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    // Z and Y differences are stored as floats; X stays unrounded until its product. Only an
    // ordered root above the bias writes the output (x, y, z = +0/+4/+8).
    const double diffZ = static_cast<double>(hz) - oz;
    dz = static_cast<float>(diffZ);
    const double diffY = static_cast<double>(hy) - oy;
    dy = static_cast<float>(diffY);
    const double diffX = static_cast<double>(hx) - ox;
    const double root = std::sqrt(diffZ * diffZ + diffY * diffY + diffX * diffX);
    magnitude = static_cast<float>(root);
    if (root > bias) {
        scale = static_cast<float>(bias / static_cast<double>(magnitude));
        offsetX = static_cast<float>(diffX * scale);
        output.x = static_cast<float>(static_cast<double>(hx) - offsetX);
        output.y = static_cast<float>(hy - static_cast<double>(dy) * scale);
        output.z = static_cast<float>(hz - static_cast<double>(dz) * scale);
    }
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    const float hx=hit.x, hy=hit.y, hz=hit.z;
    const float ox=origin.x, oy=origin.y, oz=origin.z;
    const float bias=0.2f;
    float dy, dz, magnitude, scale, offsetX;
    float* result=&output.x;
    // [CHOSEN, not recovered] Preserve x87 ordered bias test and staged float stores.
    bf2x87::pullPoint(hx, hy, hz, ox, oy, oz, result);
#endif
}
}

// BF2.exe 0x00755870
bool BF2HudManager::findSpottedTarget(world::IObject*& object, Vec3& position,
                                    float distance, bool vehiclePosition)
{
    position={-4000.0f,-4000.0f,-4000.0f};
    object=nullptr;
    const Vec3 origin(Vec3::getZero());
    Vec3 eye(Vec3::getZero());
    Vec3 endpoint(Vec3::getZero());
    (void)Vec3::getZero();
    Vec3 direction(Vec3::getZero());
    Vec3 hit(Vec3::getZero());
    Vec3 normal(Vec3::getZero());
    unsigned char material=0;
    int part=0;
    float range=*Vars::getFloat("coll-name-dist",distance);
    world::IPlayer* local=nullptr;
    world::IObject* vehicle=nullptr;
    if (world::playerManager) {
        local=world::playerManager->getLocalHumanPlayer();
        if (local) {
            vehicle=world::getRootParent(local->getVehicle());
            if (vehicle) {
                (void)vehicle->getAbsoluteTransformation();
                const Mat4& camera=local->getCamera()->getTransformation(0.0f);
                endpoint={camera.m[8],camera.m[9],camera.m[10]};
                eye={camera.m[12],camera.m[13],camera.m[14]};
            }
        }
    }
    auto* heightmap=static_cast<world::IHeightmapCluster*>(
        classManager->getSingleton(std::string("HeightmapCluster")));
    direction=endpoint;
    endpoint.z=endpoint.z*range; // PE stores Z's product before adding origin.
    endpoint.x=multiplyAdd(endpoint.x,range,eye.x);
    endpoint.y=multiplyAdd(endpoint.y,range,eye.y);
    endpoint.z=endpoint.z+eye.z;
    float terrainFraction=0.0f;
    if (heightmap->intersectRayInWorldCoords(eye,endpoint,hit,terrainFraction,
                                           normal,material,true)
        && !(-terrainFraction > distance)) // PE also enters on unordered.
        range=targetDistance(eye,hit,1.3f,false);
    else
        range=distance;
    SpottedRayPredicator ray(world::getRootParent(vehicle));
    direction.x*=range; direction.y*=range; direction.z*=range;
    world::objectManager->intersectLine(object,hit,normal,part,eye,direction,
                                       &ray,true,false,false,true,0);
    if (object) range=targetDistance(eye,hit,1.0f,false);

    std::vector<world::IObject*> candidates;
    auto* previous=static_cast<dx9rend::IRenderView*>(ref2System->getPreviousRenderView());
    if (previous) {
        Frustum frustum(*previous->getFrustumPtr()); // native copy constructor752D90
        frustum.setFarDist(range);
        SpottedPcoPredicator pred(world::getRootParent(vehicle));
        world::objectManager->getObjectsFromGridNoCullConst(frustum,candidates,&pred,false,0.0f,0.0f);
    }
    for (world::IObject* candidate : candidates) {
        if (!candidate) continue;
        const Vec3 candidatePosition(candidate->getAbsolutePosition());
        if (local) {
            world::IObject* localRoot=world::getRootParent(local->getVehicle());
            if (world::getRootParent(candidate)!=localRoot
                && static_cast<HudInformationLayer*>(g_hudInformationLayer)->isWithinRadius(eye,candidatePosition,range)
                && isWithinAimThreshold(candidate,m_field1f4)) {
                range=targetDistance(eye,candidatePosition,1.0f,true);
                object=candidate;
            }
        }
    }
    world::IObject* root=world::getRootParent(object);
    bool found=false;
    if ((!(std::fabs(hit.x)<=1.1920929e-7f) || !(std::fabs(hit.y)<=1.1920929e-7f)
         || !(std::fabs(hit.z)<=1.1920929e-7f)) && range>1.0f && range<distance) {
        m_field264=hit.x; m_field268=hit.y; m_field26c=hit.z;
        position=hit;
        pullHitTowardOrigin(hit,origin,position);
        found=true;
    }
    if (root && root->getNetworkable() && vehiclePosition) {
        object=root;
        position=root->getAbsolutePosition();
        found=true;
    }
    return found;
}
// [CHOSEN, not recovered] Grenade spotting. Retail has no such callout; the unused
// AUTO_MOODGP_incominggrenade voice files give it a use. The comm rose looks for a live grenade near the
// crosshair when it opens. "Spotted" then shouts the callout to the local team (channel 10: team
// mates within the message distance hear it, as chat and as 3D voice) and sends no spot event and
// no team radio message. Projectiles are not in the object grid, so the registry is walked once
// per rose opening (a few hundred entries).
namespace {
bool g_incomingGrenadeFound = false;   // one local human player, one HUD manager
int  g_incomingGrenadeCallTick = 0;
bool g_incomingGrenadeCalled = false;

// [TEMP] [CHOSEN, not recovered] Grenade spot log. Off unless BF2_LOG_GRENADESPOT names a file.
// openbf2.debug.log 0 silences it when Core/TempLog.h is present. [RETIRE-WHEN: grenade-spot-verified]
void grenadeLog(const char* format, ...)
{
    static const char* const named = std::getenv("BF2_LOG_GRENADESPOT");
    if (!named || !*named || std::strcmp(named, "0") == 0) return;
#if GRENADESPOT_HAS_TEMPLOG
    if (!templog::enabled()) return;
#endif
    static std::FILE* file = nullptr;
    if (!file) {
        file = std::fopen(named, "a");
        if (!file) return;
        std::fprintf(file, "# [TEMP grenade-spot] log\n");
    }
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}

// Hand grenades and launcher rounds by template name; smoke and stun are no threat.
bool isThreatGrenadeName(std::string name)
{
    for (std::string::size_type i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    if (name.find("gr_") == std::string::npos && !callout_settings::isLauncherName(name)) return false;
    return name.find("smoke") == std::string::npos && name.find("flash") == std::string::npos
        && name.find("stun") == std::string::npos;
}
}

void BF2HudManager::rememberIncomingGrenade()
{
    const float kRange = static_cast<float>(grenade_spot_settings::grenadeRange());   // openbf2.spot.grenadeRange
    const float kAimCosine = 0.93f;    // about 21 degrees; a grenade is small and moves fast
    g_incomingGrenadeFound = false;
    if (!grenade_spot_settings::grenade()) {                // openbf2.spot.grenade
        grenadeLog("[grenade-spot] open: switched off");
        return;
    }
    world::IPlayer* local = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    if (!local || !local->getCamera() || !world::objectManager) {
        grenadeLog("[grenade-spot] open: no local player, camera or object manager");
        return;
    }
    const Mat4& camera = local->getCamera()->getTransformation(0.0f);
    const Vec3 eye = { camera.m[12], camera.m[13], camera.m[14] };
    const std::map<unsigned int, world::IObject*>& objects = world::objectManager->getAllRegisteredObjects();
    int projectiles = 0, closeCount = 0;
    for (std::map<unsigned int, world::IObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it) {
        world::IObject* object = it->second;
        if (!object) continue;
        const world::IObjectTemplate* objectTemplate = object->getTemplate();
        if (!objectTemplate || objectTemplate->getClassID() != world::CID_GenericProjectileTemplate) continue;
        ++projectiles;
        const Vec3 position = object->getAbsolutePosition();
        const float dx = position.x - eye.x, dy = position.y - eye.y, dz = position.z - eye.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const bool destroyed = object->isObjectDestroyed();
        const bool threat = isThreatGrenadeName(objectTemplate->getName());
        if (distance > 60.0f) continue;                       // log only what is near
        ++closeCount;
        void* face = object->queryInterface(world::IID_IProjectileObject);
        bool own = false;
        if (face) {
            world::GenericProjectile* projectile = static_cast<world::GenericProjectile*>(
                static_cast<world::IProjectileObject*>(face));
            own = projectile->getPlayer() == local;
        }
        const bool aimed = isWithinAimThreshold(object, kAimCosine);
        // openbf2.spot.ownGrenade and openbf2.spot.grenadeLaunchers.
        const bool launcherOff = !grenade_spot_settings::grenadeLaunchers()
            && callout_settings::isLauncherName(objectTemplate->getName());
        const bool ownOff = own && !grenade_spot_settings::ownGrenade();
        const char* verdict = destroyed ? "destroyed" : !threat ? "not-a-grenade-name"
            : launcherOff ? "launcher-off" : ownOff ? "own-off"
            : distance > kRange ? "too-far" : !face ? "no-projectile-interface"
            : !aimed ? "off-aim" : own ? "ACCEPT-own" : "ACCEPT";
        grenadeLog("[grenade-spot] open: candidate name=%s dist=%.1f threat=%d own=%d aimed=%d destroyed=%d "
                   "verdict=%s", objectTemplate->getName().c_str(), distance, threat ? 1 : 0, own ? 1 : 0,
                   aimed ? 1 : 0, destroyed ? 1 : 0, verdict);
        if (!g_incomingGrenadeFound && std::strncmp(verdict, "ACCEPT", 6) == 0)
            g_incomingGrenadeFound = true;
    }
    grenadeLog("[grenade-spot] open: range=%d registered=%u projectiles=%d within60m=%d found=%d tick=%d",
               grenade_spot_settings::grenadeRange(),
               static_cast<unsigned int>(objects.size()), projectiles, closeCount, g_incomingGrenadeFound ? 1 : 0,
               static_cast<int>(WorldPref::getTickCount()));
}

// True when the grenade callout replaced the normal spot message (also while it waits out the
// cooldown, so a repeated press does not turn into a normal spot).
bool BF2HudManager::sendIncomingGrenade()
{
    if (!g_incomingGrenadeFound) { grenadeLog("[grenade-spot] send: none remembered, normal spot"); return false; }
    g_incomingGrenadeFound = false;
    world::IPlayer* local = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
    if (!local) return true;
    const int kMinTicks = 90;          // 3 s at 30 ticks/s; the distance is absolute (replays)
    const int now = static_cast<int>(WorldPref::getTickCount());
    if (g_incomingGrenadeCalled && std::abs(now - g_incomingGrenadeCallTick) < kMinTicks) {
        grenadeLog("[grenade-spot] send: cooldown tick=%d last=%d", now, g_incomingGrenadeCallTick);
        return true;
    }
    g_incomingGrenadeCalled = true;
    g_incomingGrenadeCallTick = now;
    // AUTO_ messages are outside the radio spam filter.
    grenadeLog("[grenade-spot] send: shout tick=%d player=%d", now, static_cast<int>(local->getId()));
    game->radioMessage(TCLocalTeam, "AUTO_MOODGP_incominggrenade", local, local->getId(), true, true);
    return true;
}
} } }
#endif
