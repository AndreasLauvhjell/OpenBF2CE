// Path: [INFERRED], [CHOSEN] split of NameTagRenderer.cpp; never compile separately.
// Per-frame nametag drawing, recovered from RendDX9.dll 1.50 (0x101B0550..0x101B3ECA).
// Included after NameTagRenderer.cpp's namespace closure, inside BF2_IMAGE_RENDDX9.
// Float operations retain retail order; SSE2 double and transcendental results can differ
// from the retail x87 device context.

#ifndef GEOM_NAMETAGRENDERERDRAW_INL
#define GEOM_NAMETAGRENDERERDRAW_INL

#ifdef BF2_IMAGE_RENDDX9

#include "NameTagRenderer.h"
#include "NametagSdfLog.h"                    // [TEMP] BF2_LOG_NAMETAGSDF
#include "NametagLens.h"                         // [CHOSEN, not recovered] PiP scope tag mode 3
#include "NametagSdfLog.h"                      // [TEMP] BF2_LOG_NAMETAGSDF

#include "StaticMesh.h"                  // staticMeshRootParent - sub_10103CE0, RendDX9's getRootParent
#include "../Core/Ids.h"
#include "../Core/WeakPtr.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"                // Vec4
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/IRenderer.h"
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"

// The host interfaces, imported the way BundledMeshDraw.cpp / XpLightManager.cpp import them: under
// the retail (compat) host ABI, HfeAbi.h already supplies ClassManager's VC7.1 registration carriers,
// so the engine's own ClassManager header is kept out while these interfaces come in. Only virtual
// dispatch and scalar/pointer fields cross the boundary below; the one host container (getPcos) is
// copied at ntCopySeats.
#include "../Game/SingletonServer.h"     // INametagManager - needs the integrator's +0x60..+0x68
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Game/Objects/IPlayer.h"
#include "../Game/Objects/ISoldier.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/GameLogicComp/IAbilityGLComp.h"
#include "../Game/Objects/GameLogicComp/IArmorGLComp.h"
#include "../Game/Objects/Game/Kit.h"
#include "../Scene/Object/PlayerManager.h"
#include "../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#include <cmath>
#include <cstring>
#include <map>
#include <utility>

// D3DXMatrixRotationZ is the d3dx9_25 import behind the thunk 0x101C4ACE (called by drawArrows and
// drawIcons); its D3DXMATRIX is sixteen floats (a Mat4 here).

namespace dice {
namespace hfe {

extern IBase* playerManager;                                     // PluginEntry.cpp

namespace dx9rend {

extern void* g_rendererBase;                                     // dword_1023B970
// BufferManager.cpp / StateManager.cpp - declared per TU, as the other geometry classes do.
void* vertexBufferLock(void* wrapper, unsigned int offsetVerts, unsigned int countVerts,
                       unsigned int flags);
bool  vertexBufferUnlock(void* wrapper);
void  vertexBufferBindStream(void* wrapper, unsigned int stream);
void  indexBufferBind(void* wrapper);
void  shaderManagerCommitCurrentEffects();
void  rendererDrawPrimitive(unsigned int primCount, unsigned int type,
                            unsigned int startVertex);
// Named after the D3D call, NOT in the shipped push order - see StateManager.cpp.
void  rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex,
                                   unsigned int minIndex, unsigned int numVertices,
                                   unsigned int startIndex);

} // namespace dx9rend

namespace geom {

// ModuleGeom.cpp - dword_1024B91C, the singleton slot ClassManager fills with the
// queryInterface(0xB801DCFE) result, i.e. the manager's INametagManager (primary) pointer. The image
// re-reads it before every call; so does ntManager().
extern IBase* g_NametagManager;

// [CHOSEN, not recovered] integration helpers for tag drawing.
// Draw paths borrow the manager's item map, pulse value and maximum call distance through the
// INametagManager slots the image calls.

namespace {


// The item fields this closure reads are NametagItem's typed members (NametagManager.h); the
// shipped instructions per field:
//   m_slot             +0x08  every draw: `mov ecx,[esi+8]; shl ecx,4` (the Vec4 index)
//   m_type             +0x0C  `cmp [esi+0Ch], m_type` (arrows, icons) / `cmp [esi+0Ch],0`
//   m_distance         +0x54  [INFERRED] rounded metres to the local player's vehicle (update
//                             0x1012CE93..0x1012CEB3 fistp); drawIcons 0x101B2059 `fild [esi+54h]`
//   m_viewDistance     +0x58  [INFERRED] the item's own fade END; 0.0 = use the renderer's pair.
//                             `fld qword [esi+58h]` in every FadeOut
//   m_colorIndex       +0x64  `mov cx, word [esi+64h]` (arrows), `movzx edx, word [esi+64h]` (bars),
//                             `mov ebx,[esi+64h]` (icons)
//   m_icon             +0x68  drawIcons: the s_icons key of the icon
//   m_callIcon         +0x6C  drawIcons 0x101B1CE0 (TEXLAYER1 icon, -1 = the icon itself); vehicle
//                             icons 0x101B39DB (a dead lookup)
//   m_flashColorIndex  +0x70  `mov edx,[esi+70h]; cmp edx,-1` - -1 = m_colorIndex
//   m_elevationIcon    +0x78  [INFERRED] update writes 48 (above) / 49 / -1 (0x1012CDF8, 0x1012CE13);
//                             drawIcons 0x101B1D24 draws it as a second quad
//   m_iconRotation     +0x7C  radians; drawIcons 0x101B1FDD, when flags bit 9
//   m_team             +0x80  `cmp [esi+80h], eax` against the viewer's getTeam()
//   m_flags            +0xB8  bits read here: 3, 4, 5, 9, 11, 12, 14, 16 (the byte test
//                             `test byte [esi+0BAh],1`), 17 - see the bodies
//   m_arrowMode        +0xBC  nonzero: drawn as the off-screen arrow
//   m_inView           +0xBE  [INFERRED] update's render-view frustum test of the item's +0x90
//                             position
//   (m_dirty, +0xBD, is not read by this closure.)

// flags bit n, as the image tests it (`shr reg, n; test reg8, 1`, or a byte test for bit 16).
template<class Item> inline bool ntFlag(const Item& item, unsigned int bit)
{
    return ((item.m_flags >> bit) & 1u) != 0;
}

// Seam 5: NametagItem::getPlayer() const, 0x10131540 - `mov eax,[ecx+0C0h]; test eax,eax; je;
// mov eax,[eax+4]` = the +0xC0 WeakPtr's get(), PlayerNametagItem::m_player. The image calls it
// from the three bar draws and inlines it in the vehicle-icon loop; both are this one source-level
// call. Every caller has already tested the item's type for 0 (a player item). (Renderer-2 items
// keep an object there: update 0x101305A8 reads its +0x14 template.)
inline world::IPlayer* ntItemPlayer(NametagItem* item)
{
    return static_cast<PlayerNametagItem*>(item)->m_player.get();
}


// Seam 4: the manager's item map, std::map<int, NametagItem*> (NametagItemMap). The draws walk it
// in key order (the shipped _Tree iterator ++: inlined at 0x101B1174 (drawArrows) and in drawIcons,
// the out-of-line 0x100A54F0 elsewhere).
typedef NametagItemMap NtItemMap;


// The host singletons, re-read at every use as the image does.

inline INametagManager* ntManager()
{
    return static_cast<INametagManager*>(g_NametagManager);
}

inline dx9rend::IRenderer* ntRenderer()
{
    return static_cast<dx9rend::IRenderer*>(dx9rend::g_rendererBase);
}

inline world::IPlayer* ntLocalHumanPlayer()
{
    return reinterpret_cast<world::PlayerManager*>(playerManager)->getLocalHumanPlayer();   // +0x30
}

// 0x101B0550, 27 B - [INFERRED] the viewing player: the local human player, else the spectated one.
//     mov ecx,[10244AE0h]; call [eax+30h]; test eax,eax; jnz ret   ; getLocalHumanPlayer
//     mov ecx,[1024B91Ch]; jmp [edx+64h]                           ; getSpectatedPlayer (tail)
// The shipped copy at that address has NO caller: draw() (0x101B3E53), the three bar/icon draws
// (0x101B1209, 0x101B16C9, 0x101B33AC) and the vehicle-icon team test (0x101B38AE) all inline it.
world::IPlayer* ntViewingPlayer()
{
    world::IPlayer* const local = ntLocalHumanPlayer();
    if (local)
        return local;
    return ntManager()->getSpectatedPlayer();                        // +0x64
}

// getTransformations(int) - +0x38 - answers the renderer's 64 x Vec4 array (item->slot << 4 indexes
// it). The tree's INametagManager spells the return void* [UNRESOLVED]; the cast lives here only.
inline const Vec4* ntTransformations(int type)
{
    return static_cast<const Vec4*>(static_cast<const void*>(
        g_ntLensPass ? g_ntDrawFrame->lensTransformations[type] : g_ntDrawFrame->transformations[type]));
}

// [CHOSEN, not recovered] The arrays the shaders get: the main view's, or the lens copy's during the lens pass.
inline const float* ntTransformationArray(int type)
{
    return g_ntLensPass ? g_ntDrawFrame->lensTransformations[type] : g_ntDrawFrame->transformations[type];
}

inline const float* ntAlphaArray(int type)
{
    return g_ntLensPass ? g_ntDrawFrame->lensAlpha[type] : g_ntDrawFrame->alpha[type];
}

// getItems() - +0x54 - the manager's item map by reference (`call [edx+54h]` then [eax+4]/[eax+8]:
// the shipped head and size words). The interface spells the answer const void*; the cast lives here.
inline const NtItemMap& ntItems()
{
    return *static_cast<const NtItemMap*>(ntManager()->getItems());
}


// Clamps high first, then low. Unordered comparisons map NaN to low.

float ntClamp(float value, float low, float high)
{
    if (value >= high)
        value = high;
    if (!(value >= low))
        value = low;
    return value;
}

// The kit's cached ability component: `mov ecx,[eax+64h]` straight off ISoldier::getKit()'s result
// (Kit's IObject base is its primary base, so the image applies no adjustment) - IObject's
// m_abilityGLComponent, IID_IAbilityGLComp.
inline world::IAbilityGLComp* ntKitAbility(world::Kit* kit)
{
    return static_cast<world::IAbilityGLComp*>(
        world::object_detail::LayoutAccess::abilityGLComponent(kit));
}


// [CHOSEN, not recovered] openbf2.mt.drawLean: the effect is begun when the first thing is drawn. Retail begins it also when
// this renderer has nothing for the technique.
class NtEffectPass
{
public:
    explicit NtEffectPass(dx9rend::Effect* effect) : m_effect(effect), m_begun(false)
    {
        if (!::dice::hfe::mt::value(::dice::hfe::mt::DrawLean))
            begin();
    }
    void begin()
    {
        if (m_begun)
            return;
        m_begun = true;
        dx9rend::effectBegin(m_effect);
        dx9rend::effectBeginPass(m_effect, 0);
    }
    void end()
    {
        if (m_begun)
            dx9rend::effectEnd(m_effect);
    }

private:
    dx9rend::Effect* m_effect;
    bool m_begun;
};

// Sets shader fading across start/end, using the item's range when nonzero (including NaN).
// Item ranges start at 33% of their end distance. The two helper variants preserve
// distinct floating-point expressions for their bias calculations.

void ntSetFadeOutA(dx9rend::Effect* effect, double itemFadeDistance, float start, float end)
{
    float fadeOut[2];
    if (itemFadeDistance != 0.0)
    {
        const double itemStart = itemFadeDistance * 0.33;
        const double scale = 1.0f / (itemFadeDistance - itemStart);
        fadeOut[0] = static_cast<float>(scale);
        fadeOut[1] = static_cast<float>(-(scale * itemStart));
        ntParameter(effect, "FadeOut")
            ->setValue(fadeOut, 0);
    }
    else
    {
        const float scale = 1.0f / (end - start);
        fadeOut[0] = scale;
        fadeOut[1] = -(scale * start);
        ntParameter(effect, "FadeOut")
            ->setValue(fadeOut, 0);
    }
}

void ntSetFadeOutB(dx9rend::Effect* effect, double itemFadeDistance, float start, float end)
{
    float fadeOut[2];
    if (itemFadeDistance != 0.0)
    {
        const double itemStart = itemFadeDistance * 0.33;
        const double range = itemFadeDistance - itemStart;
        fadeOut[0] = static_cast<float>(1.0f / range);
        fadeOut[1] = static_cast<float>(-1.0f / range * itemStart);
        ntParameter(effect, "FadeOut")
            ->setValue(fadeOut, 0);
    }
    else
    {
        const float range = end - start;
        fadeOut[0] = 1.0f / range;
        fadeOut[1] = -1.0f / range * start;
        ntParameter(effect, "FadeOut")
            ->setValue(fadeOut, 0);
    }
}


// The by-value copy of `*pco->getPcos()` the vehicle-icon loop walks (0x101B3967: 0x10132860, the
// map copy constructor, into a local at [ebp-9Ch]; destroyed by 0x10132580 at 0x101B3E18).
// THE MAP belongs TO THE host: its std::map<int, IPlayerControlObject*> (in the image 0x18-byte
// nodes, the same shape as the item map). The copy is plugin-local and is walked in key order.

// Technique names built once (retail builds the string for every call).
const std::string ntNameNametag("nametag");
const std::string ntNameNametagArrow("nametag_arrow");
const std::string ntNameNametagHealthbar("nametag_healthbar");
const std::string ntNameNametagVehicleIcons("nametag_vehicleIcons");

typedef std::map<int, world::IPlayerControlObject*> NtSeatMap;

// [CHOSEN, not recovered] openbf2.perf.cache.nametags: the map is only read, so it is walked in place.
const NtSeatMap* ntCopySeats(world::IPlayerControlObject* pco, std::unique_ptr<NtSeatMap>& copy)
{
    namespace pc = ::dice::hfe::perfcache;
    if (pc::on(pc::NameTags))
    {
        return pco->getPcos();                                           // +0x60
    }
    copy.reset(new NtSeatMap(*pco->getPcos()));
    return copy.get();
}

// The s_icons / s_bars keys this closure looks up: values of the console enum "NametagItemIDs"
// (0x100B15BE, nt_core's range). Stock Menu_client.zip:Nametag/nametags.con registers all six.
const int kICVehicleMedic  = 36;
const int kICVehicleRepair = 37;
const int kICVehicleAmmo   = 38;
const int kICHealthBar     = 39;
const int kICArmorBar      = 40;
const int kICAmmoBar       = 41;

// Kit types, [INFERRED] from the vehicle icon each selects (36 medic, 37 repair, 38 ammo) and the
// armour-bar gate: 3 support, 4 engineer, 5 medic. The tree spells kit types as raw numbers too.
const int kKitSupport  = 3;
const int kKitEngineer = 4;
const int kKitMedic    = 5;

const float kHalfPi          = 1.5707964f;    // flt_10221D64 = 0x3FC90FDB (D3DX_PI / 2)
const float kAmmoStatusScale = 0.06666667f;   // flt_10221DCC = 0x3D888889 (1/15: getAmmoStatus 0..15)

// [CHOSEN, not recovered] Nametag.fx samples the icons with MipFilter NONE, so an upscaled icon
// texture drawn smaller (texel scale above 1, or a followed HUD factor below 1) aliases. For such a
// texture the icon and flash samplers (stages 0 and 1) use linear mip filtering; its .dds needs
// mipmaps.
// Commits the effect first so the draw's own commit does not undo it; NameTagRenderer::draw's
// state-manager pop restores the shader's state. Retail textures (texel scale 1) are not touched.
void ntIconMipFilter(int texelScale)
{
    if (texelScale <= 1 && !(nametagIconFollowHud() && nametagHudFactor() < 1.0f))
        return;
    dx9rend::shaderManagerCommitCurrentEffects();
    dx9rend::stateManagerSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    dx9rend::stateManagerSetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
}

} // anonymous namespace


// [CHOSEN, not recovered] openbf2.mt.nametagFrame. The tests below are those the five draws made per item, in the same order;
// only their place moved. A value of 1.0 means "no bar".
const NtDrawFrame* g_ntDrawFrame = 0;
bool g_ntLensPass = false;

static world::IAbilityGLComp* ntViewerAbility(world::IPlayer* viewer)
{
    world::IObject* const soldierObject = viewer->getDefaultVehicle();
    if (!soldierObject)
        return 0;
    world::ISoldier* const soldier = static_cast<world::ISoldier*>(soldierObject->queryInterface(world::IID_ISoldier));
    if (!soldier)
        return 0;
    world::Kit* const kit = soldier->getKit();
    return kit ? ntKitAbility(kit) : 0;
}

static void ntCollectSeats(NtDrawFrame& frame, const NametagItem& item, world::IPlayer* player, world::IObject* vehicle)
{
    if (!ntFlag(item, 16) && vehicle->getParent() != 0)
        return;
    if (vehicle->getTemplate()->getClassID() == world::CID_SoldierTemplate)
        return;
    world::IObject* const defaultVehicle = player->getDefaultVehicle();
    if (!defaultVehicle)
        return;
    world::IObject* const root = static_cast<world::IObject*>(staticMeshRootParent(defaultVehicle));
    if (!root)
        return;
    world::IPlayerControlObject* const rootControl = static_cast<world::IPlayerControlObject*>(
        root->queryInterface(world::IID_IPlayerControlObject));
    if (!rootControl)
        return;
    std::unique_ptr<NtSeatMap> seatCopy;
    const NtSeatMap& seats = *ntCopySeats(rootControl, seatCopy);
    for (NtSeatMap::const_iterator seat = seats.begin(); seat != seats.end(); ++seat)
    {
        if (!seat->second->isOccupied())
            continue;
        world::IPlayer* const occupant = seat->second->getOccupingPlayer();
        if (!occupant || !occupant->getDefaultVehicle())
            continue;
        world::ISoldier* const soldier = static_cast<world::ISoldier*>(
            occupant->getDefaultVehicle()->queryInterface(world::IID_ISoldier));
        if (soldier)
            frame.seatKits.push_back(soldier->getKitType());
    }
}

// [CHOSEN, not recovered] openbf2.renderer.pipScopeTags 3: parks every slot of the lens copy and places its scissor box (the
// disc's bounding square) in render target pixels.
static void ntPrepareLens(NtDrawFrame& frame, const NametagLensView& lens)
{
    for (int type = 0; type < 3; ++type)
    {
        const int slots = type == 0 ? kNtFrameSlots : 64;
        for (int slot = 0; slot < slots; ++slot)
        {
            float* const place = frame.lensTransformations[type] + slot * 4;
            place[0] = 0.0f;                // the parked value, see parkTransformation: clipped by every nametag shader
            place[1] = 0.0f;
            place[2] = -1.0f;
            place[3] = 0.0f;
            frame.lensAlpha[type][slot] = 0.0f;
        }
    }
    const float* const viewport = dx9rend::rendererGetRenderView()->getViewport();
    const float scaleX = viewport[2] / lens.width;
    const float scaleY = viewport[3] / lens.height;
    int left   = static_cast<int>(std::floor(viewport[0] + (lens.centreX - lens.radius) * scaleX));
    int right  = static_cast<int>(std::ceil(viewport[0] + (lens.centreX + lens.radius) * scaleX));
    int top    = static_cast<int>(std::floor(viewport[1] + (lens.height - lens.centreY - lens.radius) * scaleY));
    int bottom = static_cast<int>(std::ceil(viewport[1] + (lens.height - lens.centreY + lens.radius) * scaleY));
    const int maxRight  = static_cast<int>(viewport[0] + viewport[2]);
    const int maxBottom = static_cast<int>(viewport[1] + viewport[3]);
    left   = left < 0 ? 0 : left;
    top    = top < 0 ? 0 : top;
    right  = right > maxRight ? maxRight : right;
    bottom = bottom > maxBottom ? maxBottom : bottom;
    frame.lensScissor[0] = left;
    frame.lensScissor[1] = top;
    frame.lensScissor[2] = right;
    frame.lensScissor[3] = bottom;
    frame.lensActive = right > left && bottom > top;
}

// [CHOSEN, not recovered] One item's lens copy. A tag whose main place lies on the lens disc is hidden in the main picture; its
// copy shows where the lens sees the item's world point, when that point is on the disc too. Arrow tags and parked slots
// are left alone. The lane layout is not applied to the copy: it stands at the tag's own anchor.
// [TEMP] pipScopeTags 3: counts of the frame being built, logged when they change (at most four times a second).
static int s_tempLensInLens = 0;
static int s_tempLensHidden = 0;
static void ntTempLensFrame(int mode, bool wanted, bool on)
{
    static int lastMode = -1, lastWanted = -1, lastOn = -1, lastInLens = -1, lastHidden = -1;
    static unsigned long lastTick = 0;
    const unsigned long now = static_cast<unsigned long>(::GetTickCount());
    const bool changed = mode != lastMode || (wanted ? 1 : 0) != lastWanted || (on ? 1 : 0) != lastOn
                         || s_tempLensInLens != lastInLens || s_tempLensHidden != lastHidden;
    if (changed && (mode != lastMode || (wanted ? 1 : 0) != lastWanted || now - lastTick >= 250u))
    {
        nametagsdflog::nametagSdfLog("pipTags mode=%d lensFresh=%d lensPass=%d tagsInLens=%d tagsHiddenInMain=%d",
                                     mode, wanted ? 1 : 0, on ? 1 : 0, s_tempLensInLens, s_tempLensHidden);
        lastMode = mode;
        lastWanted = wanted ? 1 : 0;
        lastOn = on ? 1 : 0;
        lastInLens = s_tempLensInLens;
        lastHidden = s_tempLensHidden;
        lastTick = now;
    }
}

static void ntLensItem(NtDrawFrame& frame, const NametagLensView& lens, const NametagItem& item)
{
    const int type = item.m_type;
    const int slot = item.m_slot;
    if (type < 0 || type > 2 || slot < 0 || slot >= (type == 0 ? kNtFrameSlots : 64) || item.m_arrowMode)
        return;
    float* const mainPlace = frame.transformations[type] + slot * 4;
    if (!(mainPlace[2] > 0.0f))
        return;
    const bool covered = nametagLensCovers(lens, mainPlace[0], mainPlace[1]);
    const float world[3] = { item.m_worldPosition.x, item.m_worldPosition.y, item.m_worldPosition.z };
    float lensX, lensY;
    const bool inLens = nametagLensProject(lens, world, lensX, lensY);
    if (inLens)
    {
        float* const place = frame.lensTransformations[type] + slot * 4;
        place[0] = lensX;
        place[1] = lensY;
        place[2] = 1.0f;
        place[3] = mainPlace[3];
        frame.lensAlpha[type][slot] = frame.alpha[type][slot];
    }
    if (inLens)
        ++s_tempLensInLens;                                                          // [TEMP]
    if (covered)
    {
        ++s_tempLensHidden;                                                          // [TEMP]
        mainPlace[0] = 0.0f;
        mainPlace[1] = 0.0f;
        mainPlace[2] = -1.0f;
        mainPlace[3] = 0.0f;
        frame.alpha[type][slot] = 0.0f;
    }
}

void ntBuildDrawFrame(NtDrawFrame& frame)
{
    INametagManager* const manager = ntManager();
    world::IPlayer* const viewer = ntViewingPlayer();
    frame.hasViewer = viewer != 0;
    frame.demoPlayback = manager->isDemoPlayback();
    frame.mapOn = manager->get3dMapOn();
    frame.pulse = NametagManager::s_pulse;
    frame.textEnd = ntTextJobEnd();
    frame.lensActive = false;
    frame.healthBars = frame.ammoBars = frame.armourBars = false;
    frame.items.clear();
    frame.seatKits.clear();
    if (!viewer)
        return;

    static const int colorCounts[3] = { 4, 1, 5 };                   // NametagManager's three initialize calls
    for (int type = 0; type < 3; ++type)
    {
        std::memcpy(frame.colors[type], manager->getColors(type), colorCounts[type] * 4 * sizeof(float));
        // Type 0 (players) holds kNtFrameSlots slots; the other types keep the retail 64.
        const int slots = type == 0 ? kNtFrameSlots : 64;
        std::memcpy(frame.transformations[type], manager->getTransformations(type), slots * 4 * sizeof(float));
        std::memcpy(frame.alpha[type], manager->getAlphaArray(type), slots * sizeof(float));
    }
    if (world::IAbilityGLComp* const ability = ntViewerAbility(viewer))
    {
        frame.healthBars = ability->getGLInfo()->hasHealingAbility != 0;
        frame.ammoBars = ability->getGLInfo()->hasAmmoAbility != 0;
    }
    frame.armourBars = viewer->getKit() == kKitEngineer;
    const int viewerTeam = viewer->getTeam();

    // [CHOSEN, not recovered] openbf2.renderer.pipScopeTags 3 with a fresh lens (NametagLens.h)
    NametagLensView lens;
    const bool lensWanted = nametagLensMode() == 3 && nametagLensGet(lens);
    if (lensWanted)
        ntPrepareLens(frame, lens);
    const bool lensOn = frame.lensActive;
    s_tempLensInLens = s_tempLensHidden = 0;                                         // [TEMP]

    const bool skipParked = ::dice::hfe::mt::value(::dice::hfe::mt::TagParked) != 0;     // [CHOSEN, not recovered]
    const NtItemMap& items = ntItems();
    for (NtItemMap::const_iterator it = items.begin(); it != items.end(); ++it)
    {
        NametagItem& item = *it->second;
        if (skipParked)
        {
            // parkTransformation() wrote (0, 0, -1, 0). Every nametag shader adds it to the position with w = 1, so z < 0 and
            // all of it is clipped.
            const Vec4& place = reinterpret_cast<const Vec4*>(manager->getTransformations(item.m_type))[item.m_slot];
            if (place.z == -1.0f && place.w == 0.0f && place.x == 0.0f && place.y == 0.0f)
                continue;
        }
        if (lensOn)
            ntLensItem(frame, lens, item);
        NtDrawItem draw;
        draw.m_slot = item.m_slot;
        draw.m_type = item.m_type;
        draw.m_distance = item.m_distance;
        draw.m_viewDistance = item.m_viewDistance;
        draw.m_colorIndex = item.m_colorIndex;
        draw.m_icon = item.m_icon;
        draw.m_callIcon = item.m_callIcon;
        draw.m_flashColorIndex = item.m_flashColorIndex;
        draw.m_elevationIcon = item.m_elevationIcon;
        draw.m_iconRotation = item.m_iconRotation;
        draw.m_flags = item.m_flags;
        draw.m_arrowMode = item.m_arrowMode;
        draw.m_inView = item.m_inView;
        draw.health = draw.ammo = draw.armour = 1.0f;
        draw.firstSeat = static_cast<unsigned int>(frame.seatKits.size());
        if (item.m_type == 0 && item.m_inView && item.m_team == viewerTeam)
        {
            world::IPlayer* const player = ntItemPlayer(&item);
            world::IObject* const vehicle = player ? player->getVehicle() : 0;
            if (vehicle)
            {
                world::IObject* const soldierObject = player->getDefaultVehicle();
                if (frame.healthBars && !item.m_arrowMode && vehicle == soldierObject)
                    draw.health = NameTagRenderer::hitPointFraction(vehicle);
                if (frame.ammoBars && !item.m_arrowMode && ntFlag(item, 16) && soldierObject)
                {
                    world::IPlayerControlObject* const control =
                        static_cast<world::IPlayerControlObject*>(staticMeshControlObject(vehicle));
                    if (control)
                        draw.ammo = static_cast<float>(control->getAmmoStatus()) * kAmmoStatusScale;
                }
                if (frame.armourBars && ntFlag(item, 16)
                    && vehicle->getTemplate()->getClassID() == world::CID_PlayerControlObjectTemplate
                    && NametagManager::findArmorComponent(vehicle))
                    draw.armour = NameTagRenderer::hitPointFraction(vehicle);
                if (frame.mapOn)
                    ntCollectSeats(frame, item, player, vehicle);
            }
        }
        draw.seatCount = static_cast<unsigned int>(frame.seatKits.size()) - draw.firstSeat;
        frame.items.push_back(draw);
    }
    ntTempLensFrame(nametagLensMode(), lensWanted, lensOn);                          // [TEMP]
}


// 0x101B3E50, 122 B - the per-renderer draw NametagManager::draw calls for renderers 2, 1, 0.

// PE 0x101B3E50
// The StateManager bracket (sub_100261A0 / sub_100261B0, the latter a tail jump) wraps everything,
// including a demo playback's names-only frame. The viewing-player gate is the inlined 0x101B0550.
void NameTagRenderer::draw()
{
    if (!g_ntDrawFrame->hasViewer)
        return;

    dx9rend::stateManagerPush();
    // [CHOSEN, not recovered] SDF name tags: the row scale follows the screen height and the switch,
    // so the bar quads are rewritten when it changed.
    static float s_barRowScale = 1.0f;
    if (nametagRowScale() != s_barRowScale)
    {
        s_barRowScale = nametagRowScale();
        rescaleBars();
    }
    // [CHOSEN, not recovered] openbf2.hud.3d.iconFollowHud: the icon quads follow a resolution
    // change too.
    static float s_iconHudFactor = 1.0f;
    const float iconHudFactor = nametagIconFollowHud() ? nametagHudFactor() : 1.0f;
    if (iconHudFactor != s_iconHudFactor)
    {
        s_iconHudFactor = iconHudFactor;
        rescaleIcons();
    }
    uploadSlots();
    // [CHOSEN, not recovered] pass 0 is the main picture (retail). Pass 1 runs only with a fresh PiP lens and
    // openbf2.renderer.pipScopeTags 3 (NtDrawFrame::lensActive): the same draws with the lens copy's places, clipped to
    // the disc's bounding square. Arrow tags (the screen edge markers) stay in pass 0.
    const int passCount = g_ntDrawFrame->lensActive ? 2 : 1;
    for (int pass = 0; pass < passCount; ++pass)
    {
        if (pass == 1)
        {
            g_ntLensPass = true;
            dx9rend::RendDX9Base* const base = static_cast<dx9rend::RendDX9Base*>(dx9rend::g_rendererBase);
            RECT scissor;
            scissor.left   = g_ntDrawFrame->lensScissor[0];
            scissor.top    = g_ntDrawFrame->lensScissor[1];
            scissor.right  = g_ntDrawFrame->lensScissor[2];
            scissor.bottom = g_ntDrawFrame->lensScissor[3];
            base->device->SetScissorRect(&scissor);
            dx9rend::stateManagerSetRenderState(D3DRS_SCISSORTESTENABLE, 1);
        }
        if (nametagSdfActive())
        {
            drawNamesSdf();
            uploadRetailParameters();     // the arrow, bar and icon passes read them from the retail effect
        }
        else
            drawNames();
        if (!g_ntDrawFrame->demoPlayback)                              // +0x68, `test al,al`
        {
            if (pass == 0)
                drawArrows();
            drawArmorBarsAndVehicleIcons();
            drawHealthBars();
            drawAmmoBars();
            drawIcons();
        }
        if (pass == 1)
        {
            dx9rend::stateManagerSetRenderState(D3DRS_SCISSORTESTENABLE, 0);
            g_ntLensPass = false;
        }
    }
    dx9rend::stateManagerPop();
}


// Returns the nearest ancestor armor's health fraction, clamped to [0,1], or zero without
// armor. Zero maximum health is not guarded; a NaN fraction clamps to zero.

float NameTagRenderer::hitPointFraction(world::IObject* object)
{
    world::IArmorGLComp* const armor =
        static_cast<world::IArmorGLComp*>(NametagManager::findArmorComponent(object));
    if (!armor)
        return 0.0f;
    const float hitPoints = armor->getHitPoints();                   // IArmorGLComp +0x3C
    return ntClamp(hitPoints / armor->getMaxHitPoints(), 0.0f, 1.0f);   // +0x84
}


// 0x101B05E0, 88 B - when bufferItem has dirtied the records, copy m_slotCount * 224 bytes of them
// into the slot vertex buffer. The byte count is `(n * 8 - n) << 5` (rep movsd + movsb).
// The unlock and the m_dirty clear run whether or not the lock succeeded.
// PE 0x101B05E0
void NameTagRenderer::uploadSlots()
{
    if (!m_dirty)
        return;
    void* const vertices = dx9rend::vertexBufferLock(m_vertexBuffer, 0, 0, 0);
    if (vertices)
        std::memcpy(vertices, m_slots,
                    static_cast<unsigned int>(m_slotCount * static_cast<int>(sizeof(NametagSlotRecord))));
    dx9rend::vertexBufferUnlock(m_vertexBuffer);
    m_dirty = 0;
}


// Draws all name slots in one indexed pass using the manager's colors, transforms, and alpha.
// Names fade between view-space w = 2000 and 3000, independently of renderer fade settings.
// PE 0x101B0750
void NameTagRenderer::drawNames()
{
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametag);   // result dropped
    dx9rend::effectBegin(s_effect);
    dx9rend::effectBeginPass(s_effect, 0);

    float fadeOut[2];
    fadeOut[0] = 0.001f;
    fadeOut[1] = -2.0f;
    ntParameter(s_effect, "FadeOut")
        ->setValue(fadeOut, 0);
    ntParameter(s_effect, "CrossFadeValue")
        ->setValue(&g_ntDrawFrame->pulse, 0);

    s_colorArray->setValue(g_ntDrawFrame->colors[m_type],
                           static_cast<unsigned int>(m_colorCount));             // +0x34
    // [CHOSEN, not recovered] max players: this renderer's 64-slot window of the frame's
    // transformation and alpha arrays (m_slotBase is 0 for every retail renderer).
    s_transformationArray->setValue(ntTransformationArray(m_type) + m_slotBase * 4,
                                    static_cast<unsigned int>(m_slotCount));     // +0x38
    s_texLayer0->setValue(m_nameTexture, 0);
    s_alphaArray->setValue(ntAlphaArray(m_type) + m_slotBase,
                           static_cast<unsigned int>(m_slotCount));              // +0x3C

    dx9rend::vertexBufferBindStream(m_vertexBuffer, 0);
    dx9rend::indexBufferBind(m_indexBuffer);
    // [CHOSEN, not recovered] Nametag.fx point-samples the names, which gives uneven strokes at a
    // scale like 1.8. Commit the effect first so the draw's own commit does not undo the filter.
    if (nametagTextScale() != 1.0f)
    {
        dx9rend::shaderManagerCommitCurrentEffects();
        dx9rend::stateManagerSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        dx9rend::stateManagerSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    }
    dx9rend::rendererDrawIndexedPrimitive(static_cast<unsigned int>(m_slotCount * 4),
                                          D3DPT_TRIANGLELIST, 0, 0u,
                                          static_cast<unsigned int>(m_slotCount * 8), 0u);
    dx9rend::effectEnd(s_effect);
}


// [CHOSEN, not recovered] SDF name tags: drawNames loads the colour, anchor and alpha arrays into the
// retail effect, and the arrow, bar and icon passes read them from there. drawNamesSdf loads its own
// effect instead, so this does the retail effect's part of drawNames without drawing the names.
void NameTagRenderer::uploadRetailParameters()
{
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametag);
    dx9rend::effectBegin(s_effect);
    dx9rend::effectBeginPass(s_effect, 0);

    float fadeOut[2];
    fadeOut[0] = 0.001f;
    fadeOut[1] = -2.0f;
    ntParameter(s_effect, "FadeOut")
        ->setValue(fadeOut, 0);
    ntParameter(s_effect, "CrossFadeValue")
        ->setValue(&g_ntDrawFrame->pulse, 0);
    s_colorArray->setValue(g_ntDrawFrame->colors[m_type], static_cast<unsigned int>(m_colorCount));
    s_transformationArray->setValue(ntTransformationArray(m_type) + m_slotBase * 4,
                                    static_cast<unsigned int>(m_slotCount));
    s_alphaArray->setValue(ntAlphaArray(m_type) + m_slotBase,
                           static_cast<unsigned int>(m_slotCount));

    dx9rend::effectEnd(s_effect);
}


// Draws rotated offscreen arrows from item transformations.
// Aspect scaling uses arrow width on both axes; repeated view/transform queries are intentional.

void NameTagRenderer::drawArrows()
{
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagArrow);
    if (g_ntDrawFrame->items.empty())                                       // `cmp [eax+8],0; jbe`
        return;

    if (::dice::hfe::mt::value(::dice::hfe::mt::DrawLean))
    {
        const std::vector<NtDrawItem>& all = g_ntDrawFrame->items;
        const NtDrawItem* it = &all[0];
        const NtDrawItem* const end = it + all.size();
        while (it != end && (it->m_type != m_type || !it->m_arrowMode))
            ++it;
        if (it == end)
            return;
    }

    dx9rend::effectBegin(s_effect);
    dx9rend::effectBeginPass(s_effect, 0);
    s_texLayer0->setValue(s_arrowTexture, 0);

    dx9rend::IRenderView* const heightView = ntRenderer()->getRenderViewDup();   // +0x50
    dx9rend::IRenderView* const widthView  = ntRenderer()->getRenderViewDup();   // +0x50 again
    const float* const heightViewport = heightView->getViewport();              // +0x14
    const float* const widthViewport  = widthView->getViewport();
    float aspectMul[4];
    aspectMul[1] = static_cast<float>(dx9rend::textureDims(s_arrowTexture)[0]) / heightViewport[3];
    aspectMul[0] = static_cast<float>(dx9rend::textureDims(s_arrowTexture)[0]) / widthViewport[2];
    aspectMul[2] = 1.0f;
    aspectMul[3] = 1.0f;
    ntParameter(s_effect, "AspectMul")
        ->setValue(aspectMul, 0);

    const std::vector<NtDrawItem>& items = g_ntDrawFrame->items;                              // the second getItems call
    for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
    {
        const NtDrawItem& item = *it;
        if (item.m_type != m_type || !item.m_arrowMode)
            continue;
        if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
            continue;

        const Vec4* const forY = ntTransformations(m_type);
        const Vec4* const forX = ntTransformations(m_type);
        Mat4 rotation;
        D3DXMatrixRotationZ(reinterpret_cast<D3DXMATRIX*>(&rotation),
                            std::atan2(forX[item.m_slot].x, forY[item.m_slot].y) + kHalfPi);
        float arrowRotation[4];
        arrowRotation[0] = rotation.m[0];                            // _11
        arrowRotation[1] = rotation.m[1];                            // _12
        arrowRotation[2] = rotation.m[4];                            // _21
        arrowRotation[3] = rotation.m[5];                            // _22
        const Vec4 arrowTransformation = ntTransformations(m_type)[item.m_slot];

        ntParameter(s_effect, "ArrowRotation")
            ->setValue(arrowRotation, 0);
        ntParameter(s_effect, "ArrowTransformation")
            ->setValue(&arrowTransformation, 0);
        ntSetFadeOutA(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);

        NametagVertex* const vertices =
            static_cast<NametagVertex*>(dx9rend::vertexBufferLock(m_arrowVertexBuffer, 0, 0, 0));
        if (vertices)
        {
            // The item is re-read for every vertex, as the image does.
            for (int i = 0; i < 6; ++i)
            {
                vertices[i].slot        = static_cast<short>(localSlot(item.m_slot));
                vertices[i].colorIndex1 = static_cast<short>(item.m_colorIndex);
                vertices[i].colorIndex2 = static_cast<short>(item.m_flashColorIndex != -1
                                                             ? item.m_flashColorIndex
                                                             : item.m_colorIndex);
            }
        }
        dx9rend::vertexBufferUnlock(m_arrowVertexBuffer);
        dx9rend::vertexBufferBindStream(m_arrowVertexBuffer, 0);
        dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
    }
    dx9rend::effectEnd(s_effect);
}


// Draws low-health teammate bars for a medic viewer, excluding occupants of other vehicles.
// Requires the ICHealthBar entry when the bar map is nonempty.

void NameTagRenderer::drawHealthBars()
{
    if (m_type != 0)
        return;

    if (!g_ntDrawFrame->healthBars)
        return;

    const std::vector<NtDrawItem>& items = g_ntDrawFrame->items;
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagHealthbar);
    if (s_bars.size() == 0)                                          // dword_102670B8, `jbe`
        return;
    const BarMap::iterator bar = s_bars.find(kICHealthBar);          // unchecked

    dx9rend::effectBegin(s_effect);
    dx9rend::effectBeginPass(s_effect, 0);
    s_texLayer0->setValue(bar->second.full.texture, 0);
    s_texLayer1->setValue(bar->second.empty.texture, 0);
    ntParameter(s_effect, "ColorIndex1")
        ->setInt(0);
    ntParameter(s_effect, "ColorIndex2")
        ->setInt(0);

    for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
    {
        if (m_type != 0)
            continue;
        const NtDrawItem& item = *it;
        if (item.m_type != 0)
            continue;
        if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
            continue;
        const float health = item.health;            // ntBuildDrawFrame asked the objects
        if (!(health < 0.5f))
            continue;

        Vec4 translation = ntTransformations(m_type)[item.m_slot];
        const float invHalfHeight =
            1.0f / (ntRenderer()->getRenderView()->getViewport()[3] * 0.5f);     // +0x48, +0x14
        const int fillStart = bar->second.fillStart;
        const int fillRange = bar->second.fillEnd - fillStart;
        translation.y = translation.y - invHalfHeight * (16.0f * nametagRowScale());    // [CHOSEN]
        float healthValue = (fillRange * health + fillStart) / bar->second.width;
        ntParameter(s_effect, "HealthValue")
            ->setValue(&healthValue, 0);
        ntParameter(s_effect, "HealthBarTrans")
            ->setValue(&translation, 0);
        ntParameter(s_effect, "CrossFadeValue")
            ->setValue(&g_ntDrawFrame->pulse, 0);
        ntSetFadeOutB(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);

        NametagVertex* const vertices = static_cast<NametagVertex*>(
            dx9rend::vertexBufferLock(bar->second.full.vertexBuffer, 0, 0, 0));
        if (vertices)
        {
            for (int i = 0; i < 6; ++i)
            {
                vertices[i].slot        = static_cast<short>(localSlot(item.m_slot));
                vertices[i].colorIndex1 = static_cast<short>(item.m_colorIndex);
                vertices[i].colorIndex2 = static_cast<short>(item.m_colorIndex);
            }
        }
        dx9rend::vertexBufferUnlock(bar->second.full.vertexBuffer);
        dx9rend::vertexBufferBindStream(bar->second.full.vertexBuffer, 0);
        dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
    }
    dx9rend::effectEnd(s_effect);
}


// Draws low-ammo teammate bars for a support viewer, including eligible vehicle occupants.
// Requires ICAmmoBar when the bar map is nonempty; ammo status is normalized from 0..15.

void NameTagRenderer::drawAmmoBars()
{
    if (m_type != 0)
        return;

    if (!g_ntDrawFrame->ammoBars)
        return;

    const std::vector<NtDrawItem>& items = g_ntDrawFrame->items;
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagHealthbar);
    if (s_bars.size() == 0)
        return;
    const BarMap::iterator bar = s_bars.find(kICAmmoBar);            // unchecked

    dx9rend::effectBegin(s_effect);
    dx9rend::effectBeginPass(s_effect, 0);
    s_texLayer0->setValue(bar->second.full.texture, 0);
    s_texLayer1->setValue(bar->second.empty.texture, 0);
    float noCrossFade = 0.0f;                                        // [ebp-3Ch]
    ntParameter(s_effect, "CrossFadeValue")
        ->setValue(&noCrossFade, 0);
    ntParameter(s_effect, "ColorIndex1")
        ->setInt(0);
    ntParameter(s_effect, "ColorIndex2")
        ->setInt(0);

    for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
    {
        if (m_type != 0)
            continue;
        const NtDrawItem& item = *it;
        if (item.m_type != 0)
            continue;
        if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
            continue;
        const float ammo = item.ammo;
        if (!(ammo < 0.5f))
            continue;

        Vec4 translation = ntTransformations(m_type)[item.m_slot];
        const float invHalfHeight =
            1.0f / (ntRenderer()->getRenderView()->getViewport()[3] * 0.5f);
        // flt_101E2B00; [CHOSEN, not recovered] follows the row scale (nametagRowScale).
        translation.y = translation.y - invHalfHeight * (10.0f * nametagRowScale());
        ntParameter(s_effect, "HealthBarTrans")
            ->setValue(&translation, 0);

        const int fillStart = bar->second.fillStart;
        float ammoValue = (ntClamp(ammo, 0.0f, 1.0f) * (bar->second.fillEnd - fillStart) + fillStart)
                          / bar->second.width;
        ntParameter(s_effect, "HealthValue")
            ->setValue(&ammoValue, 0);
        ntSetFadeOutB(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);

        NametagVertex* const vertices = static_cast<NametagVertex*>(
            dx9rend::vertexBufferLock(bar->second.full.vertexBuffer, 0, 0, 0));
        if (vertices)
        {
            for (int i = 0; i < 6; ++i)
            {
                vertices[i].slot        = static_cast<short>(localSlot(item.m_slot));
                vertices[i].colorIndex1 = static_cast<short>(item.m_colorIndex);
                vertices[i].colorIndex2 = static_cast<short>(item.m_flashColorIndex != -1
                                                             ? item.m_flashColorIndex
                                                             : item.m_colorIndex);
            }
        }
        dx9rend::vertexBufferUnlock(bar->second.full.vertexBuffer);
        dx9rend::vertexBufferBindStream(bar->second.full.vertexBuffer, 0);
        dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
    }
    dx9rend::effectEnd(s_effect);
}


// Draws eligible item icons and optional elevation quads using the manager's tag state.
// Uses registered icon textures, visibility/team flags and distance-scaled pulse fading.
// The elevation quad intentionally shares the main icon's texture after parameter overwrite.

void NameTagRenderer::drawIcons()
{
    const std::vector<NtDrawItem>& items = g_ntDrawFrame->items;
    if (items.size() == 0)
        return;

    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagVehicleIcons);   // as the base has it; arrows leave nametag_arrow set
    NtEffectPass effectPass(s_effect);

    for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
    {
        const NtDrawItem& item = *it;
        if (item.m_type != m_type)
            continue;
        if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
            continue;
        if (!ntFlag(item, 4))
            continue;
        if (!g_ntDrawFrame->mapOn && !ntFlag(item, 17)
            && !(ntFlag(item, 14) && item.m_arrowMode))
            continue;
        if (!item.m_inView && !(ntFlag(item, 5) && ntFlag(item, 14)))
            continue;
        if (!ntFlag(item, 16))
            continue;

        const IconMap::iterator icon = s_icons.find(item.m_icon);
        IconMap::iterator flashIcon = icon;
        if (item.m_callIcon != -1)
            flashIcon = s_icons.find(item.m_callIcon);
        if (icon == s_icons.end())
            continue;

        effectPass.begin();
        const NametagIcon* flash = 0;                                // [ebp-10h]
        const NametagIcon* second = 0;                               // [ebp-0Ch]
        if (flashIcon != s_icons.end())
            flash = &flashIcon->second;
        if (item.m_elevationIcon != -1)
        {
            const IconMap::iterator elevation = s_icons.find(item.m_elevationIcon);
            if (elevation != s_icons.end())
            {
                second = &elevation->second;
                s_texLayer0->setValue(second->texture, 0);           // overwritten just below
            }
        }
        s_texLayer0->setValue(icon->second.texture, 0);
        s_texLayer1->setValue(flash ? flash->texture : 0, 0);
        // [TEMP] one line per icon key the first time it is drawn: the key, the frame (cell column) and the texture size.
        {
            static int s_loggedKeys[256];
            static int s_loggedCount = 0;
            bool seen = false;
            for (int k = 0; k < s_loggedCount; ++k)
                seen = seen || s_loggedKeys[k] == item.m_icon;
            if (!seen && s_loggedCount < 256)
            {
                s_loggedKeys[s_loggedCount++] = item.m_icon;
                const int cell = icon->second.right - icon->second.left + 1;
                nametagsdflog::nametagSdfLog("icon draw key=0x%X frame=%d left=%d top=%d tex=%ux%u technique=nametag_vehicleIcons slot=%d",
                    item.m_icon, cell > 0 ? icon->second.left / cell : -1, icon->second.left, icon->second.top,
                    dx9rend::textureDims(icon->second.texture)[0], dx9rend::textureDims(icon->second.texture)[1], item.m_slot);
            }
        }

        Vec4 translation = ntTransformations(m_type)[item.m_slot];   // copied inline here
        const float invHalfHeight =
            1.0f / (ntRenderer()->getRenderView()->getViewport()[3] * 0.5f);
        const unsigned int iconWidth  = dx9rend::textureDims(icon->second.texture)[0];
        const unsigned int iconHeight = dx9rend::textureDims(icon->second.texture)[1];
        // [CHOSEN, not recovered] The lift is the texture height in layout pixels (texel scale k
        // removed) times the icon scale; retail lifts by the raw texture height (k = 1, scale 1).
        const int iconTexelScale = nametagTexelScale(icon->second.texture);
        if (!item.m_arrowMode || ntFlag(item, 3))
            translation.y = (static_cast<float>(iconHeight / iconTexelScale) * iconScreenScaleForKey(item.m_icon)
                             // [CHOSEN, not recovered] and the extra half height of a larger name
                             + (nametagRowScale() > 1.0f ? 8.0f * (nametagRowScale() - 1.0f) : 0.0f))
                            * invHalfHeight + translation.y;
        ntParameter(s_effect, "HealthBarTrans")
            ->setValue(&translation, 0);

        const float iconInvWidth  = 1.0f / static_cast<float>(iconWidth);
        const float iconInvHeight = 1.0f / static_cast<float>(iconHeight);
        float iconTexOffset[4];
        iconTexOffset[2] = 0.0f;
        iconTexOffset[3] = 0.0f;
        iconTexOffset[0] = icon->second.left * iconInvWidth;
        iconTexOffset[1] = icon->second.top * iconInvHeight;
        ntParameter(s_effect, "IconTexOffset")
            ->setValue(iconTexOffset, 0);

        ntSetFadeOutA(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);

        static Mat4 s_iconRotation;                                  // ds:102670C0 (guard ds:10267100)
        D3DXMatrixRotationZ(reinterpret_cast<D3DXMATRIX*>(&s_iconRotation),
                            ntFlag(item, 9) ? item.m_iconRotation : 0.0f);
        float iconRotation[4];
        iconRotation[0] = s_iconRotation.m[0];                       // _11
        iconRotation[1] = s_iconRotation.m[1];                       // _12
        iconRotation[2] = s_iconRotation.m[4];                       // _21
        iconRotation[3] = s_iconRotation.m[5];                       // _22
        ntParameter(s_effect, "IconRotation")
            ->setValue(iconRotation, 0);

        float crossFade = (1.0f - ntClamp(static_cast<float>(item.m_distance) /
                                              NametagManager::s_maxCallDistance, 0.0f, 1.0f) * 0.5f)
                          * g_ntDrawFrame->pulse;
        ntParameter(s_effect, "CrossFadeValue")
            ->setValue(&crossFade, 0);

        if (flash)
        {
            const float flashInvWidth =
                1.0f / static_cast<float>(dx9rend::textureDims(flash->texture)[0]);
            const float flashInvHeight =
                1.0f / static_cast<float>(dx9rend::textureDims(flash->texture)[1]);
            float flashScaleOffset[4];
            // [CHOSEN, not recovered] Corrected for different texel scales of the two textures;
            // equal (retail: both 1) leaves the retail ratio.
            const float texelRatio =
                static_cast<float>(nametagTexelScale(flash->texture)) / static_cast<float>(iconTexelScale);
            flashScaleOffset[0] = flashInvWidth / iconInvWidth * texelRatio;
            flashScaleOffset[1] = flashInvHeight / iconInvHeight * texelRatio;
            flashScaleOffset[2] = flash->left * flashInvWidth;
            flashScaleOffset[3] = flash->top * flashInvHeight;
            ntParameter(s_effect, "IconFlashTexScaleOffset")
                ->setValue(flashScaleOffset, 0);
        }

        const int colorIndex1 = ntFlag(item, 12) ? 0 : item.m_colorIndex;
        ntParameter(s_effect, "ColorIndex1")
            ->setInt(colorIndex1);
        if (ntFlag(item, 11) || item.m_flashColorIndex == -1)
            ntParameter(s_effect, "ColorIndex2")
                ->setInt(colorIndex1);
        else if (item.m_callIcon == -1)
            ntParameter(s_effect, "ColorIndex2")
                ->setInt(item.m_flashColorIndex);
        else
            ntParameter(s_effect, "ColorIndex2")
                ->setInt(0);

        ntIconMipFilter(iconTexelScale);           // [CHOSEN, not recovered]
        dx9rend::vertexBufferBindStream(icon->second.vertexBuffer, 0);
        dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
        if (second)
        {
            dx9rend::vertexBufferBindStream(second->vertexBuffer, 0);
            dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
        }
    }
    effectPass.end();
}

// draw engineer armour bars, then 3D-map supply icons, over one item list.
// Keep the per-seat template tests, discarded icon lookup and repair x += height * 0.0f;
// the latter preserves NaN behaviour. getDefaultVehicle() is not null-tested in retail.
// [UNRESOLVED] the folded function-static guard has no observable storage.
// PE 0x101B33A0 (listing read: both parts' call order, branches, constants 0.5/16/32/0.33/0.0 and the
// unsigned-to-float width/height conversions match)
void NameTagRenderer::drawArmorBarsAndVehicleIcons()
{
    if (!g_ntDrawFrame->hasViewer)
        return;

    const std::vector<NtDrawItem>& items = g_ntDrawFrame->items;
    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagHealthbar);

    // part 1: armour bars
    if (s_bars.size() != 0 && g_ntDrawFrame->armourBars)
    {
        const BarMap::iterator bar = s_bars.find(kICArmorBar);       // unchecked
        dx9rend::effectBegin(s_effect);
        dx9rend::effectBeginPass(s_effect, 0);
        s_texLayer0->setValue(bar->second.full.texture, 0);
        s_texLayer1->setValue(bar->second.empty.texture, 0);
        float noCrossFade = 0.0f;                                    // [ebp-18h]
        ntParameter(s_effect, "CrossFadeValue")
            ->setValue(&noCrossFade, 0);
        ntParameter(s_effect, "ColorIndex1")
            ->setInt(0);
        ntParameter(s_effect, "ColorIndex2")
            ->setInt(0);

        for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
        {
            if (m_type != 0)
                continue;
            const NtDrawItem& item = *it;
            if (item.m_type != 0)
                continue;
            if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
                continue;
            const float armour = item.armour;
            if (!(armour < 0.5f))
                continue;

            Vec4 translation = ntTransformations(m_type)[item.m_slot];
            const float invHalfHeight =
                1.0f / (ntRenderer()->getRenderView()->getViewport()[3] * 0.5f);
            const int fillStart = bar->second.fillStart;
            const int fillRange = bar->second.fillEnd - fillStart;
            translation.y = translation.y - invHalfHeight * (16.0f * nametagRowScale());    // [CHOSEN]
            float armourValue = (fillRange * armour + fillStart) / bar->second.width;
            ntParameter(s_effect, "HealthValue")
                ->setValue(&armourValue, 0);
            ntParameter(s_effect, "HealthBarTrans")
                ->setValue(&translation, 0);
            ntSetFadeOutA(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);
            dx9rend::vertexBufferBindStream(bar->second.full.vertexBuffer, 0);
            dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
        }
        dx9rend::effectEnd(s_effect);
    }

    // part 2: the medic / repair / ammo icons over supply vehicles
    if (s_icons.size() == 0 || !g_ntDrawFrame->mapOn)           // dword_102670AC, +0x58
        return;

    const IconMap::iterator medicIcon  = s_icons.find(kICVehicleMedic);    // [ebp-50h]
    const IconMap::iterator repairIcon = s_icons.find(kICVehicleRepair);   // [ebp-64h]
    const IconMap::iterator ammoIcon   = s_icons.find(kICVehicleAmmo);     // [ebp-60h]
    // [CHOSEN, not recovered] vsNametag_vehicleIcons in Nametag.fx divides the clip-space quad's y
    // by fAspectComp, rotates it by IconRotation and multiplies y back, which is a true rotation in
    // pixels only when fAspectComp is the viewport's width / height. Retail never sets it, so the
    // shader's 4.0/3.0 stretches rotated icons on every other viewport shape. Set it to the real
    // aspect before the technique begins; at 4:3 it is the shader's own value. An effect without
    // the variable is left as it is. Retail fix: "Rotated nametag icons keep their shape on
    // viewports that are not 4:3" (docs/retail-fixes.md).
    {
        const float* const viewport = ntRenderer()->getRenderView()->getViewport();
        dx9rend::effectSetFloatByName(s_effect, "fAspectComp", viewport[2] / viewport[3]);
    }

    dx9rend::effectSetTechniqueByName(s_effect, ntNameNametagVehicleIcons);
    NtEffectPass effectPass(s_effect);

    for (const NtDrawItem *it = items.empty() ? 0 : &items[0], *const end = it + items.size(); it != end; ++it)
    {
        if (m_type != 0)
            continue;
        const NtDrawItem& item = *it;
        if (item.m_type != 0)
            continue;
        if (!ownsSlot(item.m_slot))               // [CHOSEN, not recovered] max players
            continue;
        for (unsigned int seat = 0; seat < item.seatCount; ++seat)
        {
            bool medic = false;                                      // bl
            bool repair = false;                                     // [ebp-9]
            bool ammo = false;                                       // [ebp-1]
            IconMap::iterator icon;
            if (item.m_callIcon != -1)
                icon = s_icons.find(item.m_callIcon);                // dead - overwritten below
            switch (g_ntDrawFrame->seatKits[item.firstSeat + seat])
            {
            case kKitSupport:
                icon = ammoIcon;
                ammo = true;
                break;
            case kKitEngineer:
                icon = repairIcon;
                repair = true;
                break;
            case kKitMedic:
                icon = medicIcon;
                medic = true;
                break;
            default:
                icon = s_icons.find(-1);
                break;
            }
            if (icon == s_icons.end())                               // dword_102670A8, the head
                continue;

            effectPass.begin();
            s_texLayer0->setValue(icon->second.texture, 0);
            s_texLayer1->setValue(0, 0);

            Vec4 translation = ntTransformations(m_type)[item.m_slot];
            const float invHalfHeight =
                1.0f / (ntRenderer()->getRenderView()->getViewport()[3] * 0.5f);
            const unsigned int iconWidth = dx9rend::textureDims(icon->second.texture)[0];
            // [CHOSEN, not recovered] The 32/16 px offsets grow with openbf2.hud.3d.miscicons.kitScale
            // (1 = retail) so the bigger icons do not overlap, and with openbf2.hud.3d.iconFollowHud
            // by the HUD factor like the icons. The drop takes the larger of this and the row scale,
            // so the factor is applied once.
            const float offsetScale = iconScreenScaleForKey(kICVehicleMedic);
            // flt_10221E4C; the drop also clears a larger name tag and its bars.
            const float dropScale = offsetScale > nametagRowScale() ? offsetScale : nametagRowScale();
            translation.y = translation.y - invHalfHeight * (32.0f * dropScale);
            if (medic)
                translation.x = translation.x - invHalfHeight * (16.0f * offsetScale);
            else if (repair)
                translation.x = invHalfHeight * 0.0f + translation.x;   // adds zero
            else if (ammo)
                translation.x = invHalfHeight * (16.0f * offsetScale) + translation.x;
            ntParameter(s_effect, "HealthBarTrans")
                ->setValue(&translation, 0);

            float iconRotation[4];                                   // see the guard note above
            iconRotation[0] = 1.0f;
            iconRotation[1] = 0.0f;
            iconRotation[2] = 0.0f;
            iconRotation[3] = 1.0f;
            ntParameter(s_effect, "IconRotation")
                ->setValue(iconRotation, 0);
            float noCrossFade = 0.0f;                                // [ebp-5Ch]
            ntParameter(s_effect, "CrossFadeValue")
                ->setValue(&noCrossFade, 0);
            ntParameter(s_effect, "ColorIndex1")
                ->setInt(0);
            ntParameter(s_effect, "ColorIndex2")
                ->setInt(0);
            ntSetFadeOutA(s_effect, item.m_viewDistance, m_fadeStart, m_fadeEnd);

            const unsigned int iconHeight = dx9rend::textureDims(icon->second.texture)[1];
            float iconTexOffset[4];
            iconTexOffset[2] = 0.0f;
            iconTexOffset[3] = 0.0f;
            iconTexOffset[0] = 1.0f / static_cast<float>(iconWidth) * icon->second.left;
            iconTexOffset[1] = 1.0f / static_cast<float>(iconHeight) * icon->second.top;
            ntParameter(s_effect, "IconTexOffset")
                ->setValue(iconTexOffset, 0);

            ntIconMipFilter(nametagTexelScale(icon->second.texture));   // [CHOSEN, not recovered]
            dx9rend::vertexBufferBindStream(icon->second.vertexBuffer, 0);
            dx9rend::rendererDrawPrimitive(2, D3DPT_TRIANGLELIST, 0);
        }
    }
    effectPass.end();
}

// s_bars.find (0x101B4D40) and s_icons.find (0x101B4CD0) are the std::map finds above; no body here.

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9

#endif // GEOM_NAMETAGRENDERERDRAW_INL
