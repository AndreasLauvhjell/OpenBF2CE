#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// HUD pointer positioning and routing. [INFERRED] Source split.
#include "BF2HudManager.h"
#if !defined(_MSC_VER) || !defined(_M_IX86)
#include "../Math/PortableX87.h"
#endif
#if !DEDICATED
#include "Ref2System.h"
#include "HudAmmo.h"
#include "Bf2PictureNode.h"
#include "Bf2SplitNode.h"
#include "Bf2TransformListNode.h"
#include "Bf2TransformNode.h"
#include "HudFreeAimRose.h"
#include "../External/BFMeme/TypeDescriptor.h"         // isKind walks the type chain
#include "../Game/Main/BF2FreeAim.h"
#include "../RendMisc/IRenderView.h"
#include "../Game/TempFreeAimLog.h"                      // [TEMP] free aim log
#include "../External/BFMeme/MovePointer.h"
#include "../External/BFMeme/Stream.h"
#include <new>
#include <vector>
namespace dice { namespace hfe { namespace hud {
// [CHOSEN, not recovered] Free aim: the comm roses open around the aim (HudFreeAimRose.h).
namespace freeaimrose {
namespace {
float s_shiftX = 0.0f;
float s_shiftY = 0.0f;
int s_nodes = 0;            // positions written by the last open

// The split nodes the Communication HUD scripts create for the roses and the spotted menu.
const char* const kRoses[] = { "RadioRose", "RadioVehicleRose", "SquadRose", "SquadLeaderRose",
                               "CommanderRose", "SpottedMenu" };

// What a node had before the last shift, so a shift never adds up over several openings.
struct Placed {
    const void* node;
    float x, y;             // without free aim
    float setX, setY;       // as last written
};
std::vector<Placed> s_placed;

bool isKind(meme::Object* object, meme::TypeDescriptor* wanted)
{
    for (meme::TypeDescriptor* type = object->getType(); type; type = type->getBaseType())
        if (type == wanted) return true;
    return false;
}

// Takes the node's present place and returns where it goes. A place that is not the one written last
// time is new (first opening, rebuilt HUD, or moved by its list) and becomes the unshifted one.
void place(const void* node, float& x, float& y)
{
    Placed* entry = nullptr;
    for (Placed& candidate : s_placed)
        if (candidate.node == node) { entry = &candidate; break; }
    if (!entry) {
        const Placed fresh = { node, x, y, x, y };
        s_placed.push_back(fresh);
        entry = &s_placed.back();
    } else if (x != entry->setX || y != entry->setY) {
        entry->x = x;
        entry->y = y;
    }
    x = entry->setX = entry->x + s_shiftX;
    y = entry->setY = entry->y + s_shiftY;
    ++s_nodes;
}

// Moves every positioned node of a sibling chain. A transform carries what is under it, except a
// transform list, which holds its own place.
void moveChain(meme::Node* node)
{
    for (; node; node = node->getChild(0)) {
        if (isKind(node, meme::Bf2SplitNode::getClassType())) {
            moveChain(node->getChild(1));
        } else if (isKind(node, meme::Bf2TransformNode::getClassType())) {
            auto* const transform = static_cast<meme::Bf2TransformNode*>(node);
            float x = transform->getPosition().x;
            float y = transform->getPosition().y;
            place(transform, x, y);
            transform->setPositionForHud(x, y);
            meme::Node* const child = transform->getChild(1);
            if (child && isKind(child, meme::Bf2TransformListNode::getClassType())) {
                auto* const list = static_cast<meme::Bf2TransformListNode*>(child);
                list->getPositionForHud(x, y);
                place(list, x, y);
                list->setPositionForHud(x, y);
            }
        }
    }
}

// Reads where the aim is now and puts all roses there. Without free aim they go back.
void open(menu::Ref2System* system)
{
    s_shiftX = 0.0f;
    s_shiftY = 0.0f;
    auto* const view = static_cast<dx9rend::IRenderView*>(system->getRenderView());
    if (view && freeaim::roseFollows()) {
        float x = 0.0f;
        float y = 0.0f;
        freeaim::aimOnScreen(x, y);
        s_shiftX = x * static_cast<float>(view->getOrthoWidth()) * 0.5f;
        s_shiftY = -y * static_cast<float>(view->getOrthoHeight()) * 0.5f;
    }
    s_nodes = 0;
    if (!freeaim::getEnabled() && s_placed.empty()) return;
    for (const char* name : kRoses) {
        meme::Object* const rose = system->findNamedObject(name);
        if (rose && isKind(rose, meme::Bf2SplitNode::getClassType()))
            moveChain(static_cast<meme::Bf2SplitNode*>(rose)->getChild(1));
    }
}
}

float shiftX() { return s_shiftX; }
float shiftY() { return s_shiftY; }
} // namespace freeaimrose

namespace {
float centerPointer(float center, float dimension)
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
    const float half=0.5f;
#if defined(_M_IX86)
    float result;
    __asm {
        fld dimension
        fmul half
        fsubr center
        fstp result
    }
    return result;
#else
    // [CHOSEN, not recovered] Legacy Windows fallback (MinGW, and MSVC native clients with explicit extended opt-in).
    return static_cast<float>(center - static_cast<double>(dimension) * half);
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    const float half=0.5f;
    float result;
    // [CHOSEN, not recovered] Preserve x87 extended centering before float store.
    result = bf2x87::center(center, dimension);
    return result;
#endif
}
float pointerDimension(int dimension) // 751200 fild and two equal float stores
{
#if defined(_WIN32) && (!defined(_MSC_VER) || !defined(BF2X87_CLIENT_FLOAT))
#if defined(_M_IX86)
    float result;
    __asm {
        fild dimension
        fstp result
    }
    return result;
#else
    // The int is exact in double; the single float rounding is the fstp's.
    return static_cast<float>(static_cast<double>(dimension));
#endif
#else
// [CHOSEN, not recovered] Apply the shared client numeric policy (docs/macos-port.md).
    float result;
    // [CHOSEN, not recovered] Preserve x87 signed FILD and float store.
    result = bf2x87::store(bf2x87::wide(dimension));
    return result;
#endif
}
}
// BF2.exe 0x007510C0
void BF2HudManager::enablePointer(std::intptr_t texture, int mode)
{
    menu::Ref2System* initialSystem=ref2System;
    m_field15c=true;
    if (!initialSystem) return;
    meme::Object* pointer=initialSystem->getPointerObject();
    if (mode==28) {
        meme::TypeDescriptor* actual=pointer->getType();
        if (actual!=meme::MovePointer::getClassType()) {
            meme::Object*& slot=ref2System->getPointerObject();
            meme::deleteObject(ref2System,slot);
            meme::TypeDescriptor* type=meme::MovePointer::getClassType();
            meme::Object*& replacement=ref2System->getPointerObject();
            meme::createObject(ref2System,replacement,type);
        }
    } else {
        meme::TypeDescriptor* actual=pointer->getType();
        if (actual!=meme::Pointer::getClassType()) {
            meme::Object*& slot=ref2System->getPointerObject();
            meme::deleteObject(ref2System,slot);
            meme::TypeDescriptor* type=meme::Pointer::getClassType();
            meme::Object*& replacement=ref2System->getPointerObject();
            meme::createObject(ref2System,replacement,type);
            // Constructor and virtual texture dispatch remain named, undefined
            // dependencies. No incomplete picture table/factory is supplied.
            void* allocation=::operator new(sizeof(meme::Bf2PictureNode));
            meme::Bf2PictureNode* graphic=allocation
                ? new(allocation) meme::Bf2PictureNode(nullptr) : nullptr;
            menu::Ref2System* system=ref2System;
            m_field258=graphic;
            static_cast<meme::Pointer*>(system->getPointerObject())->setGraphic(system,graphic);
        }
    }
    meme::dispatchPictureTexture(m_field258,texture); // no graphic-null guard, result ignored
    const bool enabled=m_field15c;
    static_cast<meme::Pointer*>(ref2System->getPointerObject())->setEnabled(enabled);
    HudAmmo* ammo=hudAmmo; // retail dereferences the owner unconditionally
    if (ammo->m_field0a4 && (mode==0 || mode==10)) {
        const float size=pointerDimension(ammo->m_field0a0);
        static_cast<meme::Pointer*>(ref2System->getPointerObject())->setSize(size,size);
    } else {
        const float width=m_field154, height=m_field158;
        static_cast<meme::Pointer*>(ref2System->getPointerObject())->setSize(width,height);
    }
    // [CHOSEN, not recovered] Free aim: the roses of modes 3-8 open around the aim. 30 and 31 are
    // not shifted, and clear a shift left from an earlier rose.
    if (mode>=3 && mode<=8) freeaimrose::open(ref2System);
    else if (mode==30 || mode==31) freeaimrose::s_shiftX = freeaimrose::s_shiftY = 0.0f;
    if (mode==4 || mode==5 || mode==3 || mode==7 || mode==8 || mode==30 || mode==31) {
        const float y=centerPointer(m_field1fc,ref2System->getHeight());
        const float x=centerPointer(m_field1f8,ref2System->getWidth());
        float* position=ref2System->getPointerPosition();
        position[0]=x+freeaimrose::shiftX();position[1]=y+freeaimrose::shiftY();
    } else if (mode==6) {
        const float y=centerPointer(m_field214,ref2System->getHeight());
        const float x=centerPointer(m_field210,ref2System->getWidth());
        float* position=ref2System->getPointerPosition();
        position[0]=x+freeaimrose::shiftX();position[1]=y+freeaimrose::shiftY();
    }
    if (mode>=3 && mode<=8 && freeaim::getEnabled()) {           // [TEMP] free aim log
        auto* const view = static_cast<dx9rend::IRenderView*>(ref2System->getRenderView());
        const float* const position = ref2System->getPointerPosition();
        if (view)
            tempfreeaim::rose(mode, freeaimrose::shiftX(), freeaimrose::shiftY(), position[0],
                              position[1], static_cast<float>(view->getOrthoWidth()),
                              static_cast<float>(view->getOrthoHeight()), freeaimrose::s_nodes);
    }
}
} } }
#endif
