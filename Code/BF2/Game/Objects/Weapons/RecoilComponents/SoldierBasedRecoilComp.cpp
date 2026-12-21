// Path:     [INFERRED] Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.cpp.
// Contents: complete soldier recoil family recovered from ELF 0x827CAD0..0x827E43A and
// cross-checked against PE 0x5A81A0..0x5A8768.

#include "SoldierBasedRecoilComp.h"
#include "../../../../Platform/X87Compat.h"
#include "../RecoilDeviationComponents/DefaultRecoilDeviationComp.h"   // [CHOSEN] visible deviation

#include <cmath>
#include <sstream>
#include <string>

#include "../GenericFireArm.h"
#include "../BipodComponents/DefaultBipodComp.h"   // [CHOSEN, not recovered] bipod deploy
#include "../../IObject.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/RandomSample.h"
#include "../../../../Core/System.h"
#include "../../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] recoil graph by time
#include "../../../../Core/RecoilSettings.h"       // [CHOSEN, not recovered] openbf2.sv.recoil.*
#include "../../../../Core/TempRecoilKickLog.h"    // [TEMP] BF2_LOG_RECOILKICK
#include "../../IPlayer.h"                         // [TEMP] the log's human occupant
#include "../../../Main/Game.h"                    // [TEMP] isDedicated() for the log
#include "../../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"   // [TEMP]
#include "../../../IGame.h"
#include "../../../../IO/Stream/IStream.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

float randomUnit(Random& random)
{
    const unsigned int raw = ((random.getRaw() >> 7) | 1u) + 1u;
    return static_cast<float>(static_cast<int>(raw)) * 0.000000059604645f;
}

float sampleDistribution(const RandomDistribution& distribution, Random& random)
{
#if !DEDICATED || defined(_MSC_VER)
    // [PLATFORM] BF2.exe 0x0060904F calls 0x005E74B0; dedicated PE
    // uses 0x00588B30. Both draw the relative sign before the sample.
    const float sign = distribution.relative && randomUnit(random) <= 0.5f ? -1.0f : 1.0f;
#endif
    float result;
    switch (distribution.distribution)
    {
    case CRD_NONE:
        result = distribution.value;
        break;
    case CRD_UNIFORM:
        // Retail treats `value` and `variation` as the two endpoints, not centre/radius.
#if DEDICATED
        // ELF 0x0827D1B9..0x0827D1DA: subtract/product/sum before FSTPS.
        result = bf2x87::store(bf2x87::add(bf2x87::mul(
            bf2x87::sub(bf2x87::wide(distribution.variation), bf2x87::wide(distribution.value)),
            bf2x87::wide(randomUnit(random))), bf2x87::wide(distribution.value)));
#else
        result = distribution.value
               + (distribution.variation - distribution.value) * randomUnit(random);
#endif
        break;
    case CRD_EXPONENTIAL:
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x0827D190..0x0827D19B: log(double) spills to float, then FMUL.
        result = bf2x87::store(bf2x87::mul(bf2x87::wide(-distribution.value),
            bf2x87::wide(bf2x87::store(bf2x87::libLog(static_cast<double>(randomUnit(random))))))); // ELF calls 0827CF46 / 0827D016 / 0827D0B9 / 0827D190
#elif DEDICATED
        result = static_cast<float>(-distribution.value * std::log(static_cast<double>(randomUnit(random))));
#else
        // BF2.exe 0x005E7381..0x005E7386: FYL2X is not narrowed
        // before the PC24 multiply. Host log(double) retains that extra
        // precision; exact transcendental parity remains unverified.
        result = static_cast<float>(-static_cast<double>(distribution.value)
            * std::log(static_cast<double>(randomUnit(random))));
#endif
        break;
    case CRD_NORMAL:
        // ELF 0x0827CFD1/0x0827D14B: FMUL/FADD, then FSTPS at 0x0827CED6/0x0827CE29.
#if DEDICATED && !defined(_MSC_VER)
        result = bf2x87::store(normalSample(random, distribution.value, distribution.variation));
#else
        result = static_cast<float>(normalSample(random, distribution.value, distribution.variation));
#endif
        break;
    default:
        result = 0.0f;
        break;
    }

#if !DEDICATED || defined(_MSC_VER)
    result *= sign;
#else
    if (distribution.relative && randomUnit(random) <= 0.5f)
        result = -result;
#endif
    return result;
}

// [TEMP] [CHOSEN, not recovered] One BF2_LOG_RECOILKICK line for a human holder of the weapon.
// [RETIRE-WHEN: recoil-first-frame-verified]
void traceRecoil(IObject* weapon, unsigned int startTick, bool restored, float force, float pitch)
{
    if (pitch == 0.0f || !recoil_settings::aimReadActive() || !temprecoilkick::enabled())
        return;
    IObject* const holder = weapon->getParent();
    if (!holder)
        return;
    IPlayerControlObject* const pco =
        static_cast<IPlayerControlObject*>(holder->queryInterface(IID_IPlayerControlObject));
    IPlayer* const player = pco ? pco->getOccupingPlayer() : 0;
    if (!player || player->getIsAIPlayer())
        return;
    temprecoilkick::line(isDedicated(), WorldPref::getTickCount(), restored,
                         WorldPref::getTickCount() - static_cast<int>(startTick), force, pitch);
}

} // anonymous namespace

SoldierBasedRecoilComp::SoldierBasedRecoilComp(
    SoldierBasedRecoilCompTemplate* objectTemplate)
    : RecoilComp(objectTemplate)
    , m_soldierRefCount(1)
    // [CHOSEN, not recovered] Retail fix "New recoil history starts at zero".
    , m_recoilTicks{}
    , m_currentRecoilIndex(-1)
    , m_zoomed(false)
    , m_pitchRecoil(0.0f)
    , m_yawRecoil(0.0f)
    , m_soldierTemplate(objectTemplate)
{
    // The three alignment bytes are untouched, as shipped.
}

// BF2.exe 0x00608FD0; dedicated PE 0x005A8810; ELF D0 0x0827CC10.
SoldierBasedRecoilComp::~SoldierBasedRecoilComp()
{
}

void SoldierBasedRecoilComp::addRef() { ++m_soldierRefCount; }
int SoldierBasedRecoilComp::getRef() { return m_soldierRefCount; }

int SoldierBasedRecoilComp::release()
{
    const int remaining = --m_soldierRefCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* SoldierBasedRecoilComp::queryInterface(unsigned int iid) const
{
    SoldierBasedRecoilComp* const self = const_cast<SoldierBasedRecoilComp*>(this);
    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IWeaponComp || iid == IID_IWeaponRecoilComp)
        return static_cast<IWeaponRecoilComp*>(self);
    return 0;
}

// .  TickCount and the parent/template tests are intentionally repeated
// for every matching history entry; duplicate ticks therefore recalculate recoil more than once.
void SoldierBasedRecoilComp::updateComponent(float, unsigned int flags)
{
    if ((flags & 4u) == 0 || !getHasRandomRecoilForce())
        return;

    for (int i = 0; i != 10; ++i)
    {
        if (m_recoilTicks[i] == static_cast<unsigned int>(WorldPref::getTickCount()))
        {
            IObject* const parent = m_initObject->getParent();
            if (parent && parent->getTemplate()
                && parent->getTemplate()->getClassID() == CID_SoldierTemplate)
                calcRecoil();
        }
    }
}

// .  One Lehmer draw is deliberately discarded after seeding so the
// two distributions start at the same points as retail prediction.
// ELF 0x0827CCD0 / BF2.exe 0x00609000.
void SoldierBasedRecoilComp::calcRecoil()
{
    if (!getHasRandomRecoilForce())
        return;

    Random random;
    // ELF 0x0827CD0A..0x0827CD1E masks the first high half before SAR;
    // 0x0827CD86 masks the discarded draw's result before later samples.
    // BF2.exe 0x00609027/0x00609039 has the same two masks.
    random.m_seed = static_cast<unsigned int>(game->getCurrentInputIndex()) & 0x7FFFFFFFu;
    (void)random.getRaw();
    random.m_seed &= 0x7FFFFFFFu;

    m_pitchRecoil = sampleDistribution(getRandomRecoilForceUp(), random)
                  * getRecoilForceModifier();
    m_yawRecoil = sampleDistribution(getRandomRecoilForceLeftRight(), random)
                * getRecoilForceModifier();
}

// BF2.exe 0x006096D0. IRecoilComp receiver is this+10; load +80, adjust -10,
// then call getRecoil at 609170. The float result remains in ST0.
float SoldierBasedRecoilComp::getPitchRecoil()
{
    return getRecoil(m_pitchRecoil);
}

float SoldierBasedRecoilComp::getYawRecoil()
{
    float yaw = getRecoil(m_yawRecoil);
    // [CHOSEN, not recovered] Visible deviation: the sideways kick of the last tick's shots, for the
    // aim read only.
    if (recoil_settings::aimReadActive())
    {
        if (IWeaponRecoilDeviationComp* const visible = findVisibleDeviationComp(m_initObject))
            yaw += visible->getAimKick(static_cast<unsigned int>(WorldPref::getTickCount()));
    }
    return yaw;
}

unsigned int SoldierBasedRecoilComp::tickAtRetailIndex(int index) const
{
    // [SHIPPED DEFECT] getRecoil starts at -1 before the first shot and wraps a decrement to 10.
    // The original raw array reads alias the adjacent refcount/current-index dwords.  Spell those
    // aliases explicitly so the observable quirk survives without introducing C++ out-of-bounds UB.
    if (index == -1)
        return static_cast<unsigned int>(m_soldierRefCount);
    if (index == 10)
        return static_cast<unsigned int>(m_currentRecoilIndex);
    return m_recoilTicks[index];
}

// , 318 B.  Repeated vector and TickCount calls are retained;
// the newest non-future history entry drives a reverse-indexed recoil graph sample.
float SoldierBasedRecoilComp::getRecoil(float recoil)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::store(getRecoilValueExtended(recoil));
}

bf2x87::Real SoldierBasedRecoilComp::getRecoilExtended(bool pitch)
{
    return getRecoilValueExtended(pitch ? m_pitchRecoil : m_yawRecoil);
}

bf2x87::Real SoldierBasedRecoilComp::getRecoilValueExtended(float recoil)
{
#endif
    if (!getHasRandomRecoilForce())
        return 0.0f;

    unsigned int startTick = 0;
    int index = m_currentRecoilIndex;
    const int sentinel = (m_currentRecoilIndex + 1) % 10;
    if (index != sentinel)
    {
        // [CHOSEN, not recovered] The aim read also skips a shot of the current tick. Retail skips only
        // future entries, so a shot fired before the read (the first shot of a trigger pull, and a replayed
        // tick of a later shot on a client) moved the aim by the newest graph sample. Now every shot first
        // moves the aim one tick after it was fired, on the server and in replay.
        const bool aimRead = recoil_settings::aimReadActive();
        while (tickAtRetailIndex(index) > static_cast<unsigned int>(WorldPref::getTickCount())
               || (aimRead
                   && tickAtRetailIndex(index) == static_cast<unsigned int>(WorldPref::getTickCount())))
        {
            --index;
            if (index < 0)
                index = 10; // Deliberate retail wrap, not 9; see tickAtRetailIndex().
            if (index == sentinel)
                break;
        }
        if (index != sentinel)
            startTick = tickAtRetailIndex(index);
    }

    // [CHOSEN, not recovered] openbf2.sv.recoil.firstFrameKickRestored 1 (Core/RecoilSettings.h): the newest
    // graph sample, which the aim read never reaches, is added to the first aim read of every shot. The weapon
    // animation can read in the shot's own tick; it then gets nothing, so it is not counted twice there.
    const bool kickRestored = recoil_settings::firstFrameKickRestored();
    if (kickRestored && static_cast<unsigned int>(WorldPref::getTickCount()) == startTick)
        return 0.0f;
    const bool tracePitch = recoil == m_pitchRecoil;                     // [TEMP]

    // [CHOSEN, not recovered] The recoil graph (recoil.recoilGraph*) is content tuned in 30 Hz ticks:
    // one sample per tick, each an increment to the view angle, restarted by every shot (only the newest
    // shot drives it). Away from 30 Hz each retail sample is held for the same time it lasts at 30 Hz
    // (index from the elapsed time in 30 Hz ticks, rounded down) and every per-tick increment is scaled
    // by 30 / rate, so a shot - or the part of it before the next shot restarts the graph - kicks by
    // the same total. The retail cutoff (no sample once (size - 1) retail ticks have passed, so index 0
    // never plays) is kept in time units. At 30 Hz the retail path below runs unchanged.
    if (!tickrate::isRetailRate())
    {
        const std::vector<float>& graph = getRecoilVector();
        // [CHOSEN, not recovered] The soldier reads the recoil before the weapon fires in a tick, so retail
        // first reads a shot one tick later (elapsed 1: graph sample size-2, never size-1 in full auto). That
        // first read lies one retail tick after the shot, not one short tick: the elapsed time is shifted
        // by (1 - 30 / rate) retail ticks, so the k-th short tick after the shot maps to retail
        // elapsed (k - 1) x 30 / rate + 1. Without it a 120 Hz shot also played the biggest sample
        // (full-auto recoil measured 1.6-1.9x the 30 Hz amount, 2026-11-14).
        const float elapsedRetail =
            static_cast<float>(WorldPref::getTickCount() - static_cast<int>(startTick))
            * tickrate::retailTickScale() + (1.0f - tickrate::retailTickScale());
        const float last = static_cast<float>(graph.size()) - 1.0f;
        if (elapsedRetail < 0.0f || elapsedRetail >= last)
            return 0.0f;
        const std::size_t index = graph.size() - 1u - static_cast<std::size_t>(elapsedRetail);
        float sample = graph[index];
        // The whole first retail tick carries the restored sample, so its 30 / rate parts add up to one.
        if (kickRestored && elapsedRetail < 2.0f)
            sample += graph[graph.size() - 1u];
        const float scaled = static_cast<GenericFireArm*>(m_initObject)->getDevMod()
                           * (recoil * sample * tickrate::retailTickScale());
        if (tracePitch)                                                  // [TEMP]
            traceRecoil(m_initObject, startTick, kickRestored, recoil, scaled);
        return scaled;
    }

    if (static_cast<unsigned int>(WorldPref::getTickCount())
        >= startTick + static_cast<unsigned int>(getRecoilVector().size()))
        return 0.0f;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0827D2E1..0x0827D2F0 subtracts as a word before the signed index test.
    const int elapsed=bf2x87::lowWord(static_cast<unsigned int>(WorldPref::getTickCount())-startTick);
#else
    const int elapsed = WorldPref::getTickCount() - static_cast<int>(startTick);
#endif
    if (elapsed >= static_cast<int>(getRecoilVector().size()) - 1)
        return 0.0f;

    const std::size_t vectorIndex = getRecoilVector().size()
                                  - static_cast<std::size_t>(elapsed) - 1u;
    float graphedRecoil = recoil * getRecoilVector()[vectorIndex];
    if (kickRestored && elapsed == 1)                       // [CHOSEN, not recovered]
        graphedRecoil += recoil * getRecoilVector()[getRecoilVector().size() - 1u];
    // The scale is the firearm's getDevMod (always 1.0), not its zoom mouse-speed modifier.
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0827D334..0x0827D347 stores the graph product before
    // the modifier query, then returns the final multiply live in ST(0).
    return bf2x87::mul(bf2x87::wide(static_cast<GenericFireArm*>(m_initObject)->getDevMod()),
                       bf2x87::wide(graphedRecoil));
#else
    const float result = static_cast<GenericFireArm*>(m_initObject)->getDevMod() * graphedRecoil;
    if (tracePitch)                                                      // [TEMP] (not traced on the native dedicated arm)
        traceRecoil(m_initObject, startTick, kickRestored, recoil, result);
    return result;
#endif
}

// .  The ancestor walk starts at the weapon's parent (not the weapon),
// and the freshly calculated sample precedes both the ring advance and its tick write.
// BF2.exe 0x006092B0.
void SoldierBasedRecoilComp::postFire(WeaponFireEvent& event)
{
    IObject* soldierObject = 0;
    for (IObject* object = m_initObject->getParent(); object && !soldierObject;
         object = object->getParent())
    {
        if (object->queryInterface(IID_ISoldier))
            soldierObject = object;
    }

    if (getHasRandomRecoilForce() && soldierObject)
    {
        calcRecoil();
        ++m_currentRecoilIndex;
        if (m_currentRecoilIndex > 9)
            m_currentRecoilIndex = 0;
        m_recoilTicks[m_currentRecoilIndex] =
            static_cast<unsigned int>(WorldPref::getTickCount());
    }
    // [CHOSEN, not recovered] Visible deviation: this shot's sideways kick. Its own generator, seeded
    // like the retail one by the input index, so server and client draw the same value and the retail
    // pitch and yaw samples do not change.
    if (soldierObject)
    {
        if (IWeaponRecoilDeviationComp* const visible = findVisibleDeviationComp(m_initObject))
        {
            Random random;
            random.m_seed = (static_cast<unsigned int>(game->getCurrentInputIndex()) * 31u
                             + static_cast<unsigned int>(event.projectileIndex)) ^ 0x5A17u;
            (void)random.getRaw();
            visible->addShotKick(static_cast<unsigned int>(WorldPref::getTickCount()),
                                 randomUnit(random));
        }
    }
    // BF2.exe 0x609318..0x609690 (ledger N2 17b) gives the local occupant's Falcon a "RecoilPunch"
    // here; it needs a device (archived, Code/Archive/NovintFalcon).
}

void SoldierBasedRecoilComp::setZoom(int zoom)
{
    m_zoomed = zoom > 0;
}

// BF2.exe 0x00608CA0; primary table 0x008F6138 slots 25 and 31 share this body.
void SoldierBasedRecoilComp::reset()
{
    m_zoomed = false;
}

// BF2.exe 0x00608CA0.
void SoldierBasedRecoilComp::disable()
{
    m_zoomed = false;
}

const std::vector<float>& SoldierBasedRecoilComp::getRecoilVector() const
{
    return m_soldierTemplate->getGoBackOnRecoil()
        ? m_soldierTemplate->getRecoilGraphGoBack()
        : m_soldierTemplate->getRecoilGraph();
}

bool SoldierBasedRecoilComp::getGoBackOnRecoil() const
{
    return m_soldierTemplate->getGoBackOnRecoil();
}

const RandomDistribution& SoldierBasedRecoilComp::getRandomRecoilForceUp() const
{
    return m_soldierTemplate->getRecoilForceUp();
}

const RandomDistribution& SoldierBasedRecoilComp::getRandomRecoilForceLeftRight() const
{
    return m_soldierTemplate->getRecoilForceLeftRight();
}

bool SoldierBasedRecoilComp::getHasRandomRecoilForce() const
{
    return m_soldierTemplate->getHasRecoilForce();
}

float SoldierBasedRecoilComp::getRecoilForceModifier() const
{
    const float modifier = m_zoomed ? m_soldierTemplate->getZoomModifier() : 1.0f;
    // [CHOSEN, not recovered] bipod deploy: a deployed weapon kicks less.
    if (IWeaponBipodComp* const bipod = findDeployedBipodComp(m_initObject))
        return modifier * bipod->getRecoilModifier();
    return modifier;
}

SoldierBasedRecoilCompTemplate::SoldierBasedRecoilCompTemplate()
    : RecoilCompTemplate()
    , m_soldierRefCount(1)
    , m_recoilForceUp()
    , m_recoilForceLeftRight()
    , m_hasRecoilForce(false)
    , m_goBackOnRecoil(true)
    , m_zoomModifier(1.0f)
    , m_recoilGraphFrameCount(8)
    , m_recoilGraphExponent(2.0f)
    , m_recoilGraphTotalMovement(2.0f)
    , m_recoilGraph()
    , m_recoilGraphGoBack()
{
    m_recoilForceLeftRight.value = 0.0f;
    // +0x36/+0x37 remain untouched alignment padding in the shipped constructor.
}

// BF2.exe 0x006097C0; dedicated PE 0x005A88E0; ELF D0 0x0827E240.
SoldierBasedRecoilCompTemplate::~SoldierBasedRecoilCompTemplate()
{
}

void SoldierBasedRecoilCompTemplate::addRef() { ++m_soldierRefCount; }
int SoldierBasedRecoilCompTemplate::getRef() { return m_soldierRefCount; }

int SoldierBasedRecoilCompTemplate::release()
{
    const int remaining = --m_soldierRefCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* SoldierBasedRecoilCompTemplate::queryInterface(unsigned int iid) const
{
    SoldierBasedRecoilCompTemplate* const self =
        const_cast<SoldierBasedRecoilCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent
        || iid == IID_IWeaponCompTemplate)
        return static_cast<IWeaponCompTemplate*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int SoldierBasedRecoilCompTemplate::getClassID() const
{
    return CID_SoldierBasedRecoilCompTemplate;
}

IObjectComponent* SoldierBasedRecoilCompTemplate::createComponent()
{
    return new SoldierBasedRecoilComp(this);
}

void* SoldierBasedRecoilCompTemplate::queryImplementation(unsigned int classId)
{
    if (classId == CID_SoldierBasedRecoilCompTemplate || classId == CID_RecoilCompTemplate)
        return this;
    return 0;
}

void SoldierBasedRecoilCompTemplate::setRecoilGraphNumFrames(int value)
{
    m_recoilGraphFrameCount = value;
}

void SoldierBasedRecoilCompTemplate::setRecoilGraphExponent(float value)
{
    m_recoilGraphExponent = value;
}

void SoldierBasedRecoilCompTemplate::setRecoilGraphTotalMove(float value)
{
    m_recoilGraphTotalMovement = value;
}

void SoldierBasedRecoilCompTemplate::setGoBackOnRecoil(bool value)
{
    m_goBackOnRecoil = value;
}

void SoldierBasedRecoilCompTemplate::setTemplate(IObjectTemplate*)
{
    calcRecoilVectors();
}

// , 470 B.  No validation is added: zero frame count,
// zero total movement and indices produced from authored negative values retain retail behavior.
void SoldierBasedRecoilCompTemplate::calcRecoilVectors()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0827D6D0..0x0827D98A. The first reduction spills on each
    // iteration; the go-back reductions and their quotient remain live.
    using namespace bf2x87;
    m_recoilGraph.resize(static_cast<std::size_t>(m_recoilGraphFrameCount), 0.0f);
    float total = 0.0f;
    for (int i = 0; i < m_recoilGraphFrameCount; ++i)
    {
        const float argument = store(add(wide(static_cast<float>(i)), wide(1)));
        total = store(add(wide(bf2x87::libPowf(argument, m_recoilGraphExponent)), wide(total))); // ELF calls 0827D94D
    }
    const float divisor = store(div(wide(total), wide(m_recoilGraphTotalMovement)));
    for (int i = 0; i < m_recoilGraphFrameCount; ++i)
    {
        const float argument = store(add(wide(static_cast<float>(i)), wide(1)));
        m_recoilGraph[static_cast<std::size_t>(i)] = store(div(
            -wide(bf2x87::libPowf(argument, m_recoilGraphExponent)), wide(divisor))); // ELF calls 0827D769
    }
    // The dynamically bound powf returns in ST0 at 0x0827D769/0x0827D94D.
    // The native fixed library carrier retains it through the addition or division above.
    if (m_goBackOnRecoil)
    {
        const float halfLast = store(mul(wide(-0.5f),
            wide(m_recoilGraph[static_cast<std::size_t>(m_recoilGraphFrameCount - 1)])));
        const int extraFrames = toIntTruncate(wide(store(mul(
            wide(static_cast<float>(m_recoilGraphFrameCount)), wide(0.25f)))));
        const int graphSize = lowWord(static_cast<unsigned int>(m_recoilGraphFrameCount)
                                   + static_cast<unsigned int>(extraFrames));
        m_recoilGraphGoBack.resize(static_cast<std::size_t>(graphSize), 0.0f);
        Real positiveTotal = wide(0), nonPositiveTotal = wide(0);
        for (int i = 0; i < graphSize; ++i)
        {
            const Real scaled = mul(add(wide(0.5f), wide(1)), wide(m_recoilGraph[
                static_cast<std::size_t>(i >= extraFrames ? i - extraFrames : extraFrames - i)]));
            const float value = store(i >= extraFrames
                ? add(scaled, wide(halfLast)) : sub(wide(halfLast), scaled));
            m_recoilGraphGoBack[static_cast<std::size_t>(i)] = value;
            if (quietGreater(wide(value), wide(0)))
                positiveTotal = add(wide(value), positiveTotal);
            else
                nonPositiveTotal = add(wide(value), nonPositiveTotal);
        }
        const Real positiveScale = div(positiveTotal, -nonPositiveTotal);
        for (int i = 0; i < graphSize; ++i)
        {
            float& value = m_recoilGraphGoBack[static_cast<std::size_t>(i)];
            if (quietGreater(wide(value), wide(0)))
                value = store(div(wide(value), positiveScale));
        }
    }
#else
    m_recoilGraph.resize(static_cast<std::size_t>(m_recoilGraphFrameCount), 0.0f);

    float total = 0.0f;
    for (int i = 0; i < m_recoilGraphFrameCount; ++i)
        total += std::pow(static_cast<float>(i) + 1.0f, m_recoilGraphExponent);

    const float divisor = total / m_recoilGraphTotalMovement;
    for (int i = 0; i < m_recoilGraphFrameCount; ++i)
    {
        m_recoilGraph[static_cast<std::size_t>(i)] =
            -std::pow(static_cast<float>(i) + 1.0f, m_recoilGraphExponent) / divisor;
    }

    if (m_goBackOnRecoil)
    {
        const float halfLast = -0.5f
            * m_recoilGraph[static_cast<std::size_t>(m_recoilGraphFrameCount - 1)];
        const int extraFrames = static_cast<int>(
            static_cast<float>(m_recoilGraphFrameCount) * 0.25f);
        const int graphSize = m_recoilGraphFrameCount + extraFrames;
        m_recoilGraphGoBack.resize(static_cast<std::size_t>(graphSize), 0.0f);

        float positiveTotal = 0.0f;
        float nonPositiveTotal = 0.0f;
        for (int i = 0; i < graphSize; ++i)
        {
            float value;
            if (i >= extraFrames)
            {
                value = 1.5f * m_recoilGraph[static_cast<std::size_t>(i - extraFrames)]
                      + halfLast;
            }
            else
            {
                value = halfLast
                      - 1.5f * m_recoilGraph[static_cast<std::size_t>(extraFrames - i)];
            }
            m_recoilGraphGoBack[static_cast<std::size_t>(i)] = value;
            if (value <= 0.0f)
                nonPositiveTotal += value;
            else
                positiveTotal += value;
        }

        const float positiveScale = positiveTotal / -nonPositiveTotal;
        for (int i = 0; i < graphSize; ++i)
        {
            float& value = m_recoilGraphGoBack[static_cast<std::size_t>(i)];
            if (value > 0.0f)
                value /= positiveScale;
        }
    }
    // When goBackOnRecoil is false, retail deliberately leaves any prior go-back graph intact.
#endif
}

bool SoldierBasedRecoilCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    if (m_hasRecoilForce)
    {
        script << "ObjectTemplate.recoil.hasRecoilForce 1" << std::endl;
        if (!m_goBackOnRecoil)
            script << "ObjectTemplate.recoil.goBackOnRecoil 0" << std::endl;
        if (m_recoilForceUp.distribution != CRD_NONE || m_recoilForceUp.value != 1.0f)
            script << "ObjectTemplate.recoil.recoilForceUp " << m_recoilForceUp << std::endl;
        if (m_recoilForceLeftRight.distribution != CRD_NONE
            || m_recoilForceLeftRight.value != 0.0f)
        {
            script << "ObjectTemplate.recoil.recoilForceLeftRight "
                   << m_recoilForceLeftRight << std::endl;
        }
        if (m_zoomModifier != 1.0f)
            script << "ObjectTemplate.recoil.zoomModifier " << m_zoomModifier << std::endl;
        if (m_recoilGraphFrameCount != 8)
        {
            script << "ObjectTemplate.recoil.recoilGraphFrameCount "
                   << m_recoilGraphFrameCount << std::endl;
        }
        if (m_recoilGraphExponent != 2.0f)
        {
            script << "ObjectTemplate.recoil.recoilGraphExponent "
                   << m_recoilGraphExponent << std::endl;
        }
        if (m_recoilGraphTotalMovement != 2.0f)
        {
            script << "ObjectTemplate.recoil.recoilGraphTotalMovement "
                   << m_recoilGraphTotalMovement << std::endl;
        }
    }

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
