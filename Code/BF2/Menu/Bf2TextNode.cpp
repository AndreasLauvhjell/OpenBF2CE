// Named HUD text node; drawing and streaming use the inherited text-node implementation. [INFERRED] Source placement.
#include "Bf2TextNode.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/System.h"
#include "Bf2Style.h"
#include "PaintKey.h"
#include "../Core/ClassManager.h"
#include "../Core/PerfCache.h"
#include "../GeomMisc/MenuRend/IQuadDrawer.h"
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace dice { namespace hfe { extern ClassManager* classManager; } }
namespace dice { namespace meme {
namespace {
char* cloneTextNodeName(const char* name)
{
    if (!name) return nullptr;
    const unsigned int bytes = static_cast<unsigned int>(std::strlen(name)) + 1;
    char* copy = static_cast<char*>(::operator new(bytes));
    std::memcpy(copy, name, bytes);
    return copy;
}
void releaseTextNodeName(char*& owned)
{
    ::operator delete(owned);
    owned = nullptr;
}

// [CHOSEN, not recovered] One recording per text node: unchanged text is appended again without the layout work.
struct TextPaintCache
{
    int recording;
    bool valid;
    unsigned long long key;
    unsigned long long seen;            // key of the previous paint
};
std::map<const void*, TextPaintCache>& textPaintCaches()
{
    static std::map<const void*, TextPaintCache> caches;
    return caches;
}
// Recording ids of destroyed nodes, reused by new nodes (a destructor never calls into RendDX9).
std::vector<int>& freeTextRecordings()
{
    static std::vector<int> ids;
    return ids;
}
void forgetTextNode(const void* node)
{
    const std::map<const void*, TextPaintCache>::iterator found = textPaintCaches().find(node);
    if (found == textPaintCaches().end()) return;
    freeTextRecordings().push_back(found->second.recording);
    textPaintCaches().erase(found);
}
hfe::geom::IQuadDrawer* textQuadDrawer()
{
    static hfe::geom::IQuadDrawer* drawer = nullptr;
    if (!drawer && hfe::classManager)
        drawer = static_cast<hfe::geom::IQuadDrawer*>(
            hfe::classManager->getSingleton(std::string("QuadDrawer")));
    return drawer;
}
// Everything the three BF2 text styles read while drawing. 0: do not record.
unsigned long long textPaintKey(System* system, Style* style, Data* data, const Rect* bounds,
                                const Rect* clip, RenderContext* context)
{
    if (!style) return 0;
    TypeDescriptor* const type = style->getType();
    if (type != Bf2Style::getClassType() && type != Bf2RightAlignedStyle::getClassType()
        && type != Bf2CenterAlignedStyle::getClassType())
        return 0;

    PaintKeyHash hash;
    hash.add(system);
    hash.add(*bounds);
    hash.add(clip != nullptr);
    if (clip) hash.add(*clip);
    hash.add(type);
    hash.bytes(style, style->getObjectSize());          // font, shadow, texture, wrap, scale
    if (!hashRenderContext(hash, context)) return 0;

    int length = 0;
    for (; length < 4096; ++length)
    {
        const int character = data->getCharacterElement(system, 0, length);
        if (!character) break;
        hash.add(character);
    }
    if (length == 0 || length == 4096) return 0;
    return hash.value;
}
}

// BF2.exe 0x007C24E0
Bf2TextNode::Bf2TextNode(const char* name) : m_name(nullptr)
{
    // The base has already cleared these three and built the shadow effect;
    // retail re-clears them anyway before the inlined setName.
    m_style = nullptr;
    m_string = nullptr;
    m_type = nullptr;
    releaseTextNodeName(m_name);
    m_name = cloneTextNodeName(name);
}
// BF2.exe 0x007C2480
Bf2TextNode::~Bf2TextNode()
{
    forgetTextNode(this);
    releaseTextNodeName(m_name);
}

// The base painter (7D39B0) with a recording around the draw.
void Bf2TextNode::paintSelf(System* system, const NodeState* state, const Rect* bounds,
                            const Rect* clip, RenderContext* context)
{
    hfe::geom::IQuadDrawer* const drawer =
        hfe::perfcache::on(hfe::perfcache::TextNodes) ? textQuadDrawer() : nullptr;
    // A text painted inside another recording (a minimap label) belongs to that recording.
    if (!drawer || drawer->isRecording() || !m_string || !m_type)
    {
        BfTextNode::paintSelf(system, state, bounds, clip, context);
        return;
    }
    if (static_cast<int>(m_type->getFloat(system)) != 0) return;

    Rect shifted = *bounds;
    shifted.y += 1.0f;                                  // as the base painter does
    const unsigned long long key = textPaintKey(system, m_style, m_string, &shifted, clip, context);
    if (!key)
    {
        BfTextNode::paintSelf(system, state, bounds, clip, context);
        return;
    }

    std::map<const void*, TextPaintCache>& caches = textPaintCaches();
    std::map<const void*, TextPaintCache>::iterator found = caches.find(this);
    if (found == caches.end())
    {
        TextPaintCache fresh = {0, false, 0, 0};
        if (!freeTextRecordings().empty())
        {
            fresh.recording = freeTextRecordings().back();
            freeTextRecordings().pop_back();
        }
        else
        {
            fresh.recording = drawer->createRecording();
        }
        found = caches.insert(std::make_pair(static_cast<const void*>(this), fresh)).first;
    }
    TextPaintCache& cache = found->second;

    if (cache.valid && cache.key == key && drawer->replayRecording(cache.recording))
    {
        const_cast<Rect*>(bounds)->y += 1.0f;           // the base painter leaves the rect shifted
        hfe::perfcache::skipped(hfe::perfcache::TextNodes);
        return;
    }
    hfe::perfcache::done(hfe::perfcache::TextNodes);
    // Record only a text that stayed the same for one paint; a changing number is never replayed.
    if (cache.seen != key)
    {
        cache.seen = key;
        cache.valid = false;
        BfTextNode::paintSelf(system, state, bounds, clip, context);
        return;
    }
    drawer->beginRecording(cache.recording);
    BfTextNode::paintSelf(system, state, bounds, clip, context);
    drawer->endRecording();
    cache.key = key;
    cache.valid = true;
}

// BF2.exe 0x007C25C0
TypeDescriptor* Bf2TextNode::getClassType()
{
    // Complete eight-slot metadata93619C; independent counter.
    // BF2.exe 0x007C24B0 addInstance.
    // BF2.exe 0x007C24C0 removeInstance.
    // BF2.exe 0x007C24D0 getInstanceCount.
    static ClassTypeDescriptor<Bf2TextNode, BfTextNode> type("dice::meme::Bf2TextNode");
    return &type;
}
TypeDescriptor* Bf2TextNode::getType() { return getClassType(); }
unsigned int Bf2TextNode::getObjectSize() { return sizeof(Bf2TextNode); }
namespace {
TypeDescriptor* const registeredBf2TextNodeType = Bf2TextNode::getClassType();
}

const char* Bf2TextNode::getName() { return m_name; }
bool Bf2TextNode::setName(const char* name)
{
    releaseTextNodeName(m_name); // the shipped free-before-copy aliasing defect
    m_name = cloneTextNodeName(name);
    return true;
}
bool Bf2TextNode::slot_0x24() { return true; }

// native +C8..+D8 accessors
bool Bf2TextNode::setStringDataForHud(Data* data)
{ m_string = data; return true; }
bool Bf2TextNode::setStyleForHud(Style* style)
{ m_style = style; return true; }
bool Bf2TextNode::setTypeDataForHud(Data* type)
{ m_type = type; return true; }
Data* Bf2TextNode::getStringDataForHud() { return m_string; }
Style* Bf2TextNode::getStyleForHud() { return m_style; }

#if defined(_M_IX86)
static_assert(sizeof(Bf2TextNode) == 28, "native Bf2TextNode storage");
static_assert(sizeof(ClassTypeDescriptor<Bf2TextNode, BfTextNode>) == 16,
    "Bf2TextNode metadata");
#endif
} }
#endif
