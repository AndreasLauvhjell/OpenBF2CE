// Kit-template defaults, creation, and serialization.
#include "KitTemplate.h"
#include "../ActiveObjectArithmetic.h"
#include "Kit.h"
#include <cstdlib>                                  // std::abort - setAbilityRestoreRate's shipped guard
#include <utility>                                  // std::make_pair - addKitVehicleMod
#include "../../../Core/Ids.h"
#include "../IObject.h"                             // getTemplate
#include "../IObjectTemplate.h"                     // getNetworkableInfo
#include "../../../Core/ContentError.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Sound/ISoundObjectTemplate.h"
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

namespace dice {
namespace hfe {
namespace world {

// ELF 0x081863D0: tail-calls the inherited BundleTemplate implementation.
void KitTemplate::addTemplate(const std::string& name)
{
    BundleTemplate::addTemplate(name);
}

#if DEDICATED && !defined(_WIN32)
// ELF 0x08185BE0: serialization terminates immediately through abort.
bool KitTemplate::makeScript(io::IStream*) { std::abort(); }
#endif

// Initializes kit defaults, including an unassigned creation index and disabled ability meter.
// The unidentified word before vehicle mods remains uninitialized.
KitTemplate::KitTemplate()
    : m_defaultGeomIndex(0)                     // 408
    , m_timeToLiveAfterDeath(30.0f)
    , m_kitType(13)                             // 416
    , m_kitTeam(0)                              // 420
    , m_creationIndex(-1)                       // 424  NOT 0
    , m_defaultWeaponIndex(3)                   // 428
    , m_dropGeom(1)                             // 432
    , m_dropHeadwear()                          // 436  the shared empty std::string
    , m_sprintStaminaDissipationFactor(1.0f)
    , m_kitVehicleMods()                        // 444..455  empty
    , m_abilityRestoreRate(-1.0f)               // 456  a disabled sentinel
    , m_abilityUpdate(0.0f)                     // 460
    , m_abilityInVehicleMaterial(0)             // 464
    , m_abilityInVehicleStrength(0)             // 468
    , m_abilityInVehicleRadius(0)               // 472
    // 476 (+0x1DC) - NOT BY THE ELF ctor. See the header.
    , _list1E0()                                // 480  empty integer list
    , m_unlockItems()                          // native scratch vector, ELF484/clientPE2B8
{
}

// . Vtable +0x10.
unsigned int KitTemplate::getClassID() const
{
    return CID_KitTemplate;
}

// Recognizes KitTemplate and ItemTemplate class ids, then delegates ancestor lookup to BundleTemplate.
void* KitTemplate::queryImplementation(unsigned int cid)
{
    if (cid == CID_KitTemplate || cid == CID_ItemTemplate)
        return this;
    return BundleTemplate::queryImplementation(cid);
}

// non-virtual; Kit::getType tail-jumps into it.
int KitTemplate::getKitType() const { return m_kitType; }

// Creates a Kit with its kit-specific replication behavior.
IObject* KitTemplate::createObject() const
{
    return new Kit(this);
}

// Client PE 0x594A10, server PE 0x55CA70, ELF 0x8185CE0.
// Kits do not cache child lookups or apply SimpleObjectTemplate's relative-position offset.
void KitTemplate::addBundleChilds(IObject* object) const
{
    char childId = 0;
    for (std::vector<TemplateInfo*>::const_iterator it = m_templateInfos.begin();
         it != m_templateInfos.end(); ++it, ++childId)
    {
        TemplateInfo* info = *it;
        IObjectTemplate* objectTemplate = objectTemplateManager->getTemplate(info->m_templateName);
        if (!objectTemplate)
        {
            // PE client 0x594A10 / server 0x55CA70: Debug(DEBUGTYPE_6, ..., 691)
            // << getName() << " addBundleChilds() template not found:" << info->m_templateName.
            // [CHOSEN, not recovered] Retail fix "Content errors are logged without ending the game".
            reportContentError("Game/Objects/Game/kit.cpp", 691,
                getName() + " addBundleChilds() template not found:" + info->m_templateName,
                info->m_templateName);
            continue;
        }

        ISoundObjectTemplate* soundTemplate = static_cast<ISoundObjectTemplate*>(
            objectTemplate->queryInterface(0x00985FD2u));
        if (soundTemplate)
            soundTemplate->setRelativeTransformation(&info->m_transformation);

        objectTemplate->getClassID();
        IObject* child = objectTemplate->createObject();
        if (!child)
            continue;

        child->setChildId(childId);
        object->addChild(child);
        child->setRelativeTransformation(info->m_transformation);
        child->init();
    }
}

// Reads the kit creation index and selected unlock level for CreateKitEvent.
// The unlock level remains -1 until first pickup initializes it.
unsigned int kitCreationIndex(IObject* kit)
{
    return static_cast<Kit*>(kit)->getCreationIndex();
}

int kitChosenUnlockLevel(IObject* kit)
{
    return static_cast<Kit*>(kit)->m_chosenUnlockLevel;
}

// Stores the ability restore rate and its 30 Hz per-tick increment.
// Rates of 0.2 or greater abort; use this setter so the derived increment stays synchronized.
void KitTemplate::setAbilityRestoreRate(float rate)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 081863A5/081863A7: unordered takes the abort branch too.
    if (active_object_arithmetic::kitRateMustAbort(rate))
#else
    if (rate >= 0.2f)
#endif
        std::abort();

    m_abilityRestoreRate = rate;
    m_abilityUpdate = rate / tickrate::ticksPerSecondF();
}

// addKitVehicleMod - ELF 0x8185BF0. The console's two-argument method; retail takes the name BY
// value (it copies once more into the element) and appends the pair. The element type here is the
// tree's std::pair<std::string, VehicleMod> reading of the retail KitVehicleMod struct - a string
// plus the int at +4, which is what IPlayerControlObject::addVehicleMod is handed.
void KitTemplate::addKitVehicleMod(std::string name, int mod)
{
    m_kitVehicleMods.push_back(std::make_pair(name, static_cast<VehicleMod>(mod)));
}

} // namespace world
} // namespace hfe
} // namespace dice
