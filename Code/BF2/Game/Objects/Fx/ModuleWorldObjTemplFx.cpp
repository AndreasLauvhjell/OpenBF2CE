// One translation unit owns this original console list; registration follows ELF instance addresses.
// Decal, emitter and particle template console bindings.
// Source path is attested by the ELF anonymous namespace.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/ConsoleVectorCopy.h"
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"
#include "../TemplateLeaves.h"
#include "DecalTemplate.h"                                // the Decal block's accessor receivers
#include "EffectBundle.h"
#include "AirDraftEffectBundleTemplate.h"
#include "WheelEffectBundleTemplate.h"
#include "../../../Scene/Object/ObjectManager.h"

namespace dice { namespace hfe { namespace world {
// [CHOSEN, not recovered] Console metadata alias for the numeric material/paint flags.
typedef unsigned int uint;
namespace {
const char* const kObjTemplFxConsoleTag = "world.objTemplFx";
bool particleConsoleReadAvailable(const ConsoleObject* binding);
// ELF 0x086ACD10: exact template class, not queryImplementation; subclasses are refused.
// BF2.exe 0x0055F21B.
EffectBundle* getActiveEffectBundle()
{
    IObject* const object = objectManager->getActiveObject();
    if (object)
    {
        const IObjectTemplate* const value = object->getTemplate();
        if (value && value->getClassID() == CID_EffectBundleTemplate)
            return static_cast<EffectBundle*>(object);
    }
    return 0;
}
AirDraftEffectBundleTemplate* activeAirDraft()
{
    return static_cast<AirDraftEffectBundleTemplate*>(getActiveTemplate(CID_AirDraftEffectBundleTemplate));
}
WheelEffectBundleTemplate* activeWheelEffect()
{
    return static_cast<WheelEffectBundleTemplate*>(getActiveTemplate(CID_WheelEffectBundleTemplate));
}
GroundEffectBundleTemplate* activeGroundEffectBundle()
{
    return static_cast<GroundEffectBundleTemplate*>(getActiveTemplate(CID_GroundEffectBundleTemplate));
}
void setEffectAlpha(float value) { getActiveEffectBundle()->setAlphaIntensityForAllEffects(value); }
void setEffectEmitScale(float value) { getActiveEffectBundle()->setEmitScaleFactorForAllEffects(value); }
void setEffectEmitSpeedScale(float value) { getActiveEffectBundle()->setEmitSpeedScaleFactorForAllEffects(value); }
void setEffectAgeScale(float value) { getActiveEffectBundle()->setAgeScaleFactorForAllEffects(value); }
void setEffectStartAge(float value) { getActiveEffectBundle()->setStartAgeForAllEffects(value); }
EmitterTemplate* activeEmitter()
{
    return static_cast<EmitterTemplate*>(getActiveTemplate(CID_EmitterTemplate));
}
void setEmitterStartProbability(float value) { activeEmitter()->setStartProbability(value); }
void setEmitterZRotationSnap(float value)
{
    activeEmitter()->m_zRotationSnap = value > 1.0f ? value : 1.0f;
}
template<int Index> void setAlternateTemplate(const std::string& value)
{
    EmitterTemplate* emitter = activeEmitter();
    emitter->m_alternateTemplates[Index] = value;
    emitter->updateNumAlternateTemplates();
}
}

struct EffectBundleConsoleAccess
{
    // [PLATFORM] ELF 0x086C9800 preserves unordered input. BF2.exe 0x0055FE8D
    // (clamp 0x00402EE0) and bf2_w32ded.exe 0x004F80A0 (0x00402500) select zero.
    static void setSoundIntensity(float value)
    {
        EffectBundle* const bundle = getActiveEffectBundle();
#if !DEDICATED || defined(_WIN32)
        bundle->m_soundIntensity = value >= 0.0f ? (value > 1.0f ? 1.0f : value) : 0.0f;
#else
        bundle->m_soundIntensity = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
#endif
    }
};

// ELF ConsoleClass71..76 (initializer 0x086C5D26), executors 0x086C8680/0x086C8A00/
// 0x086C8D80/0x086C9100/0x086C9480/0x086C9800: nondynamic, one float, void result.

// ELF defaults at 0x86C55B9 / BF2.exe 0x84F7E6: ObjectTemplate, full access, category zero - one
// SetConsoleClassDefaults for every block of this TU (the Decal block right below, the Emitter
// block after it, then the Particle block).

// Class-gated decal bindings: properties get/set, while relative frame-size methods require one argument.
// Preserve int metadata over unsigned frame accessors and Vec3ColorFloat conversion.
// Animation reads require a renderer template; dedicated setters safely see a null handle.
namespace {
DecalTemplate* activeDecal()
{
    return static_cast<DecalTemplate*>(getActiveTemplate(CID_DecalTemplate));
}
EnvMapTemplate* activeEnvMap()
{
    return static_cast<EnvMapTemplate*>(getActiveTemplate(CID_EnvMapTemplate));
}
// ConsoleClass102 / 103: straight to the accessor on a freshly fetched template.
void decalSetAnimationFrameWidthRelative(float width)
{
    activeDecal()->setAnimationFrameWidthRelative(width);
}
void decalSetAnimationFrameHeightRelative(float height)
{
    activeDecal()->setAnimationFrameHeightRelative(height);
}
} // namespace

// [CHOSEN, not recovered] Retail's console metadata spelling for the Decal `color` row - the same
// local-typedef device as ModuleWorldObjTemplBase.cpp's Vec3ColorFloatIntensity. The type behind
// the name is a Vec3 (see the evidence above; DecalTemplate::setColor takes `const Vec3&`, ELF
// _ZN...8setColorERKNS0_4Vec3E).
typedef Math::Vec3 Vec3ColorFloat;


namespace {
// [CHOSEN] class spelling, recovered ConsoleClass124 behavior. The generic conversion macro
// discards a parsed value on failbit; this retail parser consumes EOF with get() after its last
// key, so its converter must keep the direct static assignment at ELF 0x86D2CF0 / PE 0x4FB2E0.
class EmitterCurveConsole : public ConsoleObjectBaseImpl
{
public:
    EmitterCurveConsole()
    {
        m_objectName = consoleDefaultName();
        m_functionName = "intensityOverTime";
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_type = 1; m_minNoArgs = 0; m_maxNoArgs = 1;
        m_returnType = "OverTimeDistribution";
        m_argTypes[0] = "OverTimeDistribution";
        m_argNeedsConversion[0] = -1;
        m_isDynamic = true; m_hasReturnValue = false;
        consoleBindingList(kObjTemplFxConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return activeEmitter() != 0; }
    void executeObjectMethod() override
    {
        if (m_argCount == 1)
        {
            // ELF 0x086D2FB0, client 0x00561DF3, dedicated 0x004FB250:
            // capture the complete curve before querying the active emitter.
            const OverTimeDistribution argument = BF2_CC_ARG(OverTimeDistribution, 0);
            m_hasReturnValue = false;
            activeEmitter()->m_intensityOverTime = argument;
        }
        else if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = activeEmitter()->m_intensityOverTime;
        }
    }
    void setArgFromString(int index, const std::string& value) override
    {
        if (index == 1)
        {
            static OverTimeDistribution distribution;
            std::istringstream input(value);
            input >> distribution;
            m_args[0] = reinterpret_cast<std::string*>(&distribution);
        }
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    OverTimeDistribution m_returnValue;
};

}

ConsoleObjectList& objTemplFxConsoleObjects()
{
    return consoleBindingList(kObjTemplFxConsoleTag);
}
} } } // namespace dice::hfe::world

// Particle template properties preserve direct-field, accessor and helper-setter behavior.
// Method rows have exact argument counts and nondynamic metadata; the receiver must be a ParticleTemplate.
#include "ParticleTemplate.h"
#include "../../../Core/Types.h"                          // U32 - the retail metadata spelling
#include "../../../Physics/PhysicsType.h"                 // physicsType's enum and stream pair

namespace dice { namespace hfe { namespace world {
namespace {
ParticleTemplate* activeParticle()
{
    return static_cast<ParticleTemplate*>(getActiveTemplate(CID_ParticleTemplate));
}
#if !DEDICATED
template<void (ParticleTemplate::*Setter)(const Vec3&)>
void setParticleVector(const Vec3& value)
{
    const Vec3 copied = copyConsoleVector(value);
    (activeParticle()->*Setter)(copied);
}
#endif
// geometryPart / collisionPart (ConsoleClass167 / 170): SET through the template's own virtual
// setter (ELF +0xF0 / +0xF4, PE +0xE0 / +0xE4), GET a raw read of +0x5C / +0x60.
void particleGeometryPartSet(int value) { activeParticle()->setGeometryPart(value); }
void particleCollisionPartSet(int value) { activeParticle()->setCollisionPart(value); }
// has{Response,Point,RotationalPoint}Physics (ConsoleClass174 / 175 / 176): the byte, then
// checkPhysicsTypes (ELF 0x820C1D0, PE 0x64AA20) - on the same template, fetched once.
void particleHasResponsePhysicsSet(bool value)
{
    ParticleTemplate* const particle = activeParticle();
    particle->m_hasResponsePhysics = value;
    particle->checkPhysicsTypes();
}
void particleHasPointPhysicsSet(bool value)
{
    ParticleTemplate* const particle = activeParticle();
    particle->m_hasPointPhysics = value;
    particle->checkPhysicsTypes();
}
void particleHasRotationalPointPhysicsSet(bool value)
{
    ParticleTemplate* const particle = activeParticle();
    particle->m_hasRotationalPointPhysics = value;
    particle->checkPhysicsTypes();
}
// physicsType (ConsoleClass178, ELF 0x86E2060 / PE 0x565586): the template is fetched first, then
// the value is stored only for 0..4 (ELF `cmp esi, 4; ja`, PE `jl` / `cmp edi, 5; jge`) - anything
// else is dropped without a word.
void particlePhysicsTypeSet(PhysicsType value)
{
    ParticleTemplate* const particle = activeParticle();
    if (static_cast<unsigned int>(value) <= 4u)
        particle->m_physicsType = static_cast<int>(value);
}
// addToCollisionGroup (ConsoleClass179, ELF 0x86E2420 / PE 0x565780): OR, never a store.
void particleAddToCollisionGroup(U32 value) { activeParticle()->m_collisionGroups |= value; }
// isSleeping (ConsoleClass192, ELF 0x86E65F0 / PE 0x56677D): bit 0 only.
void particleIsSleepingSet(bool value) { activeParticle()->m_isSleeping = value ? 1 : 0; }
// mapMaterial (ConsoleClass206, ELF 0x86EB830 / PE 0x567859): argc exactly 3, straight to the
// template's own mapMaterial (ELF +0xF8 / PE +0xE8), which overwrites both name and value.
void particleMapMaterial(unsigned int index, const std::string& material, unsigned int flags)
{
    activeParticle()->mapMaterial(index, material, flags);
}

// The four curve rows (ConsoleClass202..205) - the same generated class as this TU's Emitter curve
// (ConsoleClass124 / EmitterCurveConsole above) and read the same way: each setArgFromString
// (ELF 0x86E97F0 / 0x86E9F00 / 0x86EA610 / 0x86EAD20) parses into its OWN guarded function-local
// OverTimeDistribution(1.0f) with the inlined operator>> and plants its address with no failbit
// test, and each executor copies the 0x1AC block whole in both arms. One class template per
// member, so every row keeps its own static exactly as the four generated classes do.
template <OverTimeDistribution ParticleTemplate::*Member>
class ParticleCurveConsole : public ConsoleObjectBaseImpl
{
public:
    explicit ParticleCurveConsole(const char* name)
    {
        m_objectName = consoleDefaultName();
        m_functionName = name;
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_type = 1; m_minNoArgs = 0; m_maxNoArgs = 1;
        m_returnType = "OverTimeDistribution";
        m_argTypes[0] = "OverTimeDistribution";
        m_argNeedsConversion[0] = -1;
        m_isDynamic = true; m_hasReturnValue = false;
        consoleBindingList(kObjTemplFxConsoleTag).push_back(this);
    }
    bool isObjectActive() const override { return activeParticle() != 0; }
    void executeObjectMethod() override
    {
        if (m_argCount == 1)
        {
            // ELF 0x086E9AB0/0x086EA1C0/0x086EA8D0/0x086EAFE0;
            // client 0x0056727C/0x005673E8/0x00567554/0x005676C0;
            // dedicated 0x00503090/0x00503290/0x005034B0/0x005036B0.
            const OverTimeDistribution argument = BF2_CC_ARG(OverTimeDistribution, 0);
            m_hasReturnValue = false;
            activeParticle()->*Member = argument;
        }
        else if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = activeParticle()->*Member;
        }
    }
    void setArgFromString(int index, const std::string& value) override
    {
        if (index == 1)
        {
            static OverTimeDistribution distribution;
            std::istringstream input(value);
            input >> distribution;
            m_args[0] = reinterpret_cast<std::string*>(&distribution);
        }
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    OverTimeDistribution m_returnValue;
};
} // namespace


namespace {

} // namespace

// ELF ConsoleClass437, executor 0x08718590: AirDraftEffectBundleTemplate byte +0x2D0.
// ELF defaults 0x086B750C.

// ELF ConsoleClass438, executor 0x08718BD0: AirDraftEffectBundleTemplate string +0x2C0.


} } } // namespace dice::hfe::world


// Effect-bundle helpers from the original ModuleWorldObjTemplFx.cpp.
// ELF ConsoleClass474..563/572; full executors and registration metadata read.
// Client PE examples: TTL 571357, startAtCreation 571976, properties 571D02,
// emit-frequency bound 575E48, water threshold 57660D, enableParticles 57672A.
// These bindings share the existing module's list; they introduce no new module or ABI.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"
#include "EffectBundleTemplate.h"
#include "AirDraftEffectBundleTemplate.h"
#include "WheelEffectBundleTemplate.h"
#include <cstring>
#include "Emitter.h"                         // Emitter::mDebugNoOldParticles - enableOldParticles

namespace dice { namespace hfe { namespace world {
extern bool g_effectsDisabled;
namespace {
const char* const kEffectConsoleTag = "world.objTemplFx";
EffectBundleTemplate* activeEffectBundle()
{
    return static_cast<EffectBundleTemplate*>(getActiveTemplate(CID_EffectBundleTemplate));
}
// ELF 86ACE30: preserve the repeated lookup and EffectBundle -> AirDraft -> Wheel ordering.
EffectProperties* activeEffectProperties()
{
    if (EffectBundleTemplate* value = activeEffectBundle())
        return value;
    if (AirDraftEffectBundleTemplate* value = static_cast<AirDraftEffectBundleTemplate*>(
            getActiveTemplate(CID_AirDraftEffectBundleTemplate)))
        return value;
    return static_cast<WheelEffectBundleTemplate*>(getActiveTemplate(CID_WheelEffectBundleTemplate));
}
// The air-draft bundle is the only class gated by CID_AirDraftEffectBundleTemplate; its
// engineInfluence / startDistance / maxDistance floats are the PE block behind that gate.
AirDraftEffectBundleTemplate* activeAirDraftEffectBundle()
{
    return static_cast<AirDraftEffectBundleTemplate*>(
        getActiveTemplate(CID_AirDraftEffectBundleTemplate));
}
void setAirDraftEngineInfluence(float v) { activeAirDraftEffectBundle()->m_field2C4 = v; }
void setAirDraftStartDistance(float v) { activeAirDraftEffectBundle()->m_field2C8 = v; }
void setAirDraftMaxDistance(float v) { activeAirDraftEffectBundle()->m_field2CC = v; }
void addWorkOnMaterial(int material) { activeEffectBundle()->m_vec318.push_back(material); }
void setEffectWaterHeight(float value)
{
    std::memcpy(&activeEffectBundle()->m_field33C, &value, sizeof(value));
}
float getEffectWaterHeight()
{
    float value;
    std::memcpy(&value, &activeEffectBundle()->m_field33C, sizeof(value));
    return value;
}
void setParticlesEnabled(bool enabled) { g_effectsDisabled = !enabled; }
}

// ELF defaults 0x086B0559.

// objectTemplate.engineInfluence / startDistance / maxDistance - dedicated PE gate sub_512000 =
// `getActiveTemplate(0x9485 = CID_AirDraftEffectBundleTemplate) != 0`; executors 0x512400 / 0x512080
// / 0x512240 read and write the PE floats +904 / +908 / +912, which are openBF2 m_field2C4 / m_field2C8
// / m_field2CC (the constant +0xC4 delta). All three are set/get properties with m_isDynamic = 1.
// ELF defaults 0x086B750C.

// The generated Vec2 and bool executor streams are identical except for their two virtual
// call offsets. All 48 pairs were compared against ELF 871C2B0/871C840, including the
// separate SpeedInDof slot and AgeScaleFactor's capitalized script spelling.
// ELF defaults 0x086B406C.

// ELF defaults 0x086B3691.

// ELF defaults 0x086B2CB6.

// ELF defaults 0x086B22DB.

// ELF defaults 0x086B1900.

// ELF defaults 0x086B0F25.

// ELF 86AFBF6/8731110: unlike the template properties this global binding is static.
#define BF2_EFFECT_ENABLE_BINDING() \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(enableParticles, 1, 0, 1, "bool", false) \
        m_argTypes[0] = "bool"; \
    BF2_CC_TAIL(1, kEffectConsoleTag) \
    bool isObjectActive() const override { return true; } \
    void executeObjectMethod() override \
    { \
        if (m_argCount == 1) { m_hasReturnValue = false; setParticlesEnabled(BF2_CC_ARG(bool, 0)); } \
        else if (m_argCount == 0) { m_hasReturnValue = true; m_returnValue = !g_effectsDisabled; } \
    } \
    void setArgFromString(int index, const std::string& value) override { BF2_CC_CONVERT(bool, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    bool m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

// `Particles.enableOldParticles` - ELF ConsoleClass573 (registration 0x86AFAA0, executor 0x8731640) /
// BF2.exe ctor 0x576769, executor 0x576827; The exact twin of
// enableParticles above and registered right after it, under the same "Particles" object: type 1,
// argc 0..1, "bool"/"bool", not dynamic, isObjectActive `return 1`. GET answers
// !Emitter::mDebugNoOldParticles, SET stores !arg; the client Emitter spawns nothing while it is set.
// No stock content uses it.
namespace {
void setOldParticlesEnabled(bool enabled) { Emitter::mDebugNoOldParticles = !enabled; }
}
#define BF2_OLD_PARTICLES_ENABLE_BINDING() \
namespace { \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl \
{ \
    BF2_CC_HEAD(enableOldParticles, 1, 0, 1, "bool", false) \
        m_argTypes[0] = "bool"; \
    BF2_CC_TAIL(1, kEffectConsoleTag) \
    bool isObjectActive() const override { return true; } \
    void executeObjectMethod() override \
    { \
        if (m_argCount == 1) { m_hasReturnValue = false; setOldParticlesEnabled(BF2_CC_ARG(bool, 0)); } \
        else if (m_argCount == 0) { m_hasReturnValue = true; m_returnValue = !Emitter::mDebugNoOldParticles; } \
    } \
    void setArgFromString(int index, const std::string& value) override { BF2_CC_CONVERT(bool, 1) } \
    BF2_CC_RETURN_AS_STRING \
    BF2_CC_COMMON_HOOKS \
private: \
    bool m_returnValue; \
}; \
static BF2_CC_NAME BF2_CC_INSTANCE; \
}

} } } // namespace dice::hfe::world


// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {

} } } // namespace dice::hfe::world

// Particle-system helpers from the original ModuleWorldObjTemplFx.cpp.
// Full ELF ConsoleClass246..448 executor/selection streams read and cross-checked with the client PE.
// This is the bounded stock-soldier swimming property surface, shared with ordinary sprites.
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/Ids.h"
#include "../../../Scene/Object/ObjectTemplateUtil.h"
#include "ParticleSystemTemplates.h"

namespace dice { namespace hfe { namespace world {
namespace {
const char* const kParticleConsoleTag = "world.objTemplFx";
SpriteParticleSystemTemplate* activeSpriteParticle()
{
    return static_cast<SpriteParticleSystemTemplate*>(getActiveTemplate(CID_SpriteParticleSystemTemplate));
}
NonScreenAlignedParticleSystemTemplate* activeNsaParticle()
{
    return static_cast<NonScreenAlignedParticleSystemTemplate*>(getActiveTemplate(CID_NonScreenAlignedParticleSystemTemplate));
}
// ELF 86ACD60 / client PE 55F24C: preserve the lookup order, including the emitter leaf.
ParticleSystemTemplateBase* activeParticleBase()
{
    if (IObjectTemplate* value = getActiveTemplate(CID_SpriteParticleSystemTemplate))
        return static_cast<ParticleSystemTemplateBase*>(value);
    if (IObjectTemplate* value = getActiveTemplate(CID_MeshParticleSystemTemplate))
        return static_cast<ParticleSystemTemplateBase*>(value);
    if (IObjectTemplate* value = getActiveTemplate(CID_ParticleSystemEmitterTemplate))
        return static_cast<ParticleSystemTemplateBase*>(value);
    if (IObjectTemplate* value = getActiveTemplate(CID_TrailSystemTemplate))
        return static_cast<ParticleSystemTemplateBase*>(value);
    return activeNsaParticle();
}
// ELF 86ACDD0 / client PE 55F298: the sprite-base selector excludes ParticleSystemEmitter.
SpriteParticleSystemTemplateBase* activeParticleSpriteBase()
{
    if (IObjectTemplate* value = getActiveTemplate(CID_SpriteParticleSystemTemplate))
        return static_cast<SpriteParticleSystemTemplateBase*>(value);
    if (IObjectTemplate* value = getActiveTemplate(CID_MeshParticleSystemTemplate))
        return static_cast<SpriteParticleSystemTemplateBase*>(value);
    if (IObjectTemplate* value = getActiveTemplate(CID_TrailSystemTemplate))
        return static_cast<SpriteParticleSystemTemplateBase*>(value);
    return activeNsaParticle();
}
}

// [CHOSEN, not recovered] Console metadata alias for a three-float colour; the generated colour
// executors move three dwords (the Math type of the same name holds four floats).
typedef Math::Vec3 Vec3ColorFloatIntensity;

namespace {
void spriteSetAnimationFrameWidthRelative(float value)
{
    activeSpriteParticle()->setAnimationFrameWidthRelative(value);
}
void spriteSetAnimationFrameHeightRelative(float value)
{
    activeSpriteParticle()->setAnimationFrameHeightRelative(value);
}
void nsaSetAnimationFrameWidthRelative(float value)
{
    activeNsaParticle()->setAnimationFrameWidthRelative(value);
}
void nsaSetAnimationFrameHeightRelative(float value)
{
    activeNsaParticle()->setAnimationFrameHeightRelative(value);
}
} // namespace

// ELF defaults 0x086B8BC2.

// ELF defaults 0x086B750C.

// ELF defaults 0x086BE28F.

// ELF defaults 0x086B750C.

// ELF defaults 0x086BE28F.

// ELF defaults 0x086B750C.

// ELF defaults 0x086BE28F.

// ELF defaults 0x086B750C.

// ELF defaults 0x086BE28F.

// ELF defaults 0x086B8BC2.

// BF2.exe 0x56802A/0x568143, executors 0x5680E8/0x568213: ObjectTemplate, access 2,
// category 21. Static systems use the sprite base; near culling uses only ordinary sprites.

// BF2.exe constructor/converter/executor 0x56D208/0x56D279/0x56D2C6; shared four-class receiver.

// ELF defaults 0x086B750C.

// ELF defaults 0x086B8BC2.

// ELF defaults 0x086BAC53.

// ELF ConsoleClass331/332, executors 0x086FDA50/0x086FDFE0: sprite-only, int metadata.

namespace {
TrailSystemTemplate* activeTrailParticle()
{
    return static_cast<TrailSystemTemplate*>(getActiveTemplate(CID_TrailSystemTemplate));
}
void trailSetAnimationFrameWidthRelative(float value)
{
    activeTrailParticle()->setAnimationFrameWidthRelative(value);
}
void trailSetAnimationFrameHeightRelative(float value)
{
    activeTrailParticle()->setAnimationFrameHeightRelative(value);
}
}

// Trail overloads: ELF ConsoleClass316/317/319/320/338/339/342..345/371..373.
// PE names and signatures preserve stock textureName and the two setAnimationFrame... commands.
// ELF defaults 0x086BBC2E.

// ELF defaults 0x086BAC53.

// ELF ConsoleClass340/341, executors 0x08700800/0x08700D90: trail-only, int metadata.

// ELF defaults 0x086B8BC2.

// ELF defaults 0x086BBC2E.

// ELF defaults 0x086B8BC2.

// Non-screen-aligned sprites have their own retail overloads and descriptor-tail slots.
// ELF defaults 0x086BBC2E.

// ELF defaults 0x086B750C.

// ELF defaults 0x086B8BC2.

// ELF defaults 0x086BAC53.

// ELF ConsoleClass350/351, executors 0x087035B0/0x08703B40: NSA-only, int metadata.

// Mesh-particle and emitter properties use class-specific active-template checks.
namespace {
MeshParticleSystemTemplate* activeMeshParticle()
{
    return static_cast<MeshParticleSystemTemplate*>(getActiveTemplate(CID_MeshParticleSystemTemplate));
}
ParticleSystemEmitterTemplate* activeParticleEmitter()
{
    return static_cast<ParticleSystemEmitterTemplate*>(getActiveTemplate(CID_ParticleSystemEmitterTemplate));
}

// [CHOSEN, not recovered] Retail fix: Particle template reads refuse absent descriptors
// (docs/retail-fixes.md). ELF getter/initializer inventory: particle-template-reads.csv.
// Setters and reads with a descriptor never change. Preserve the shipped null-safe getters too.
bool particleConsoleReadAvailable(const ConsoleObject* binding)
{
    if (binding->getType() != 1 || compareIgnoreCase(binding->getObjectName(), "ObjectTemplate") != 0)
        return true;
    const ParticleSystemTemplateBase* const particle = activeParticleBase();
    if (!particle || particle->hasParticleSystemDescriptor())
        return true;
    const char* const name = binding->getFunctionName();
    if (compareIgnoreCase(name, "emitterType") == 0 ||
        compareIgnoreCase(name, "showInFirstPerson") == 0 ||
        compareIgnoreCase(name, "showInThirdPerson") == 0)
        return true;
    // ELF 0x082130D0/0x082131D0/0x08213250/0x08213340 already guard m_impl.
    if (activeSpriteParticle() && (compareIgnoreCase(name, "particleType") == 0 ||
        compareIgnoreCase(name, "drawOrder") == 0 || compareIgnoreCase(name, "textureName") == 0 ||
        compareIgnoreCase(name, "randomRotationSpeed") == 0))
        return true;
    // ELF 0x08203E40/0x08204630/0x08204690 already guard m_impl.
    return activeMeshParticle() && (compareIgnoreCase(name, "blendMode") == 0 ||
        compareIgnoreCase(name, "drawOrder") == 0 || compareIgnoreCase(name, "geometry") == 0);
}
}

// Mesh overloads: ELF ConsoleClass309 blendMode (+0x12C/+0x130), 310 drawOrder (+0x138/+0x13C),
// 311 writeZ, 321 geometry (+0x144/+0x148), 387 directionalScale, 390 randomRotationSpeed
// (+0x154/+0x158), 391 rotationSpeed (+0x15C/+0x160), 398 randomRotation (+0x14C/+0x150).
// ELF defaults 0x086BBC2E.

// ELF defaults 0x086B750C.

// Emitter overloads: ELF ConsoleClass322 particleSystemTemplate (+0x124/+0x128), 370
// transparencyGraph (the base's setter - the sprite-base selector above excludes emitters), 393
// randomRotationSpeed (+0x134/+0x138), 394 rotationSpeed (+0x13C/+0x140), 399 randomRotation
// (+0x12C/+0x130), 417 speedFromParticle (+0x144/+0x148).
// ELF defaults 0x086BBC2E.

// ELF defaults 0x086B8BC2.

// ELF defaults 0x086B750C.

} } } // namespace dice::hfe::world


// Registration order follows the original ELF list instances.
namespace dice { namespace hfe { namespace world {


} } } // namespace dice::hfe::world

// Static declarations retain the original list order in every image.
namespace dice { namespace hfe { namespace world {
BF2_CONSOLE_OBJECT("effectTweak", 2, 0)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAlphaIntensityForAllEffects,
    setEffectAlpha, getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setEmitScaleFactorForAllEffects,
    setEffectEmitScale, getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setEmitSpeedScaleFactorForAllEffects,
    setEffectEmitSpeedScale, getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAgeScaleFactorForAllEffects,
    setEffectAgeScale, getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setStartAgeForAllEffects,
    setEffectStartAge, getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSoundIntensity, EffectBundleConsoleAccess::setSoundIntensity,
    getActiveEffectBundle() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 0)
// ELF ConsoleClass83, executor 0x086C9D40: EnvMapTemplate's accessor pair.
BF2_CONSOLE_PROPERTY(isStatic, bool, activeEnvMap(), setIsStatic, getIsStatic, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(isStatic, bool, activeDecal(), setIsStatic, getIsStatic, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(usedOnTransparentMaterials, bool, activeDecal(), setUsedOnTransparentMaterials, getUsedOnTransparentMaterials, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(decalTextureName, std::string, activeDecal(), setDecalTextureName, getDecalTextureName, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(randomColorIntensity, float, activeDecal(), setRandomColorIntensity, getRandomColorIntensity, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(color, Vec3ColorFloat, activeDecal(), setColor, getColor, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(randomSize, float, activeDecal(), setRandomSize, getRandomSize, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(size, float, activeDecal(), setSize, getSize, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotation, float, activeDecal(), setRandomRotation, getRandomRotation, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(rotation, float, activeDecal(), setRotation, getRotation, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationEnable, bool, activeDecal(), setAnimationEnable, getAnimationEnable, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationSpeed, float, activeDecal(), setAnimationSpeed, getAnimationSpeed, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameWidth, int, activeDecal(), setAnimationFrameWidth, getAnimationFrameWidth, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameHeight, int, activeDecal(), setAnimationFrameHeight, getAnimationFrameHeight, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameWidthRelative, decalSetAnimationFrameWidthRelative,
    activeDecal() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameHeightRelative, decalSetAnimationFrameHeightRelative,
    activeDecal() != 0, float, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationRandomizedStartFrame, bool, activeDecal(), setAnimationRandomizedStartFrame, getAnimationRandomizedStartFrame, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCount, int, activeDecal(), setAnimationFrameCount, getAnimationFrameCount, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCountX, int, activeDecal(), setAnimationFrameCountX, getAnimationFrameCountX, kObjTemplFxConsoleTag)
// the Emitter block
// Every Emitter row below is a dynamic, zero-or-one-argument property. Distribution fields are
// assigned whole; these console executors deliberately do not invoke the separate clipping setter
// methods.
BF2_CONSOLE_FIELD(useCameraOrientation, bool, activeEmitter(), m_useCameraOrientation, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(looping, bool, activeEmitter(), m_looping, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(startAtCreation, bool, activeEmitter(), m_startAtCreation, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(intensityAtSpeed, float, activeEmitter(), m_intensityAtSpeed, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(addEmitterSpeed, bool, activeEmitter(), m_addEmitterSpeed, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(emitterSpeedScale, float, activeEmitter(), m_emitterSpeedScale, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN(startProbability, float, activeEmitter() != 0,
    activeEmitter()->m_startProbability, setEmitterStartProbability, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(lodDistance, float, activeEmitter(), m_lodDistance, kObjTemplFxConsoleTag)
namespace { EmitterCurveConsole emitterCurveConsole; }
BF2_CONSOLE_FIELD(delay, RandomDistribution, activeEmitter(), m_delay, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(timeToLive, RandomDistribution, activeEmitter(), m_timeToLive, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(intensity, RandomDistribution, activeEmitter(), m_intensity, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(relativePositionInDof, RandomDistribution, activeEmitter(), m_relativePosition[0], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(relativePositionInUp, RandomDistribution, activeEmitter(), m_relativePosition[1], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(relativePositionInRight, RandomDistribution, activeEmitter(), m_relativePosition[2], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(positionalSpeedInDof, RandomDistribution, activeEmitter(), m_positionalSpeed[0], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(positionalSpeedInUp, RandomDistribution, activeEmitter(), m_positionalSpeed[1], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(positionalSpeedInRight, RandomDistribution, activeEmitter(), m_positionalSpeed[2], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(rotationalSpeedInDof, RandomDistribution, activeEmitter(), m_rotationalSpeed[0], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(rotationalSpeedInUp, RandomDistribution, activeEmitter(), m_rotationalSpeed[1], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(rotationalSpeedInRight, RandomDistribution, activeEmitter(), m_rotationalSpeed[2], kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(startRotation, RandomDistribution, activeEmitter(), m_startRotation, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(zRotation, RandomDistribution, activeEmitter(), m_zRotation, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN(zRotationSnap, float, activeEmitter() != 0,
    activeEmitter()->m_zRotationSnap, setEmitterZRotationSnap, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(hasOverDamage, bool, activeEmitter(), m_hasOverDamage, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(noPhysics, bool, activeEmitter(), m_noPhysics, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(showInFirstPerson, bool, activeEmitter(), m_showInFirstPerson, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(showInThirdPerson, bool, activeEmitter(), m_showInThirdPerson, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(addChild, bool, activeEmitter(), m_addChild, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(moveToWaterSurface, bool, activeEmitter(), m_moveToWaterSurface, kObjTemplFxConsoleTag)
// ELF 0x086DB190, client 0x00563DD2, dedicated 0x004FE340: copy before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(template, std::string, activeEmitter() != 0, activeEmitter()->m_template,
    ([](const std::string& value) { activeEmitter()->m_template = value; }), kObjTemplFxConsoleTag)
// ELF 0x086DB810..0x086DD250 copy the input before selecting the emitter, then
// assign the selected name and recount every nonempty alternate slot.
// BF2.exe 0x00563F3F..0x00564517 and dedicated PE 0x004FE550..0x004FEDD0 agree.
BF2_CONSOLE_PROPERTY_FN_VALUE(alternateTemplate0, std::string, activeEmitter() != 0,
    activeEmitter()->m_alternateTemplates[0], setAlternateTemplate<0>, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(alternateTemplate1, std::string, activeEmitter() != 0,
    activeEmitter()->m_alternateTemplates[1], setAlternateTemplate<1>, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(alternateTemplate2, std::string, activeEmitter() != 0,
    activeEmitter()->m_alternateTemplates[2], setAlternateTemplate<2>, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(alternateTemplate3, std::string, activeEmitter() != 0,
    activeEmitter()->m_alternateTemplates[3], setAlternateTemplate<3>, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(alternateTemplate4, std::string, activeEmitter() != 0,
    activeEmitter()->m_alternateTemplates[4], setAlternateTemplate<4>, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(randomizeGeomPart, bool, activeEmitter(), m_randomizeGeomPart, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(useGeomPart, int, activeEmitter(), m_geometryPartId, kObjTemplFxConsoleTag)
// the 37 rows, in the ELF line order (166..206) = the retail registration order
BF2_CONSOLE_PROPERTY(geometry, std::string, activeParticle(), setGeometry, getGeometry, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN(geometryPart, int, activeParticle() != 0,
    activeParticle()->m_geometryPart, particleGeometryPartSet, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(usedOnTransparentSurface, bool, activeParticle(), m_usedOnTransparentSurface, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(collisionMesh, std::string, activeParticle(), setCollisionMesh, getCollisionMesh, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN(collisionPart, int, activeParticle() != 0,
    activeParticle()->m_collisionPart, particleCollisionPartSet, kObjTemplFxConsoleTag)
// ELF 0x086E0160, client 0x00564EE9, dedicated 0x004FFCA0: copy before selection.
BF2_CONSOLE_PROPERTY_FN_VALUE(collisionEffectName, std::string, activeParticle() != 0,
    activeParticle()->m_collisionEffectName,
    ([](const std::string& value) { activeParticle()->m_collisionEffectName = value; }), kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(hasMobilePhysics, bool, activeParticle(), m_hasMobilePhysics, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(hasCollisionPhysics, bool, activeParticle(), m_hasCollisionPhysics, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(hasResponsePhysics, particleHasResponsePhysicsSet,
    activeParticle() != 0, bool, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(hasPointPhysics, particleHasPointPhysicsSet,
    activeParticle() != 0, bool, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(hasRotationalPointPhysics, particleHasRotationalPointPhysicsSet,
    activeParticle() != 0, bool, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_RANGED(physicsType, PhysicsType,
    activeParticle() != 0, static_cast<PhysicsType>(activeParticle()->m_physicsType), particlePhysicsTypeSet, 0, 4, kObjTemplFxConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(addToCollisionGroup, particleAddToCollisionGroup,
    activeParticle() != 0, U32, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(collisionGroups, U32, activeParticle(), m_collisionGroups, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(timeToLive, RandomDistribution, activeParticle(), m_timeToLive, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(size, RandomDistribution, activeParticle(), m_size, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(gravityModifier, RandomDistribution, activeParticle(), m_gravityModifier, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(drag, RandomDistribution, activeParticle(), m_drag, kObjTemplFxConsoleTag)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(dragOffset, Vec3, activeParticle() != 0,
    copyConsoleVector(activeParticle()->m_dragOffset), setParticleVector<&ParticleTemplate::setDragOffset>, kObjTemplFxConsoleTag)
#else
BF2_CONSOLE_FIELD(dragOffset, Vec3, activeParticle(), m_dragOffset, kObjTemplFxConsoleTag)
#endif
BF2_CONSOLE_FIELD(mass, float, activeParticle(), m_mass, kObjTemplFxConsoleTag)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(centerOfMassOffset, Vec3, activeParticle() != 0,
    copyConsoleVector(activeParticle()->m_centerOfMassOffset), setParticleVector<&ParticleTemplate::setCenterOfMassOffset>, kObjTemplFxConsoleTag)
#else
BF2_CONSOLE_FIELD(centerOfMassOffset, Vec3, activeParticle(), m_centerOfMassOffset, kObjTemplFxConsoleTag)
#endif
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(centerOfCollisionOffset, Vec3, activeParticle() != 0,
    copyConsoleVector(activeParticle()->m_centerOfCollisionOffset), setParticleVector<&ParticleTemplate::setCenterOfCollisionOffset>, kObjTemplFxConsoleTag)
#else
BF2_CONSOLE_FIELD(centerOfCollisionOffset, Vec3, activeParticle(), m_centerOfCollisionOffset, kObjTemplFxConsoleTag)
#endif
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(inertiaModifier, Vec3, activeParticle() != 0,
    copyConsoleVector(activeParticle()->m_inertiaModifier), setParticleVector<&ParticleTemplate::setInertiaModifier>, kObjTemplFxConsoleTag)
#else
BF2_CONSOLE_FIELD(inertiaModifier, Vec3, activeParticle(), m_inertiaModifier, kObjTemplFxConsoleTag)
#endif
BF2_CONSOLE_PROPERTY_FN(isSleeping, bool, activeParticle() != 0,
    (activeParticle()->m_isSleeping & 1) != 0, particleIsSleepingSet, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(floaterMod, float, activeParticle(), m_floaterMod, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(otherCollisionLod, int, activeParticle(), m_otherCollisionLod, kObjTemplFxConsoleTag)
// Registered as "Transparency" - capital T - in both images (BF2.exe metadata; the ELF row writes
// +0xDC). Console names compare case-insensitively, so stock `ObjectTemplate.transparency` lines
// (444 of them) land here.
BF2_CONSOLE_FIELD(Transparency, RandomDistribution, activeParticle(), m_transparency, kObjTemplFxConsoleTag)
BF2_CONSOLE_PROPERTY(transparencyGraph, Vec4, activeParticle(), setTransparencyGraph, getTransparencyGraph, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(sizeModifierX, float, activeParticle(), m_sizeModifier.x, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(sizeModifierY, float, activeParticle(), m_sizeModifier.y, kObjTemplFxConsoleTag)
BF2_CONSOLE_FIELD(sizeModifierZ, float, activeParticle(), m_sizeModifier.z, kObjTemplFxConsoleTag)
#if !DEDICATED
BF2_CONSOLE_PROPERTY_FN(sizeModifier, Vec3, activeParticle() != 0,
    copyConsoleVector(activeParticle()->m_sizeModifier), setParticleVector<&ParticleTemplate::setSizeModifier>, kObjTemplFxConsoleTag)
#else
BF2_CONSOLE_FIELD(sizeModifier, Vec3, activeParticle(), m_sizeModifier, kObjTemplFxConsoleTag)
#endif
namespace { ParticleCurveConsole<&ParticleTemplate::m_sizeOverTime> particleSizeOverTimeConsole("sizeOverTime"); }
namespace { ParticleCurveConsole<&ParticleTemplate::m_gravityModifierOverTime>
    particleGravityModifierOverTimeConsole("gravityModifierOverTime"); }
namespace { ParticleCurveConsole<&ParticleTemplate::m_dragOverTime> particleDragOverTimeConsole("dragOverTime"); }
namespace { ParticleCurveConsole<&ParticleTemplate::m_alphaOverTime> particleAlphaOverTimeConsole("alphaOverTime"); }
// The retail metadata spells both numeric argTypes "uint"; the local alias above registers it.
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(mapMaterial, particleMapMaterial, activeParticle() != 0,
    uint, std::string, uint, kObjTemplFxConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 21)
// ELF 0x086EBE90, BF2.exe 0x005679FE and dedicated PE 0x00503B80 snapshot the name
// before selecting the particle template and dispatching its emitter-type setter.
BF2_CONSOLE_PROPERTY_FN_VALUE(emitterType, std::string, activeParticleBase() != 0,
    activeParticleBase()->getEmitterType(), activeParticleBase()->setEmitterType, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(isLocalSystem, bool, activeParticleBase() != 0,
    activeParticleBase()->getIsLocalSystem(), activeParticleBase()->setIsLocalSystem, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitFrequency, float, activeParticleBase(), setEmitFrequency, getEmitFrequency, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitTime, float, activeParticleBase(), setEmitTime, getEmitTime, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitDelay, float, activeParticleBase(), setEmitDelay, getEmitDelay, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(isLooping, bool, activeParticleBase(), setIsLooping, getIsLooping, kParticleConsoleTag)
// ELF 0x086EDF30, client 0x005680E8 and dedicated PE 0x00504660 capture the bool first.
BF2_CONSOLE_PROPERTY_FN_VALUE(isStaticSystem, bool, activeParticleSpriteBase() != 0,
    activeParticleSpriteBase()->getIsStaticSystem(), activeParticleSpriteBase()->setIsStaticSystem, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(nearCullingEnable, bool, activeSpriteParticle(), setNearCullingEnable, getNearCullingEnable, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitPrio, std::string, activeParticleBase(), setEmitPrio, getEmitPrio, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(LodDistance, std::string, activeParticleBase(), setLodDistance, getLodDistance, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(QualityLevel, std::string, activeParticleBase(), setQualityLevel, getQualityLevel, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(preWarmTime, float, activeParticleBase(), setPreWarmTime, getPreWarmTime, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomSpeed, float, activeParticleBase(), setRandomSpeed, getRandomSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeed, float, activeParticleBase(), setEmitSpeed, getEmitSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedGraph, Vec4, activeParticleBase(), setEmitSpeedGraph, getEmitSpeedGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitDirection, Vec3, activeParticleBase(), setEmitDirection, getEmitDirection, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomDirectionAngle, Vec3, activeParticleBase(), setRandomDirectionAngle, getRandomDirectionAngle, kParticleConsoleTag)
// ELF 0x086F21F0/0x086F27D0/0x086F2DB0, client 0x00568EAA/0x00569024/0x0056919E,
// dedicated PE 0x00505B50/0x00505D90/0x00505FD0 copy all five distribution words first.
BF2_CONSOLE_PROPERTY_FN_VALUE(emitRangeX, RandomDistribution, activeParticleBase() != 0,
    activeParticleBase()->getEmitRangeX(), activeParticleBase()->setEmitRangeX, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(emitRangeY, RandomDistribution, activeParticleBase() != 0,
    activeParticleBase()->getEmitRangeY(), activeParticleBase()->setEmitRangeY, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(emitRangeZ, RandomDistribution, activeParticleBase() != 0,
    activeParticleBase()->getEmitRangeZ(), activeParticleBase()->setEmitRangeZ, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(emitRadius, Vec3, activeParticleBase(), setEmitRadius, getEmitRadius, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(radialDirection, float, activeParticleBase() != 0,
    activeParticleBase()->getRadialDirection(), activeParticleBase()->setRadialDirection, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN_VALUE(randomRadialDirection, float, activeParticleBase() != 0,
    activeParticleBase()->getRandomRadialDirection(), activeParticleBase()->setRandomRadialDirection, kParticleConsoleTag)
// Tear-gas cloud properties: ELF ConsoleClass293..299 (ObjectTemplate order 123..129) / client PE
// ctor 0x56963D.. (executor 0x569782 -> 0x64F300/0x64F340). gasCloudType advertises the inclusive
// integer range 0..1 (PE 0x5697CA) and clamps through it.
BF2_CONSOLE_PROPERTY_FN_RANGED(gasCloudType, geom::GasCloudType, activeParticleBase() != 0,
                               activeParticleBase()->getGasCloudType(),
                               activeParticleBase()->setGasCloudType, 0, 1, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(blurryVisionTime, float, activeParticleBase(), setBlurryVisionTime, getBlurryVisionTime, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(blurryVisionHoldTime, float, activeParticleBase(), setBlurryVisionHoldTime, getBlurryVisionHoldTime, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(minGasCloudRadius, float, activeParticleBase(), setMinGasCloudRadius, getMinGasCloudRadius, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(maxGasCloudRadius, float, activeParticleBase(), setMaxGasCloudRadius, getMaxGasCloudRadius, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(gasCloudRadiusTime, float, activeParticleBase(), setGasCloudRadiusTime, getGasCloudRadiusTime, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(gasCloudDamage, float, activeParticleBase(), setGasCloudDamage, getGasCloudDamage, kParticleConsoleTag)
BF2_CONSOLE_FIELD(showInFirstPerson, bool, activeParticleBase(), m_byte40, kParticleConsoleTag)
BF2_CONSOLE_FIELD(showInThirdPerson, bool, activeParticleBase(), m_byte41, kParticleConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 22)
BF2_CONSOLE_PROPERTY(blendMode, std::string, activeMeshParticle(), setBlendMode, getBlendMode, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(drawOrder, std::string, activeMeshParticle(), setDrawOrder, getDrawOrder, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(writeZ, bool, activeMeshParticle(), setWriteZ, getWriteZ, kParticleConsoleTag)
// Ordinary sprites have their own retail overloads and descriptor-tail slots.
// ELF ConsoleClass312/313 (86F8C60/86F9310); client PE 56A591/56A70E.
// Stock muzzle flashes author Additive here; the template's constructor default is Sorted.
BF2_CONSOLE_PROPERTY(particleType, std::string, activeSpriteParticle(), setParticleType, getParticleType, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(drawOrder, std::string, activeSpriteParticle(), setDrawOrder, getDrawOrder, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(textureName, std::string, activeSpriteParticle(), setTextureName, getTextureName, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(textureName, std::string, activeNsaParticle(), setTextureName, getTextureName, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(textureName, std::string, activeTrailParticle(), setTextureName, getTextureName, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(numPlanes, int, activeTrailParticle(), setNumPlanes, getNumPlanes, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(textureTileFactor, float, activeTrailParticle(), setTextureTileFactor, getTextureTileFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(textureOffsetVelocity, float, activeTrailParticle(), setTextureOffsetVelocity, getTextureOffsetVelocity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(geometry, std::string, activeMeshParticle(), setGeometry, getGeometry, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(particleSystemTemplate, std::string, activeParticleEmitter(), setParticleSystemTemplate, getParticleSystemTemplate, kParticleConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 23)
BF2_CONSOLE_PROPERTY(animationEnable, bool, activeSpriteParticle(), setAnimationEnable, getAnimationEnable, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationPlayOnce, bool, activeSpriteParticle(), setAnimationPlayOnce, getAnimationPlayOnce, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationSpeed, float, activeSpriteParticle(), setAnimationSpeed, getAnimationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameWidth, int, activeSpriteParticle(), setAnimationFrameWidth, getAnimationFrameWidth, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameHeight, int, activeSpriteParticle(), setAnimationFrameHeight, getAnimationFrameHeight, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameWidthRelative, spriteSetAnimationFrameWidthRelative, activeSpriteParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameHeightRelative, spriteSetAnimationFrameHeightRelative, activeSpriteParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationRandomizedStartFrame, bool, activeSpriteParticle(), setAnimationRandomizedStartFrame, getAnimationRandomizedStartFrame, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCount, int, activeSpriteParticle(), setAnimationFrameCount, getAnimationFrameCount, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCountX, int, activeSpriteParticle(), setAnimationFrameCountX, getAnimationFrameCountX, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationEnable, bool, activeTrailParticle(), setAnimationEnable, getAnimationEnable, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationSpeed, float, activeTrailParticle(), setAnimationSpeed, getAnimationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameWidth, int, activeTrailParticle(), setAnimationFrameWidth, getAnimationFrameWidth, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameHeight, int, activeTrailParticle(), setAnimationFrameHeight, getAnimationFrameHeight, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameWidthRelative, trailSetAnimationFrameWidthRelative, activeTrailParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameHeightRelative, trailSetAnimationFrameHeightRelative, activeTrailParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCount, int, activeTrailParticle(), setAnimationFrameCount, getAnimationFrameCount, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCountX, int, activeTrailParticle(), setAnimationFrameCountX, getAnimationFrameCountX, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationEnable, bool, activeNsaParticle(), setAnimationEnable, getAnimationEnable, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationPlayOnce, bool, activeNsaParticle(), setAnimationPlayOnce, getAnimationPlayOnce, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationSpeed, float, activeNsaParticle(), setAnimationSpeed, getAnimationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameWidth, int, activeNsaParticle(), setAnimationFrameWidth, getAnimationFrameWidth, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameHeight, int, activeNsaParticle(), setAnimationFrameHeight, getAnimationFrameHeight, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameWidthRelative, nsaSetAnimationFrameWidthRelative, activeNsaParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAnimationFrameHeightRelative, nsaSetAnimationFrameHeightRelative, activeNsaParticle() != 0, float, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationRandomizedStartFrame, bool, activeNsaParticle(), setAnimationRandomizedStartFrame, getAnimationRandomizedStartFrame, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCount, int, activeNsaParticle(), setAnimationFrameCount, getAnimationFrameCount, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(animationFrameCountX, int, activeNsaParticle(), setAnimationFrameCountX, getAnimationFrameCountX, kParticleConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 19)
BF2_CONSOLE_PROPERTY(timeToLive, float, activeParticleBase(), setTimeToLive, getTimeToLive, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomTimeToLive, float, activeParticleBase(), setRandomTimeToLive, getRandomTimeToLive, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(LightAffectionFactor, float, activeParticleSpriteBase(), setLightAffectionFactor, getLightAffectionFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(color1, Vec3ColorFloatIntensity, activeParticleSpriteBase(), setColor1, getColor1, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(color2, Vec3ColorFloatIntensity, activeParticleSpriteBase(), setColor2, getColor2, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(colorBlendGraph, Vec4, activeParticleSpriteBase(), setColorBlendGraph, getColorBlendGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(transparencyGraph, Vec4, activeParticleSpriteBase(), setTransparencyGraph, getTransparencyGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(transparencyGraph, Vec4, activeParticleEmitter(), setTransparencyGraph, getTransparencyGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(fadeInFactor, float, activeTrailParticle(), setFadeInFactor, getFadeInFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(fadeOutFactor, float, activeTrailParticle(), setFadeOutFactor, getFadeOutFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(minTrailVelocity, float, activeTrailParticle(), setMinTrailVelocity, getMinTrailVelocity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomIntensity, float, activeParticleSpriteBase(), setRandomIntensity, getRandomIntensity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(selfShadowIntensity, float, activeSpriteParticle(), setSelfShadowIntensity, getSelfShadowIntensity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(selfShadowIntensity, float, activeNsaParticle(), setSelfShadowIntensity, getSelfShadowIntensity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(lightMapIntensityOffset, float, activeParticleSpriteBase(), setLightMapIntensityOffset, getLightMapIntensityOffset, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(alphaCull, float, activeParticleSpriteBase(), setAlphaCull, getAlphaCull, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(ParticleMaxSize, float, activeParticleSpriteBase(), setParticleMaxSize, getParticleMaxSize, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomSize, float, activeParticleSpriteBase(), setRandomSize, getRandomSize, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(sizeGraph, Vec4, activeParticleSpriteBase(), setSizeGraph, getSizeGraph, kParticleConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 1)
BF2_CONSOLE_PROPERTY(directionalScale, float, activeMeshParticle(), setDirectionalScale, getDirectionalScale, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(alignRotationToSpeed, bool, activeParticleBase(), setAlignRotationToSpeed, getAlignRotationToSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotationSpeed, Vec3, activeMeshParticle(), setRandomRotationSpeed, getRandomRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(rotationSpeed, Vec3, activeMeshParticle(), setRotationSpeed, getRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotationSpeed, Vec3, activeParticleEmitter(), setRandomRotationSpeed, getRandomRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(rotationSpeed, Vec3, activeParticleEmitter(), setRotationSpeed, getRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotationSpeed, float, activeSpriteParticle(), setRandomRotationSpeed, getRandomRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(rotationSpeed, float, activeSpriteParticle(), setRotationSpeed, getRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotation, Vec3, activeMeshParticle(), setRandomRotation, getRandomRotation, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotation, Vec3, activeParticleEmitter(), setRandomRotation, getRandomRotation, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotationSpeed, float, activeNsaParticle(), setRandomRotationSpeed, getRandomRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(rotationSpeed, float, activeNsaParticle(), setRotationSpeed, getRotationSpeed, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotation, float, activeSpriteParticle(), setRandomRotation, getRandomRotation, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(pivotOffset, Vec2, activeSpriteParticle(), setPivotOffset, getPivotOffset, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(randomRotation, float, activeNsaParticle(), setRandomRotation, getRandomRotation, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(pivotOffset, Vec2, activeNsaParticle(), setPivotOffset, getPivotOffset, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(rotationGraph, Vec4, activeParticleBase(), setRotationGraph, getRotationGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(gravity, float, activeParticleBase(), setGravity, getGravity, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(gravityGraph, Vec4, activeParticleBase(), setGravityGraph, getGravityGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(airResistance, float, activeParticleBase(), setAirResistance, getAirResistance, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(airResistanceGraph, Vec4, activeParticleBase(), setAirResistanceGraph, getAirResistanceGraph, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(windAffectionFactor, float, activeParticleBase(), setWindAffectionFactor, getWindAffectionFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(speedFromParticle, float, activeParticleEmitter(), setSpeedFromParticle, getSpeedFromParticle, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(collisionEnable, bool, activeParticleBase(), setCollisionEnable, getCollisionEnable, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(collisionSpeedAlongNormal, float, activeParticleBase(), setCollisionSpeedAlongNormal, getCollisionSpeedAlongNormal, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(collisionSpeedAlongPlane, float, activeParticleBase(), setCollisionSpeedAlongPlane, getCollisionSpeedAlongPlane, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(forceToWaterSurface, bool, activeParticleBase(), setForceToWaterSurface, getForceToWaterSurface, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(waterSurfaceOffset, float, activeParticleBase(), setWaterSurfaceOffset, getWaterSurfaceOffset, kParticleConsoleTag)
// BF2.exe 0x570A33/0x570B48: only the sprite-system template accepts these shared properties.
BF2_CONSOLE_PROPERTY(windAgingFactor, float, activeSpriteParticle(), setWindAgingFactor, getWindAgingFactor, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY(windSpeedAgeDistance, float, activeSpriteParticle(), setWindSpeedAgeDistance, getWindSpeedAgeDistance, kParticleConsoleTag)
BF2_CONSOLE_PROPERTY_FN(startDistance, float, activeAirDraftEffectBundle() != 0,
    activeAirDraftEffectBundle()->m_field2C8, setAirDraftStartDistance, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY_FN(maxDistance, float, activeAirDraftEffectBundle() != 0,
    activeAirDraftEffectBundle()->m_field2CC, setAirDraftMaxDistance, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY_FN(engineInfluence, float, activeAirDraftEffectBundle() != 0,
    activeAirDraftEffectBundle()->m_field2C4, setAirDraftEngineInfluence, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 1)
BF2_CONSOLE_FIELD(alignEffectTransformation, bool, activeAirDraft(), m_byte2D0, kObjTemplFxConsoleTag)
// Client 0x00571099 / dedicated 0x00512710 also copy before querying the receiver.
BF2_CONSOLE_PROPERTY_FN_VALUE(engineName, std::string, activeAirDraft() != 0, activeAirDraft()->m_string2C0,
    ([](const std::string& value) { activeAirDraft()->m_string2C0 = value; }), kObjTemplFxConsoleTag)
// ELF ConsoleClass443, executor 0x08719180: GroundEffectBundleTemplate float +0x164.
// BF2.exe 0x00571259 / dedicated PE 0x005129A0: the same field at +0x210.
BF2_CONSOLE_FIELD(maxTriggerDistance, float, activeGroundEffectBundle(),
                  m_maxTriggerDistance, kObjTemplFxConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 25)
BF2_CONSOLE_FIELD(timeToLive, RandomDistribution, activeEffectBundle(), m_dist2E0, kEffectConsoleTag)
BF2_CONSOLE_FIELD(randomAgeFactor, RandomDistribution, activeEffectBundle(), m_dist2F4, kEffectConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(addWorkOnMaterial, addWorkOnMaterial, activeEffectBundle() != 0, int, kEffectConsoleTag)
BF2_CONSOLE_FIELD(startOnEffects, int, activeEffectBundle(), m_field330, kEffectConsoleTag)
BF2_CONSOLE_FIELD(stopOnEffects, int, activeEffectBundle(), m_field334, kEffectConsoleTag)
BF2_CONSOLE_FIELD(startAtCreation, bool, activeEffectBundle(), m_byte314, kEffectConsoleTag)
BF2_CONSOLE_FIELD(speedFromPhysics, bool, activeEffectBundle(), m_byte338, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("ObjectTemplate", 2, 25)
// ELF ConsoleClass483, executor 0x0871BCA0: virtual setter/getter at +0x114/+0x118.
BF2_CONSOLE_PROPERTY(emitDirectionZFromSpeedDof, bool, activeWheelEffect(),
    setEmitDirectionZFromSpeedDof, getEmitDirectionZFromSpeedDof, kObjTemplFxConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 26)
BF2_CONSOLE_PROPERTY(alphaIntensityRange, Vec2, activeEffectProperties(), setAlphaIntensityRange, getAlphaIntensityRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityUsed, bool, activeEffectProperties(), setAlphaIntensityUsed, getAlphaIntensityUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromSpeed, Vec2, activeEffectProperties(), setAlphaIntensityFromSpeed, getAlphaIntensityFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromSpeedInDof, Vec2, activeEffectProperties(), setAlphaIntensityFromSpeedInDof, getAlphaIntensityFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromRotationalSpeed, Vec2, activeEffectProperties(), setAlphaIntensityFromRotationalSpeed, getAlphaIntensityFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromAcceleration, Vec2, activeEffectProperties(), setAlphaIntensityFromAcceleration, getAlphaIntensityFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromAltitude, Vec2, activeEffectProperties(), setAlphaIntensityFromAltitude, getAlphaIntensityFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(alphaIntensityFromEngine, Vec2, activeEffectProperties(), setAlphaIntensityFromEngine, getAlphaIntensityFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 27)
BF2_CONSOLE_PROPERTY(emitScaleFactorRange, Vec2, activeEffectProperties(), setEmitScaleFactorRange, getEmitScaleFactorRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorUsed, bool, activeEffectProperties(), setEmitScaleFactorUsed, getEmitScaleFactorUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromSpeed, Vec2, activeEffectProperties(), setEmitScaleFactorFromSpeed, getEmitScaleFactorFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromSpeedInDof, Vec2, activeEffectProperties(), setEmitScaleFactorFromSpeedInDof, getEmitScaleFactorFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromRotationalSpeed, Vec2, activeEffectProperties(), setEmitScaleFactorFromRotationalSpeed, getEmitScaleFactorFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromAcceleration, Vec2, activeEffectProperties(), setEmitScaleFactorFromAcceleration, getEmitScaleFactorFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromAltitude, Vec2, activeEffectProperties(), setEmitScaleFactorFromAltitude, getEmitScaleFactorFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitScaleFactorFromEngine, Vec2, activeEffectProperties(), setEmitScaleFactorFromEngine, getEmitScaleFactorFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 28)
BF2_CONSOLE_PROPERTY(emitSpeedScaleRange, Vec2, activeEffectProperties(), setEmitSpeedScaleRange, getEmitSpeedScaleRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleUsed, bool, activeEffectProperties(), setEmitSpeedScaleUsed, getEmitSpeedScaleUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromSpeed, Vec2, activeEffectProperties(), setEmitSpeedScaleFromSpeed, getEmitSpeedScaleFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromSpeedInDof, Vec2, activeEffectProperties(), setEmitSpeedScaleFromSpeedInDof, getEmitSpeedScaleFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromRotationalSpeed, Vec2, activeEffectProperties(), setEmitSpeedScaleFromRotationalSpeed, getEmitSpeedScaleFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromAcceleration, Vec2, activeEffectProperties(), setEmitSpeedScaleFromAcceleration, getEmitSpeedScaleFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromAltitude, Vec2, activeEffectProperties(), setEmitSpeedScaleFromAltitude, getEmitSpeedScaleFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(emitSpeedScaleFromEngine, Vec2, activeEffectProperties(), setEmitSpeedScaleFromEngine, getEmitSpeedScaleFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 29)
BF2_CONSOLE_PROPERTY(startAgeRange, Vec2, activeEffectProperties(), setStartAgeRange, getStartAgeRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeUsed, bool, activeEffectProperties(), setStartAgeUsed, getStartAgeUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromSpeed, Vec2, activeEffectProperties(), setStartAgeFromSpeed, getStartAgeFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromSpeedInDof, Vec2, activeEffectProperties(), setStartAgeFromSpeedInDof, getStartAgeFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromRotationalSpeed, Vec2, activeEffectProperties(), setStartAgeFromRotationalSpeed, getStartAgeFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromAcceleration, Vec2, activeEffectProperties(), setStartAgeFromAcceleration, getStartAgeFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromAltitude, Vec2, activeEffectProperties(), setStartAgeFromAltitude, getStartAgeFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(startAgeFromEngine, Vec2, activeEffectProperties(), setStartAgeFromEngine, getStartAgeFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 30)
BF2_CONSOLE_PROPERTY(soundIntensityRange, Vec2, activeEffectProperties(), setSoundIntensityRange, getSoundIntensityRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityUsed, bool, activeEffectProperties(), setSoundIntensityUsed, getSoundIntensityUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromSpeed, Vec2, activeEffectProperties(), setSoundIntensityFromSpeed, getSoundIntensityFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromSpeedInDof, Vec2, activeEffectProperties(), setSoundIntensityFromSpeedInDof, getSoundIntensityFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromRotationalSpeed, Vec2, activeEffectProperties(), setSoundIntensityFromRotationalSpeed, getSoundIntensityFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromAcceleration, Vec2, activeEffectProperties(), setSoundIntensityFromAcceleration, getSoundIntensityFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromAltitude, Vec2, activeEffectProperties(), setSoundIntensityFromAltitude, getSoundIntensityFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(soundIntensityFromEngine, Vec2, activeEffectProperties(), setSoundIntensityFromEngine, getSoundIntensityFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 31)
BF2_CONSOLE_PROPERTY(AgeScaleFactorRange, Vec2, activeEffectProperties(), setAgeScaleFactorRange, getAgeScaleFactorRange, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorUsed, bool, activeEffectProperties(), setAgeScaleFactorUsed, getAgeScaleFactorUsed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromSpeed, Vec2, activeEffectProperties(), setAgeScaleFactorFromSpeed, getAgeScaleFactorFromSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromSpeedInDof, Vec2, activeEffectProperties(), setAgeScaleFactorFromSpeedInDof, getAgeScaleFactorFromSpeedInDof, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromRotationalSpeed, Vec2, activeEffectProperties(), setAgeScaleFactorFromRotationalSpeed, getAgeScaleFactorFromRotationalSpeed, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromAcceleration, Vec2, activeEffectProperties(), setAgeScaleFactorFromAcceleration, getAgeScaleFactorFromAcceleration, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromAltitude, Vec2, activeEffectProperties(), setAgeScaleFactorFromAltitude, getAgeScaleFactorFromAltitude, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY(AgeScaleFactorFromEngine, Vec2, activeEffectProperties(), setAgeScaleFactorFromEngine, getAgeScaleFactorFromEngine, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("objectTemplate", 2, 32)
BF2_CONSOLE_PROPERTY(emitFrequencyScaleFactorLowerBound, float, activeEffectBundle(),
    setEmitFrequencyScaleFactorLowerBound, getEmitFrequencyScaleFactorLowerBound, kEffectConsoleTag)
BF2_CONSOLE_FIELD(startLodPercentageOfLodDistance, float, activeEffectBundle(), m_field310, kEffectConsoleTag)
BF2_CONSOLE_FIELD(minDistanceUnderWaterSurface, float, activeEffectBundle(), m_field2D8, kEffectConsoleTag)
BF2_CONSOLE_FIELD(maxDistanceUnderWaterSurface, float, activeEffectBundle(), m_field2DC, kEffectConsoleTag)
BF2_CONSOLE_FIELD(lodDistance, float, activeEffectBundle(), m_field308, kEffectConsoleTag)
BF2_CONSOLE_FIELD(hasAltEffect, bool, activeEffectBundle(), m_byte339, kEffectConsoleTag)
BF2_CONSOLE_FIELD(isUnderwaterEffect, bool, activeEffectBundle(), m_byte33A, kEffectConsoleTag)
BF2_CONSOLE_PROPERTY_FN(effectChangeWaterHeight, float, activeEffectBundle() != 0,
    getEffectWaterHeight(), setEffectWaterHeight, kEffectConsoleTag)
BF2_CONSOLE_OBJECT("Particles", 2, 0)
BF2_EFFECT_ENABLE_BINDING()
BF2_OLD_PARTICLES_ENABLE_BINDING()
namespace {
// [CHOSEN, not recovered] Retail fix: Particle template reads refuse absent descriptors.
// All this TU's binding objects exist before policies are attached. Other modules keep their policy.
struct ParticleConsoleReadPolicies {
    ParticleConsoleReadPolicies()
    {
        for (const ConsoleObject* binding : consoleBindingList(kObjTemplFxConsoleTag))
            registerConsoleReadAvailability(binding, particleConsoleReadAvailable);
    }
};
ParticleConsoleReadPolicies particleConsoleReadPolicies;
}
} } } // namespace dice::hfe::world

BF2_CONSOLE_OBJECT("Particles", 2, 0)
#undef BF2_EFFECT_ENABLE_BINDING
#undef BF2_OLD_PARTICLES_ENABLE_BINDING
