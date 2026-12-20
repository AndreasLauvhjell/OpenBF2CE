// Wing and floating-bundle template behavior.

#include "RotationalBundleLeaves.h"
#include "../../Platform/X87Compat.h"
#include "../../IO/Stream/IStream.h"
#include <sstream>
#include <cmath>
#include "../../Platform/X87Compat.h"

#include "../../Core/Ids.h"
#include "../../Physics/PhysicsFloatingBundle.h"   // FloatingBundleTemplate::setPhysicsNodeComponent
#include "../../Physics/PhysicsWing.h"             // WingTemplate::setPhysicsNodeComponent
#include "Game/Wing.h"                           // WingTemplate::createObject product
#include "../../Physics/PhysicsNodeManager.h"     // physicsNodeManager->addPhysicsNode
#include "Game/FloatingBundle.h"                 // FloatingBundleTemplate::createObject product

namespace dice {
namespace hfe {
namespace world {
#if !DEDICATED
// BF2.exe 0x0057E02B; [INFERRED] getter name and source placement.
Vec3 WingTemplate::getPositionOffset() const
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand z = bf2x87::wideQuiet(m_positionOffset.z);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(m_positionOffset.y);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand x = bf2x87::wideQuiet(m_positionOffset.x);
    Vec3 result;
    result.x = bf2x87::store(x); result.y = bf2x87::store(y); result.z = bf2x87::store(z);
    return result;
}

// BF2.exe 0x0057E00E; three argument words, not a reference. [INFERRED] setter name.
void WingTemplate::setPositionOffset(Vec3 value)
{
    m_positionOffset = value;
}
#endif

extern PhysicsNodeManager* physicsNodeManager;   // ds:0x8B27844 - Core/Globals.cpp

// WingTemplate

// the base, the three vptr stores, then nine own fields. No updateFlags.
WingTemplate::WingTemplate()
{
    m_wingLift = 1.0f;
    m_flapLift = 0.1f;
    m_pitchOffset = 0.0f;
    m_positionOffset.x = 0.0f; m_positionOffset.y = 0.0f; m_positionOffset.z = 0.0f;
    m_liftRegulated = 0;
    m_regulateToLift = 4.91f;
    m_wingToRegulatorRatio = 1.0f;
    m_startDelay = 0.0f;
}

WingTemplate::~WingTemplate() {}

// enabling regulation is a SET side effect, even for zero.
// BF2.exe 0x00652E10
void WingTemplate::setRegulateToLift(float value)
{
    m_liftRegulated = true;
    m_regulateToLift = value;
}

// unlike setRegulateToLift, this does not enable regulation.
// BF2.exe 0x00652E30
void WingTemplate::setWingToRegulatorRatio(float value)
{
    m_wingToRegulatorRatio = value;
}

unsigned int WingTemplate::getClassID() const { return CID_WingTemplate; }

void* WingTemplate::queryImplementation(unsigned int classId)
{
    if (classId == CID_WingTemplate)
        return this;
    return RotationalBundleTemplate::queryImplementation(classId);
}

// Creates Wing; physics setup attaches and registers its node without changing sleep state.
IObject* WingTemplate::createObject() const { return new Wing(this); }

void WingTemplate::setPhysicsNodeComponent(IObject* object) const
{
    PhysicsWing* node = new PhysicsWing(this, object);
    node->setObject(object);                                                    // +0x28
    object->setComponent(IID_IPhysicsNode, node);                               // slot 22
    node->release();                                                            // +0x08
    physicsNodeManager->addPhysicsNode(node);                                   // +0x1C
}

// FloatingBundleTemplate

// the base, the three vptr stores, then six own fields. No updateFlags.
FloatingBundleTemplate::FloatingBundleTemplate()
{
    m_waterHeight = 0.0f;
    m_hullHeight = 1.0f;
    m_floatMaxLift = 10.0f;
    m_floatMinLift = 10.0f;
    m_dragModifier = 400.0f;
    m_sinkingSpeedMod = 1.0f;
}

FloatingBundleTemplate::~FloatingBundleTemplate() {}

unsigned int FloatingBundleTemplate::getClassID() const { return CID_FloatingBundleTemplate; }

void* FloatingBundleTemplate::queryImplementation(unsigned int classId)
{
    if (classId == CID_FloatingBundleTemplate)
        return this;
    return RotationalBundleTemplate::queryImplementation(classId);
}

// Creates FloatingBundle; physics setup attaches and registers its node without changing sleep state.
IObject* FloatingBundleTemplate::createObject() const { return new FloatingBundle(this); }

void FloatingBundleTemplate::setPhysicsNodeComponent(IObject* object) const
{
    PhysicsFloatingBundle* node = new PhysicsFloatingBundle(this, object);
    node->setObject(object);                                                    // +0x28
    object->setComponent(IID_IPhysicsNode, node);                               // slot 22
    node->release();                                                            // +0x08
    physicsNodeManager->addPhysicsNode(node);                                   // +0x1C
}

// ELF 82A6A90 / dedicated PE 60AB60: epsilon comparisons; ELF emits unordered differences.
bool FloatingBundleTemplate::makeScript(io::IStream* stream)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082A6A90..0x082A70E9. JB emits unordered differences; only waterHeight's test spills.
    using namespace bf2x87;
    std::ostringstream out;
    if (!RotationalBundleTemplate::makeScript(stream)) return false;
    if (!lessEqual(bf2x87::abs(wide(store(sub(wide(m_waterHeight),wide(0))))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setWaterHeight " << m_waterHeight << std::endl;
    if (!lessEqual(bf2x87::abs(sub(wide(m_hullHeight),wide(1))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setHullHeight " << m_hullHeight << std::endl;
    if (!lessEqual(bf2x87::abs(sub(wide(m_floatMaxLift),wide(10))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setFloatMaxLift " << m_floatMaxLift << std::endl;
    if (!lessEqual(bf2x87::abs(sub(wide(m_floatMinLift),wide(10))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setFloatMinLift " << m_floatMinLift << std::endl;
    if (!lessEqual(bf2x87::abs(sub(wide(m_dragModifier),wide(400))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setDragModifier " << m_dragModifier << std::endl;
    if (!lessEqual(bf2x87::abs(sub(wide(m_sinkingSpeedMod),wide(1))),wide(FLT_EPSILON)))
        out << "ObjectTemplate.setSinkingSpeedMod " << m_sinkingSpeedMod << std::endl;
    const std::string text=out.str();
    return stream->write(text.c_str(),static_cast<unsigned int>(text.size()))==text.size();
#else
    std::ostringstream out;
    if (!RotationalBundleTemplate::makeScript(stream)) return false;
    if (std::fabs(m_waterHeight - 0.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setWaterHeight " << m_waterHeight << std::endl;
    if (std::fabs(m_hullHeight - 1.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setHullHeight " << m_hullHeight << std::endl;
    if (std::fabs(m_floatMaxLift - 10.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setFloatMaxLift " << m_floatMaxLift << std::endl;
    if (std::fabs(m_floatMinLift - 10.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setFloatMinLift " << m_floatMinLift << std::endl;
    if (std::fabs(m_dragModifier - 400.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setDragModifier " << m_dragModifier << std::endl;
    if (std::fabs(m_sinkingSpeedMod - 1.0f) > 1.1920929e-7f)
        out << "ObjectTemplate.setSinkingSpeedMod " << m_sinkingSpeedMod << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
#endif
}

// ELF 82AF820 / dedicated PE 60B310: positionOffset is unconditional.
bool WingTemplate::makeScript(io::IStream* stream)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    if (!RotationalBundleTemplate::makeScript(stream)) return false;
    std::ostringstream out;
    // ELF 082AFA6B..082AFB22: only wingLift's difference spills; JB emits unordered differences.
    const auto differs=[](Real difference) { return !lessEqual(bf2x87::abs(difference),wide(FLT_EPSILON)); };
    if (m_pitchOffset!=0) out << "ObjectTemplate.setPitchOffset " << m_pitchOffset << std::endl;
    out << "ObjectTemplate.setPositionOffset " << m_positionOffset.x << '/' << m_positionOffset.y << '/' << m_positionOffset.z << std::endl;
    if (differs(wide(store(sub(wide(m_wingLift),wide(1)))))) out << "ObjectTemplate.setWingLift " << m_wingLift << std::endl;
    if (differs(sub(wide(m_flapLift),wide(0.1f)))) out << "ObjectTemplate.setFlapLift " << m_flapLift << std::endl;
    if (m_liftRegulated) out << "ObjectTemplate.setLiftRegulated " << (m_liftRegulated!=0) << std::endl;
    if (differs(sub(wide(m_regulateToLift),wide(4.91f)))) out << "ObjectTemplate.setRegulateToLift " << m_regulateToLift << std::endl;
    if (differs(sub(wide(m_wingToRegulatorRatio),wide(1)))) out << "ObjectTemplate.setWingToRegulatorRatio " << m_wingToRegulatorRatio << std::endl;
    if (m_startDelay!=0) out << "ObjectTemplate.startDelay " << m_startDelay << std::endl;
    const std::string text=out.str();
    return stream->write(text.c_str(),static_cast<unsigned int>(text.size()))==text.size();
#else
    if (!RotationalBundleTemplate::makeScript(stream)) return false;
    std::ostringstream out;
    if (m_pitchOffset != 0.0f) out << "ObjectTemplate.setPitchOffset " << m_pitchOffset << std::endl;
    out << "ObjectTemplate.setPositionOffset " << m_positionOffset.x << '/' << m_positionOffset.y << '/' << m_positionOffset.z << std::endl;
    if (std::fabs(m_wingLift - 1.0f) > 1.1920929e-7f) out << "ObjectTemplate.setWingLift " << m_wingLift << std::endl;
    if (std::fabs(m_flapLift - 0.1f) > 1.1920929e-7f) out << "ObjectTemplate.setFlapLift " << m_flapLift << std::endl;
    if (m_liftRegulated) out << "ObjectTemplate.setLiftRegulated " << (m_liftRegulated != 0) << std::endl;
    if (std::fabs(m_regulateToLift - 4.91f) > 1.1920929e-7f) out << "ObjectTemplate.setRegulateToLift " << m_regulateToLift << std::endl;
    if (std::fabs(m_wingToRegulatorRatio - 1.0f) > 1.1920929e-7f) out << "ObjectTemplate.setWingToRegulatorRatio " << m_wingToRegulatorRatio << std::endl;
    if (m_startDelay != 0.0f) out << "ObjectTemplate.startDelay " << m_startDelay << std::endl;
    const std::string text = out.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.size())) == text.size();
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
