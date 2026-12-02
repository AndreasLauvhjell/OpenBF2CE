// [CHOSEN, not recovered] `openbf2.effects.redblood 0/1`: a client-only option that tints the
// bullet-hits-soldier impact puffs red. This is an OpenBF2 extension, not recovered Battlefield 2
// 1.50 behaviour; no retail image defines it. The option is on by default.
//
// What it changes: the colours of the sprite particle templates that the vanilla material table
// assigns to bullet and knife hits on soldier materials (Human_bodyarmour, Human_body,
// Human_head, Human_limbs), plus one effect choice: the vanilla Knife/Human_bodyarmour cell uses
// e_bhit_s_cloth, which is shared with cloth and helmet hits and so cannot be tinted, and while
// the option is on that cell plays e_bhit_s_sold_bodyarmor instead. Damage, every other cell,
// textures and every other effect are untouched, and nothing is sent to the server, so the option
// works on retail servers. The textures stay untouched because the smoke atlases they use are
// shared by hundreds of emitters.
//
// How it works:
//   - Setting 1 looks up each template by name and replaces color1/color2 with its role's tint,
//     first saving the colours the loaded content gave it. Setting 0 restores those saved
//     colours, so a mod keeps its own values. A template that does not exist, or is not a sprite
//     particle family template, is skipped.
//   - The renderer reads the template colours for every draw batch, so live particles change too.
//   - The knife cell is found by material name, so a mod with other material ids still matches;
//     its original effect is saved on 1 and put back on 0.
//   - GameLogic::unload deletes every object template and material cell and posts ECCore 13; the
//     saved originals are dropped then. The next level load creates them again, and the tint is
//     re-applied when the client posts ECCore 3 at the end of GameClient::load (the server's level
//     load posts the same event).
//   - The openbf2.effects.redblood.* settings below (colours, extra templates, knife cell) are meant
//     for the shared blood settings file (mods/<mod>/settings/openbf2-blood.con, run by
//     BloodSettingsFile after each level load) and the console. Each setter takes effect at once
//     while the option is on, so its order against ECCore 3 does not matter, and it never replaces
//     a saved original colour. The on/off switch itself belongs to the console, not to the file.
//     Defaults are the built-in values, so a missing file or line changes nothing.
//   - Each toggle and each level-load apply writes one line to the console naming the templates it
//     changed. Setting changes are silent.

#include "../../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../../Core/EventManager.h"
#include "../../../Core/Ids.h"
#include "../../../Core/StringUtil.h"
#include "../../../IO/Console/Console.h"
#include "../../../Physics/MMCell.h"
#include "../../../Physics/Material.h"
#include "../../../Physics/MaterialManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../IEventListener.h"
#include "ParticleSystemTemplates.h"

#include <cstddef>
#include <cstdio>
#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace world {

extern IBase* materialManager;   // Core/Globals.cpp, a MaterialManager

namespace {

// Same list as the other particle template bindings in this folder; ModuleWorldObjTemplFx
// registers it in both images.
const char* const kRedBloodConsoleTag = "world.objTemplFx";

// Which tint a template gets.
enum BloodRole
{
    BloodRoleBody = 0,   // body, limb and vest hits
    BloodRoleHead = 1,   // head hits
};

// A tint as color1 (at birth) and color2 (at end of life); each template's own colorBlendGraph
// blends between them. The shader multiplies these with the grey smoke texture and the scene
// lighting, so the result on screen is darker than the numbers. Components are kept in 0..1.
struct BloodTint
{
    Vec3 start;
    Vec3 end;
};

Vec3 makeColour(float r, float g, float b)
{
    Vec3 colour;
    colour.x = r;
    colour.y = g;
    colour.z = b;
    return colour;
}

// Body, limb and vest hits: a red mist, between dark red and pink, that deepens as it fades.
// Head hits: a lighter, pinker mist. openbf2.effects.redblood.body|headColorStart|End.
BloodTint g_tints[2] =
{
    { makeColour(0.70f, 0.10f, 0.12f), makeColour(0.45f, 0.04f, 0.06f) },
    { makeColour(0.90f, 0.35f, 0.45f), makeColour(0.65f, 0.15f, 0.25f) },
};

// The sprite emitters of e_bhit_s_sold_bodyarmor, e_bhit_s_sold_limb and e_bhit_s_sold_head with
// their roles. Vanilla uses them only for soldier hit cells. A mod adds its own templates with
// openbf2.effects.redblood.extraBodyTemplates / extraHeadTemplates; those add to this list.
struct SoldierHitTemplate
{
    const char* name;
    BloodRole   role;
};
const SoldierHitTemplate kSoldierHitTemplates[] =
{
    { "em_bhit_s_sold_bodyarmor_dusbase", BloodRoleBody },
    { "em_bhit_s_sold_limb_dustbase",     BloodRoleBody },
    { "em_bhit_s_sold_limb_dustpuff",     BloodRoleBody },
    { "em_bhit_s_sold_head_dustbase",     BloodRoleHead },
};
const std::size_t kSoldierHitTemplateCount =
    sizeof(kSoldierHitTemplates) / sizeof(kSoldierHitTemplates[0]);

// Extra template names, comma or space separated; "none" or empty for no extras.
std::string g_extraBodyTemplates;
std::string g_extraHeadTemplates;

// The knife-to-vest cell: attacker and target material names as materialManagerDefine.con spells
// them (vanilla ids 48 and 23), the effect slot it plays, and the soldier effect it gets instead.
// openbf2.effects.redblood.knifeVest 0 leaves the cell alone.
bool        g_knifeVestEnabled = true;
std::string g_knifeAttackerMaterial("Knife");
std::string g_knifeTargetMaterial("Human_bodyarmour");
int         g_knifeEffectSlot = 0;
std::string g_knifeReplacementEffect("e_bhit_s_sold_bodyarmor");

// The colours a template had before its first tint, and which template object they belong to
// (templates are recreated per level).
struct SavedColours
{
    const IObjectTemplate* owner;
    Vec3 color1;
    Vec3 color2;
};

// [CHOSEN, not recovered] On by default; openbf2.effects.redblood 0 turns it off.
bool g_redBloodEnabled = true;

// Content colours by template name, captured before the first tint of the current level.
std::map<std::string, SavedColours>& savedColours()
{
    static std::map<std::string, SavedColours> saved;
    return saved;
}

// The knife-to-vest cell this level swapped, and its own effect before the swap.
IMMCell*         g_knifeCell = 0;
IObjectTemplate* g_knifeCellOriginalEffect = 0;

float clampUnit(float value)
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

Vec3 clampColour(const Vec3& value)
{
    return makeColour(clampUnit(value.x), clampUnit(value.y), clampUnit(value.z));
}

// Adds every name in a comma or space separated list to the name-to-role map. "none" adds nothing.
void addTemplateNames(std::map<std::string, BloodRole>& out, const std::string& list, BloodRole role)
{
    std::string name;
    for (std::size_t i = 0; i <= list.size(); ++i)
    {
        const char c = i < list.size() ? list[i] : ',';
        if (c == ',' || c == ' ' || c == '\t' || c == ';')
        {
            if (!name.empty() && compareIgnoreCase(name, std::string("none")) != 0)
                out[name] = role;
            name.clear();
        }
        else
        {
            name += c;
        }
    }
}

// The templates to tint: the built-in four, then the extra lists (an extra name that is also
// built in takes the extra list's role).
std::map<std::string, BloodRole> activeTemplates()
{
    std::map<std::string, BloodRole> out;
    for (std::size_t i = 0; i < kSoldierHitTemplateCount; ++i)
        out[kSoldierHitTemplates[i].name] = kSoldierHitTemplates[i].role;
    addTemplateNames(out, g_extraBodyTemplates, BloodRoleBody);
    addTemplateNames(out, g_extraHeadTemplates, BloodRoleHead);
    return out;
}

// Finds a material id by name, case-insensitively like MaterialManager::getMaterialByName.
bool findMaterialId(MaterialManager* materials, const std::string& name, unsigned int& id)
{
    const std::map<unsigned int, Material*>& all = materials->getMaterialMap();
    for (std::map<unsigned int, Material*>::const_iterator it = all.begin(); it != all.end(); ++it)
    {
        if (it->second && compareIgnoreCase(it->second->getName(), name) == 0)
        {
            id = it->first;
            return true;
        }
    }
    return false;
}

// Looks up the knife-to-vest cell for the current settings, or null.
IMMCell* findKnifeCell(std::string& status)
{
    if (!materialManager)
    {
        status = "knife cell: no material manager";
        return 0;
    }
    MaterialManager* materials = static_cast<MaterialManager*>(materialManager);
    unsigned int attacker = 0;
    unsigned int target = 0;
    if (!findMaterialId(materials, g_knifeAttackerMaterial, attacker)
        || !findMaterialId(materials, g_knifeTargetMaterial, target))
    {
        status = "knife cell: material not found";
        return 0;
    }
    IMMCell* cell = materials->getCell(attacker, target);
    if (!cell)
        status = "knife cell: not found";
    return cell;
}

// Puts the swapped cell's own effect back, if this level swapped one.
bool restoreKnifeCell()
{
    if (!g_knifeCell)
        return false;
    g_knifeCell->setEffectTemplate(g_knifeEffectSlot, g_knifeCellOriginalEffect);
    g_knifeCell = 0;
    g_knifeCellOriginalEffect = 0;
    return true;
}

// Swaps or restores the knife-to-vest cell's effect. Returns a short status for the report.
std::string applyKnifeCell()
{
    if (!g_redBloodEnabled || !g_knifeVestEnabled)
        return restoreKnifeCell() ? "knife cell: restored" : "knife cell: unchanged";

    std::string status;
    IMMCell* cell = findKnifeCell(status);
    if (!cell)
        return status;
    IObjectTemplate* red = objectTemplateManager
        ? objectTemplateManager->getTemplate(g_knifeReplacementEffect) : 0;
    if (!red)
        return "knife cell: " + g_knifeReplacementEffect + " not found";
    if (g_knifeCell != cell)
    {
        restoreKnifeCell();
        g_knifeCell = cell;
        g_knifeCellOriginalEffect = cell->getEffectTemplate(g_knifeEffectSlot, false);
    }
    cell->setEffectTemplate(g_knifeEffectSlot, red);
    return "knife cell: " + g_knifeReplacementEffect;
}

// Returns the named template when it belongs to a sprite particle family that has colours and a
// renderer descriptor, otherwise null.
SpriteParticleSystemTemplateBase* findColourTemplate(const std::string& name)
{
    if (!objectTemplateManager)
        return 0;
    IObjectTemplate* found = objectTemplateManager->getTemplate(name);
    if (!found)
        return 0;

    SpriteParticleSystemTemplateBase* particle = 0;
    switch (found->getClassID())
    {
    case CID_SpriteParticleSystemTemplate:
        particle = static_cast<SpriteParticleSystemTemplate*>(found);
        break;
    case CID_MeshParticleSystemTemplate:
        particle = static_cast<MeshParticleSystemTemplate*>(found);
        break;
    case CID_NonScreenAlignedParticleSystemTemplate:
        particle = static_cast<NonScreenAlignedParticleSystemTemplate*>(found);
        break;
    default:
        return 0;
    }
    // The colour getters read the renderer descriptor without a null check.
    return particle->hasRenderTemplate() ? particle : 0;
}

// Restores one template's saved colours, if it still exists, and forgets them.
bool restoreTemplate(std::map<std::string, SavedColours>::iterator entry)
{
    std::map<std::string, SavedColours>& saved = savedColours();
    SpriteParticleSystemTemplateBase* particle = findColourTemplate(entry->first);
    const bool restored = particle && static_cast<const IObjectTemplate*>(
        objectTemplateManager->getTemplate(entry->first)) == entry->second.owner;
    if (restored)
    {
        particle->setColor1(entry->second.color1);
        particle->setColor2(entry->second.color2);
    }
    saved.erase(entry);
    return restored;
}

void report(const std::string& line)
{
    if (io::mainConsole)
        io::mainConsole->output(line);
}

// Applies the current settings to every listed template that exists now. With a reason, writes one
// report line to the console; without one (a setting change) it is silent.
void applyRedBlood(const char* reason)
{
    std::map<std::string, SavedColours>& saved = savedColours();
    const std::map<std::string, BloodRole> templates = activeTemplates();
    std::string changed;
    std::string missing;
    std::size_t changedCount = 0;

    // A template that left the list (or every template, when the option is off) gets its own
    // colours back first.
    for (std::map<std::string, SavedColours>::iterator it = saved.begin(); it != saved.end();)
    {
        std::map<std::string, SavedColours>::iterator current = it++;
        if (!g_redBloodEnabled || templates.find(current->first) == templates.end())
        {
            const std::string name = current->first;
            if (restoreTemplate(current))
            {
                changed += changed.empty() ? name : ", " + name;
                ++changedCount;
            }
        }
    }

    if (g_redBloodEnabled)
    {
        for (std::map<std::string, BloodRole>::const_iterator it = templates.begin();
             it != templates.end(); ++it)
        {
            const std::string& name = it->first;
            SpriteParticleSystemTemplateBase* particle = findColourTemplate(name);
            if (!particle)
            {
                missing += missing.empty() ? name : ", " + name;
                continue;
            }
            const IObjectTemplate* owner = objectTemplateManager->getTemplate(name);

            std::map<std::string, SavedColours>::iterator entry = saved.find(name);
            if (entry != saved.end() && entry->second.owner != owner)
            {
                saved.erase(entry);                         // left over from another level
                entry = saved.end();
            }
            if (entry == saved.end())
            {
                SavedColours original;
                original.owner = owner;
                original.color1 = particle->getColor1();
                original.color2 = particle->getColor2();
                saved[name] = original;
            }
            const BloodTint& tint = g_tints[it->second];
            particle->setColor1(tint.start);
            particle->setColor2(tint.end);
            changed += changed.empty() ? name : ", " + name;
            ++changedCount;
        }
    }

    const std::string knifeStatus = applyKnifeCell();
    if (!reason)
        return;

    char head[160];
    std::sprintf(head, "openbf2.effects.redblood %d (%s): %u templates %s", g_redBloodEnabled ? 1 : 0,
                 reason, static_cast<unsigned int>(changedCount),
                 g_redBloodEnabled ? "tinted" : "restored");
    std::string line(head);
    if (!changed.empty())
        line += " [" + changed + "]";
    if (!missing.empty())
        line += "; not found: " + missing;
    line += "; " + knifeStatus;
    report(line);
}

// Drops what was saved for the level being unloaded (ECCore 13, after its templates and material
// cells are deleted) and re-applies once the next level has loaded (ECCore 3).
class RedBloodLevelListener : public IEventListener
{
public:
    virtual void handleEvent(EventCategory category, unsigned int id, EventNode*, void*)
    {
        if (category != ECCore)
            return;
        if (id == kLevelUnloadedEventId)
        {
            savedColours().clear();
            g_knifeCell = 0;
            g_knifeCellOriginalEffect = 0;
        }
        else if (id == kLevelLoadedEventId && g_redBloodEnabled)
        {
            applyRedBlood("level loaded");
        }
    }

private:
    // GameClient::load and GameServer::loadPath post ECCore 3 after a successful level load.
    static const unsigned int kLevelLoadedEventId = 3;
    // GameLogic::unload posts ECCore 13 after deleting the templates and material cells.
    static const unsigned int kLevelUnloadedEventId = 13;
};

RedBloodLevelListener g_redBloodLevelListener;
bool g_redBloodListenerRegistered = false;

void ensureListener()
{
    if (!g_redBloodListenerRegistered && eventManager)
        g_redBloodListenerRegistered =
            eventManager->registerEventHandler(ECCore, &g_redBloodLevelListener, 0);
}

// A setting changed: apply it at once while the option is on, silently.
void settingChanged()
{
    ensureListener();
    if (g_redBloodEnabled)
        applyRedBlood(0);
}

bool getRedBlood() { return g_redBloodEnabled; }
void setRedBlood(bool enabled)
{
    ensureListener();
    g_redBloodEnabled = enabled;
    applyRedBlood("console");
}

Vec3 getBodyColorStart() { return g_tints[BloodRoleBody].start; }
Vec3 getBodyColorEnd()   { return g_tints[BloodRoleBody].end; }
Vec3 getHeadColorStart() { return g_tints[BloodRoleHead].start; }
Vec3 getHeadColorEnd()   { return g_tints[BloodRoleHead].end; }
void setBodyColorStart(const Vec3& value) { g_tints[BloodRoleBody].start = clampColour(value); settingChanged(); }
void setBodyColorEnd(const Vec3& value)   { g_tints[BloodRoleBody].end = clampColour(value); settingChanged(); }
void setHeadColorStart(const Vec3& value) { g_tints[BloodRoleHead].start = clampColour(value); settingChanged(); }
void setHeadColorEnd(const Vec3& value)   { g_tints[BloodRoleHead].end = clampColour(value); settingChanged(); }

std::string getExtraBodyTemplates() { return g_extraBodyTemplates.empty() ? std::string("none") : g_extraBodyTemplates; }
std::string getExtraHeadTemplates() { return g_extraHeadTemplates.empty() ? std::string("none") : g_extraHeadTemplates; }
void setExtraBodyTemplates(const std::string& value) { g_extraBodyTemplates = value; settingChanged(); }
void setExtraHeadTemplates(const std::string& value) { g_extraHeadTemplates = value; settingChanged(); }

// Knife cell settings: the old swap is undone first, so a changed cell or slot is never left
// swapped.
bool getKnifeVest() { return g_knifeVestEnabled; }
void setKnifeVest(bool enabled) { restoreKnifeCell(); g_knifeVestEnabled = enabled; settingChanged(); }
std::string getKnifeAttacker() { return g_knifeAttackerMaterial; }
void setKnifeAttacker(const std::string& value) { restoreKnifeCell(); g_knifeAttackerMaterial = value; settingChanged(); }
std::string getKnifeTarget() { return g_knifeTargetMaterial; }
void setKnifeTarget(const std::string& value) { restoreKnifeCell(); g_knifeTargetMaterial = value; settingChanged(); }
int getKnifeSlot() { return g_knifeEffectSlot; }
void setKnifeSlot(int value) { restoreKnifeCell(); g_knifeEffectSlot = value < 0 ? 0 : value; settingChanged(); }
std::string getKnifeEffect() { return g_knifeReplacementEffect; }
void setKnifeEffect(const std::string& value) { restoreKnifeCell(); g_knifeReplacementEffect = value; settingChanged(); }

} // anonymous namespace

// [CHOSEN, not recovered] Registers the level-load listener once, so the default-on
// setting is applied at the first level load without a console call (GameClient::load).
void redBloodEnsureLevelListener()
{
    ensureListener();
}

// Console lookup is an exact, case-insensitive match on the whole name, so effects.redblood and
// effects.redblood.* never resolve to each other.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood", bool, true, getRedBlood(), setRedBlood,
                              kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.bodyColorStart", Vec3, true, getBodyColorStart(),
                              setBodyColorStart, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.bodyColorEnd", Vec3, true, getBodyColorEnd(),
                              setBodyColorEnd, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.headColorStart", Vec3, true, getHeadColorStart(),
                              setHeadColorStart, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.headColorEnd", Vec3, true, getHeadColorEnd(),
                              setHeadColorEnd, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.extraBodyTemplates", std::string, true,
                              getExtraBodyTemplates(), setExtraBodyTemplates, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.extraHeadTemplates", std::string, true,
                              getExtraHeadTemplates(), setExtraHeadTemplates, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.knifeVest", bool, true, getKnifeVest(),
                              setKnifeVest, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.knifeVest.attacker", std::string, true,
                              getKnifeAttacker(), setKnifeAttacker, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.knifeVest.target", std::string, true,
                              getKnifeTarget(), setKnifeTarget, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.knifeVest.slot", int, true, getKnifeSlot(),
                              setKnifeSlot, kRedBloodConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.redblood.knifeVest.effect", std::string, true,
                              getKnifeEffect(), setKnifeEffect, kRedBloodConsoleTag)

} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
