// [CHOSEN, not recovered] SDF name tags. Never compile separately: included at the end of
// NameTagRenderer.cpp, after NameTagRendererDraw.inl.
//
// Retail copies the name with a pixel font into a shared 512x1024 texture and draws one 16 pixel row
// per slot. This path draws the same row as quads: the rank icon from its own texture, then one quad
// per glyph of a signed distance field .dif font. The quads sit at the same slot anchor and use the
// manager's transformation, alpha and colour arrays, so position, fading, blinking and arrow mode
// are the retail ones. The shader is the mod's own Shaders/openbf2_nametag.fx; the retail
// Nametag.fx is not changed. One layout unit is one pixel of a 720 high screen, like the SDF chat
// text. Quads are written when a tag's text changes, never per frame.

#ifndef GEOM_NAMETAGRENDERERSDF_INL
#define GEOM_NAMETAGRENDERERSDF_INL

#ifdef BF2_IMAGE_RENDDX9

#include "NameTagRenderer.h"

#include "../External/base/cp1252.h"
#include "../Menu/DifFontMetadata.h"
#include "../../RendDX9Abi/EngineFile.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace dice {
namespace hfe {
namespace geom {

// GeomMisc/MenuRend/QuadDrawer.cpp: the tuning the SDF chat text uses (openbf2.hud.font.*).
void sdfTuningValues(float scale, float& outline, float& fill);

namespace {

// Per slot: quad 0 is the rank icon, quads 1.. are glyphs. The longest tag is
// "[1234m]  <31 characters>  [+7]"; spaces need no quad.
const int kSdfGlyphCapacity    = 48;
const int kSdfQuadsPerSlot     = 1 + kSdfGlyphCapacity;
const int kSdfVerticesPerSlot  = kSdfQuadsPerSlot * 4;
// The optional high resolution rank strip: the layout of Nametag/ranks.dds in bigger cells, A8R8G8B8
// with mips. Its own file name, so the retail name path keeps its 16 texel cells.
const char* const kSdfHdRankFile = "Menu/Nametag/openbf2_ranks.dds";
const char* const kSdfEffectFile = "Shaders/openbf2_nametag.fx";
const char* const kSdfEffectPath = "mods/xpack/shaders/openbf2_nametag";

struct SdfShared
{
    int                      state;          // 0 not tried, 1 loaded, -1 failed
    menu::DifFontMetadata*   metadata;
    dx9rend::EngineTexture*  fontTexture;
    dx9rend::Effect*         effect;
    dx9rend::EngineTexture*  rankSource;     // the system memory ranks texture of Nametags.setTexture
    dx9rend::EngineTexture*  rankTexture;    // its drawable copy
    float                    lineCentre;     // units from the line top to the middle of a capital
    bool                     reportedTruncation;
};

SdfShared   g_sdfShared = { 0, 0, 0, 0, 0, 0, 0.0f, false };
bool        g_nametagSdfEnabled = true;
std::string g_nametagSdfFont = "Fonts/ingameChatFontSdf_12.dif";
std::string g_nametagSdfGoodFont;            // the last font that loaded; kept if another cannot
float       g_flagDistanceFontSize = 0.0f;   // openbf2.hud.3d.flag.distanceFontSize
bool        g_flagDistanceCenter = true;     // openbf2.hud.3d.flag.distanceCenter
bool        g_nametagRankIconSquadColor = true; // openbf2.hud.3d.nametag.rankIconSquadColor
float       g_nametagRankIconSize = 0.0f;    // openbf2.hud.3d.nametag.rankIconSize, 0 = from the font

// The size in a font file name "<stem>_<digits>.dif"; 12 for a name of another shape.
int sdfFontSizeOf(const std::string& path)
{
    const std::string::size_type dot = path.rfind('.');
    std::string::size_type first = dot == std::string::npos ? 0 : dot;
    while (first > 0 && path[first - 1] >= '0' && path[first - 1] <= '9')
        --first;
    if (dot == std::string::npos || first == dot || first == 0 || path[first - 1] != '_')
        return 12;
    int size = 0;
    for (std::string::size_type i = first; i < dot && size < 1000; ++i)
        size = size * 10 + (path[i] - '0');
    return size;
}

void sdfReleaseFont()
{
    delete g_sdfShared.metadata;
    g_sdfShared.metadata = 0;
    if (g_sdfShared.fontTexture)
        releaseTexture(g_sdfShared.fontTexture);
    g_sdfShared.fontTexture = 0;
}

menu::DifGlyph* sdfFindGlyph(int code)
{
    menu::DifGlyph* glyph = g_sdfShared.metadata->findGlyph(code);
    if (!glyph && code >= 0x80 && code <= 0x9F)
        glyph = g_sdfShared.metadata->findGlyph(
            static_cast<int>(cp1252ByteToUnicode(static_cast<unsigned int>(code))));
    return glyph;
}

bool sdfLoadFont()
{
    const std::string& difPath = g_nametagSdfFont;
    const std::string::size_type dot = difPath.rfind('.');
    const std::string ddsPath = difPath.substr(0, dot) + ".dds";
    if (!::renddx9abi::engineFileExists(difPath) || !::renddx9abi::engineFileExists(ddsPath))
    {
        ::renddx9abi::logf("nametag-sdf: %s or its .dds is missing", difPath.c_str());
        return false;
    }
    ::renddx9abi::EngineFileData file = ::renddx9abi::readEngineFile(difPath.c_str());
    if (!file.ok())
        return false;
    menu::DifFontMetadata* const metadata = new menu::DifFontMetadata();
    const bool parsed = metadata->parse(reinterpret_cast<const char*>(file.data), file.size);
    ::renddx9abi::freeEngineFile(file);
    if (!parsed)
    {
        ::renddx9abi::logf("nametag-sdf: %s holds no glyph table", difPath.c_str());
        delete metadata;
        return false;
    }
    // Loaded the way the menu loads its font textures: mip class 1, managed.
    const int savedMipClass = dx9rend::textureManagerSwapDefaultMipClass(1);
    const int savedManaged = dx9rend::textureManagerSwapManaged(1);
    dx9rend::EngineTexture* const texture =
        static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(ddsPath));
    dx9rend::textureManagerSwapManaged(savedManaged);
    dx9rend::textureManagerSwapDefaultMipClass(savedMipClass);
    if (!texture)
    {
        ::renddx9abi::logf("nametag-sdf: %s did not load", ddsPath.c_str());
        delete metadata;
        return false;
    }
    g_sdfShared.metadata = metadata;
    g_sdfShared.fontTexture = texture;
    g_nametagSdfGoodFont = difPath;
    const menu::DifGlyph* const capital = sdfFindGlyph('H');
    g_sdfShared.lineCentre = capital
        ? std::floor(capital->verticalOffset) + static_cast<float>(capital->y1 - capital->y0) * 0.5f
        : metadata->getLineHeight() * 0.5f;
    ::renddx9abi::logf("nametag-sdf: font %s loaded, texture %ux%u for a %ux%u table",
                       difPath.c_str(), dx9rend::textureDims(texture)[0],
                       dx9rend::textureDims(texture)[1], metadata->getTextureWidth(),
                       metadata->getTextureHeight());
    return true;
}

bool sdfLoadEffect()
{
    if (g_sdfShared.effect)
        return true;
    if (!::renddx9abi::engineFileExists(std::string(kSdfEffectFile)))
    {
        ::renddx9abi::logf("nametag-sdf: %s is missing", kSdfEffectFile);
        return false;
    }
    dx9rend::Effect* const effect = static_cast<dx9rend::Effect*>(
        dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, kSdfEffectPath));
    if (!effect || !dx9rend::effectHasTechnique(effect, std::string("nametag_sdf"))
        || !dx9rend::effectHasTechnique(effect, std::string("nametag_sdfrank")))
    {
        ::renddx9abi::logf("nametag-sdf: %s did not compile or lacks a technique", kSdfEffectFile);
        if (effect)
            dx9rend::effectRelease(effect);
        return false;
    }
    g_sdfShared.effect = effect;
    return true;
}

// The drawable copy of the rank texture. Retail loads it into system memory, because it only ever
// copies texels out of it, so it cannot be drawn with directly. Only 32 bit art, as the retail copy
// into the A8R8G8B8 name texture already requires.
dx9rend::EngineTexture* sdfRankTexture(dx9rend::EngineTexture* source)
{
    if (source == g_sdfShared.rankSource)
        return g_sdfShared.rankTexture;
    if (g_sdfShared.rankTexture)
        releaseTexture(g_sdfShared.rankTexture);
    if (g_sdfShared.rankSource)
        releaseTexture(g_sdfShared.rankSource);
    g_sdfShared.rankTexture = 0;
    g_sdfShared.rankSource = source;
    dx9rend::textureAddRef(source);

    if (::renddx9abi::engineFileExists(std::string(kSdfHdRankFile)))
    {
        // Loaded like the font: mip class 1, managed. bufferItemSdf finds the cell scale from its height.
        const int savedMipClass = dx9rend::textureManagerSwapDefaultMipClass(1);
        const int savedHdManaged = dx9rend::textureManagerSwapManaged(1);
        dx9rend::EngineTexture* const hd = static_cast<dx9rend::EngineTexture*>(
            dx9rend::textureManagerGetTexture(std::string(kSdfHdRankFile)));
        dx9rend::textureManagerSwapManaged(savedHdManaged);
        dx9rend::textureManagerSwapDefaultMipClass(savedMipClass);
        if (hd)
        {
            g_sdfShared.rankTexture = hd;
            ::renddx9abi::logf("nametag-sdf: rank strip %s, %ux%u, %u mips", kSdfHdRankFile,
                               dx9rend::textureDims(hd)[0], dx9rend::textureDims(hd)[1], hd->mipLevels);
            return hd;
        }
        ::renddx9abi::logf("nametag-sdf: %s did not load, using the retail rank art", kSdfHdRankFile);
    }
    else
    {
        ::renddx9abi::logf("nametag-sdf: %s is missing, using the retail rank art", kSdfHdRankFile);
    }

    if (source->format != D3DFMT_A8R8G8B8 && source->format != D3DFMT_X8R8G8B8)
    {
        ::renddx9abi::logf("nametag-sdf: the rank texture has format %u, not 32 bit; no rank icons",
                           source->format);
        return 0;
    }
    const unsigned int width = dx9rend::textureDims(source)[0];
    const unsigned int height = dx9rend::textureDims(source)[1];
    const int savedManaged = dx9rend::textureManagerSwapManaged(1);
    dx9rend::EngineTexture* const copy = static_cast<dx9rend::EngineTexture*>(
        dx9rend::textureManagerCreateEmpty(width, height, source->format, 1, 0, 0));
    dx9rend::textureManagerSwapManaged(savedManaged);
    if (!copy)
        return 0;
    dx9rend::TextureLockRecord* const from = dx9rend::textureLock(source, 0, 0x7FFFFFFFu);
    dx9rend::TextureLockRecord* const to = dx9rend::textureLock(copy, 0, 0x7FFFFFFFu);
    if (from && to && from->pBits && to->pBits)
        std::memcpy(to->pBits, from->pBits, static_cast<size_t>(width) * height * 4);
    if (to)
        dx9rend::textureUnlock(copy, to);
    if (from)
        dx9rend::textureUnlock(source, from);
    g_sdfShared.rankTexture = copy;
    ::renddx9abi::logf("nametag-sdf: rank texture %ux%u copied", width, height);
    return copy;
}

void sdfSetQuad(NametagVertex* v, float left, float top, float right, float bottom,
                float u0, float v0, float u1, float v1)
{
    setVertex(v[0], left, top, 0.0f, u0, v0);
    setVertex(v[1], right, top, 0.0f, u1, v0);
    setVertex(v[2], left, bottom, 0.0f, u0, v1);
    setVertex(v[3], right, bottom, 0.0f, u1, v1);
}

} // anonymous namespace

struct NameTagRenderer::SdfBlock
{
    void*         vertexBuffer;
    void*         indexBuffer;               // all rank quads first, then all glyph quads
    int           dirtyFirst;                // slot range to upload; first > last = none
    int           dirtyLast;
    NametagVertex vertices[SlotCapacity * kSdfVerticesPerSlot];
};

bool nametagSdfEnabled() { return g_nametagSdfEnabled; }

void setNametagSdfEnabled(bool enabled)
{
    g_nametagSdfEnabled = enabled;
    if (enabled && g_sdfShared.state < 0)
        g_sdfShared.state = 0;                // try again, for example after a map change
}

const std::string& nametagSdfFont() { return g_nametagSdfFont; }

void setNametagSdfFont(const std::string& path)
{
    if (path.empty() || path == g_nametagSdfFont)
        return;
    g_nametagSdfFont = path;
    sdfReleaseFont();
    g_sdfShared.state = 0;
}

int nametagSdfFontSize() { return sdfFontSizeOf(g_nametagSdfFont); }

void setNametagSdfFontSize(int size)
{
    if (size != 8 && size != 12 && size != 16)
        return;
    char path[48];
    std::sprintf(path, "Fonts/ingameChatFontSdf_%d.dif", size);
    setNametagSdfFont(path);
}

float flagDistanceFontSize() { return g_flagDistanceFontSize; }

void setFlagDistanceFontSize(float size)
{
    g_flagDistanceFontSize = size > 0.0f ? (size < 4.0f ? 4.0f : size < 64.0f ? size : 64.0f) : 0.0f;
}

bool flagDistanceCenter() { return g_flagDistanceCenter; }

void setFlagDistanceCenter(bool center) { g_flagDistanceCenter = center; }

bool nametagRankIconSquadColor() { return g_nametagRankIconSquadColor; }

void setNametagRankIconSquadColor(bool enabled) { g_nametagRankIconSquadColor = enabled; }

float nametagRankIconSize() { return g_nametagRankIconSize; }

void setNametagRankIconSize(float units)
{
    g_nametagRankIconSize = units > 0.0f ? (units < 64.0f ? units : 64.0f) : 0.0f;
}

float nametagFontRankUnits()
{
    const int size = nametagSdfFontSize();
    return size == 8 ? 12.0f : size == 16 ? 24.0f : 16.0f;
}

float nametagRankUnits()
{
    return g_nametagRankIconSize > 0.0f ? g_nametagRankIconSize : nametagFontRankUnits();
}

bool nametagSdfActive()
{
    if (!g_nametagSdfEnabled)
        return false;
    if (g_sdfShared.state == 0)
    {
        if (!dx9rend::g_shaderManager || !dx9rend::rendererGetRenderView())
            return false;
        bool loaded = sdfLoadEffect() && (g_sdfShared.metadata || sdfLoadFont());
        if (!loaded && g_sdfShared.effect && !g_nametagSdfGoodFont.empty()
            && g_nametagSdfFont != g_nametagSdfGoodFont)
        {
            ::renddx9abi::logf("nametag-sdf: %s cannot load, keeping %s", g_nametagSdfFont.c_str(),
                               g_nametagSdfGoodFont.c_str());
            g_nametagSdfFont = g_nametagSdfGoodFont;
            loaded = sdfLoadFont();
        }
        g_sdfShared.state = loaded ? 1 : -1;
        if (g_sdfShared.state < 0)
            ::renddx9abi::logf("nametag-sdf: off, the retail name texture is used");
    }
    return g_sdfShared.state > 0;
}

float nametagRowScale()
{
    if (!nametagSdfActive() || !dx9rend::rendererGetRenderView())
        return nametagTextScale();
    // [CHOSEN, not recovered] The HUD canvas factor, shared with the HUD-following icons
    // (was screen height / 720; equal on 16:9 and wider).
    return nametagHudFactor() * nametagTextScale();
}

void NameTagRenderer::releaseSdfShared()
{
    sdfReleaseFont();
    if (g_sdfShared.rankTexture)
        releaseTexture(g_sdfShared.rankTexture);
    if (g_sdfShared.rankSource)
        releaseTexture(g_sdfShared.rankSource);
    if (g_sdfShared.effect)
        dx9rend::effectRelease(g_sdfShared.effect);
    g_sdfShared.rankTexture = 0;
    g_sdfShared.rankSource = 0;
    g_sdfShared.effect = 0;
    g_sdfShared.state = 0;
}

NameTagRenderer::SdfBlock* NameTagRenderer::sdfBlock()
{
    if (m_sdf)
        return m_sdf;
    SdfBlock* const block = new SdfBlock;
    std::memset(block->vertices, 0, sizeof(block->vertices));
    for (int slot = 0; slot < SlotCapacity; ++slot)
        for (int i = 0; i < kSdfVerticesPerSlot; ++i)
            block->vertices[slot * kSdfVerticesPerSlot + i].slot = static_cast<short>(slot);
    block->vertexBuffer = dx9rend::bufferManagerCreateVertexBuffer(
        static_cast<unsigned int>(m_slotCount * kSdfVerticesPerSlot), sizeof(NametagVertex),
        D3DUSAGE_WRITEONLY, "NametagRendererSdf");
    block->indexBuffer = dx9rend::bufferManagerCreateIndexBuffer(
        static_cast<unsigned int>(m_slotCount * kSdfQuadsPerSlot * 6), D3DUSAGE_WRITEONLY,
        D3DFMT_INDEX16);
    unsigned short* indices = static_cast<unsigned short*>(
        dx9rend::indexBufferLock(block->indexBuffer, 0, 0, 0));
    if (indices)
    {
        static const int kCorner[6] = { 0, 1, 2, 1, 2, 3 };
        for (int slot = 0; slot < m_slotCount; ++slot)
            for (int i = 0; i < 6; ++i)
                *indices++ = static_cast<unsigned short>(slot * kSdfVerticesPerSlot + kCorner[i]);
        for (int slot = 0; slot < m_slotCount; ++slot)
            for (int quad = 1; quad < kSdfQuadsPerSlot; ++quad)
                for (int i = 0; i < 6; ++i)
                    *indices++ = static_cast<unsigned short>(slot * kSdfVerticesPerSlot + quad * 4
                                                             + kCorner[i]);
    }
    dx9rend::indexBufferUnlock(block->indexBuffer);
    block->dirtyFirst = 0;                    // the new buffer holds nothing yet
    block->dirtyLast = m_slotCount - 1;
    m_sdf = block;
    return block;
}

void NameTagRenderer::destroySdfBlock()
{
    if (!m_sdf)
        return;
    dx9rend::vertexBufferRelease(m_sdf->vertexBuffer);
    dx9rend::indexBufferRelease(m_sdf->indexBuffer);
    delete m_sdf;
    m_sdf = 0;
}

void NameTagRenderer::bufferItemSdf(NametagItem& item, bool rebuildText)
{
    const int slot = localSlot(item.m_slot);
    if (slot < 0 || slot >= m_slotCount)
        return;
    SdfBlock& block = *sdfBlock();
    NametagVertex* const row = block.vertices + slot * kSdfVerticesPerSlot;

    if (rebuildText)
    {
        for (int i = 0; i < kSdfVerticesPerSlot; ++i)
            setVertex(row[i], 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);     // unused quads have no area

        const float* const viewport = dx9rend::rendererGetRenderView()->getViewport();
        const float toClipX = 1.0f / (viewport[2] * 0.5f);
        const float toClipY = 1.0f / (viewport[3] * 0.5f);
        const float scale = nametagRowScale();                    // pixels per unit

        // The rank icon, chosen as the retail copy chooses it. Ranks 0 and 1 reserve no width.
        dx9rend::EngineTexture* rankTexture = 0;
        const NametagIcon* rank = 0;
        const int rankIcon = item.m_rankIcon;
        if (((item.m_flags >> 1) & 1) != 0 && rankIcon != -1)
        {
            IconMap::iterator it = s_icons.find(rankIcon);
            if (it == s_icons.end() && s_icons.size() != 0)
                it = s_icons.begin();
            if (it != s_icons.end() && it->first > 1 && it->second.texture)
            {
                rank = &it->second;
                rankTexture = sdfRankTexture(it->second.texture);
            }
        }
        const float iconUnits = rankTexture ? nametagRankUnits() : 0.0f;

        // A control point's distance can have its own size.
        const bool flagLabel = item.m_type == TTObject && (item.m_flags & NIF_ControlPoint) != 0;
        const float textUnit = flagLabel && g_flagDistanceFontSize > 0.0f
            ? scale * g_flagDistanceFontSize / static_cast<float>(nametagSdfFontSize())
            : scale;                                              // pixels per font unit

        // Lay the text out in units, from a pen at 0, as the chat list advances it.
        struct Placed { const menu::DifGlyph* glyph; float x; };
        Placed placed[kSdfGlyphCapacity];
        int count = 0;
        float pen = 0.0f;
        if (!item.m_arrowMode || ((item.m_flags >> 3) & 1) != 0)
        {
            int previous = 0;
            const std::string& name = item.m_name;
            // Spaces at the ends take no part in the centring: an object tag without a name is
            // "   [12m]", which would stand right of its icon.
            std::string::size_type begin = 0;
            std::string::size_type end = 0;
            while (end < name.size() && name[end] != '\0')
                ++end;
            if (!flagLabel || g_flagDistanceCenter)
            {
                while (begin < end && name[begin] == ' ')
                    ++begin;
                while (end > begin && name[end - 1] == ' ')
                    --end;
            }
            for (std::string::size_type i = begin; i < end; ++i)
            {
                const int code = static_cast<unsigned char>(name[i]);
                const menu::DifGlyph* const glyph = sdfFindGlyph(code);
                if (!glyph)
                {
                    previous = 0;
                    continue;
                }
                const float kerning =
                    previous ? g_sdfShared.metadata->getKerning(previous, code) : 0.0f;
                pen += std::floor(glyph->leftBearing + kerning + 0.5f);
                if (code != 32 && glyph->x1 > glyph->x0 && glyph->y1 > glyph->y0)
                {
                    if (count < kSdfGlyphCapacity)
                    {
                        placed[count].glyph = glyph;
                        placed[count].x = pen;
                        ++count;
                    }
                    else if (!g_sdfShared.reportedTruncation)
                    {
                        g_sdfShared.reportedTruncation = true;
                        ::renddx9abi::logf("nametag-sdf: tag cut at %d glyphs: %s",
                                           kSdfGlyphCapacity, name.c_str());
                    }
                }
                pen += glyph->width + glyph->rightBearing + 1.0f;     // +1: room for the outline
                previous = code;
            }
        }

        // Centred on the anchor like the retail row; whole pixel left and top edges.
        const float originX = -std::floor((iconUnits * scale + pen * textUnit) * 0.5f);
        m_rowHalfWidth[slot] = -originX;
        if (rankTexture)
        {
            const int cellBottom = rank->bottom + 1;
            int texelScale = cellBottom > 0
                ? (static_cast<int>(dx9rend::textureDims(rankTexture)[1]) + cellBottom / 2) / cellBottom
                : 1;
            if (texelScale < 1)
                texelScale = 1;
            const float u = static_cast<float>(texelScale) / dx9rend::textureDims(rankTexture)[0];
            const float v = static_cast<float>(texelScale) / dx9rend::textureDims(rankTexture)[1];
            const float half = nametagRankUnits() * 0.5f * scale;
            sdfSetQuad(row, originX * toClipX, half * toClipY,
                       (originX + nametagRankUnits() * scale) * toClipX, -half * toClipY,
                       rank->left * u, rank->top * v, (rank->right + 1) * u, cellBottom * v);
        }

        if (count)
        {
            const float u = 1.0f / g_sdfShared.metadata->getTextureWidth();
            const float v = 1.0f / g_sdfShared.metadata->getTextureHeight();
            const float textX = originX + iconUnits * scale;
            for (int i = 0; i < count; ++i)
            {
                const menu::DifGlyph& glyph = *placed[i].glyph;
                const float left = std::floor(textX + placed[i].x * textUnit + 0.5f);
                const float down = std::floor(
                    (std::floor(glyph.verticalOffset) - g_sdfShared.lineCentre) * textUnit + 0.5f);
                const float right = left + (glyph.x1 - glyph.x0) * textUnit;
                const float bottom = down + (glyph.y1 - glyph.y0) * textUnit;
                sdfSetQuad(row + (1 + i) * 4, left * toClipX, -down * toClipY, right * toClipX,
                           -bottom * toClipY, glyph.x0 * u, glyph.y0 * v, glyph.x1 * u,
                           glyph.y1 * v);
            }
        }
    }

    // Colour indices, as the retail row: the icon takes 3 (colour-3 soldiers) or 0, the text the
    // item's pair.
    const short iconColor =
        (g_nametagRankIconSquadColor && m_type == 0 && item.m_colorIndex == 3) ? 3 : 0;
    const short first = static_cast<short>(item.m_colorIndex);
    const short second = static_cast<short>(item.m_flashColorIndex != -1 ? item.m_flashColorIndex
                                                                         : item.m_colorIndex);
    for (int i = 0; i < kSdfVerticesPerSlot; ++i)
    {
        row[i].colorIndex1 = i < 4 ? iconColor : first;
        row[i].colorIndex2 = i < 4 ? iconColor : second;
    }

    if (block.dirtyFirst > block.dirtyLast)
        block.dirtyFirst = block.dirtyLast = slot;
    else if (slot < block.dirtyFirst)
        block.dirtyFirst = slot;
    else if (slot > block.dirtyLast)
        block.dirtyLast = slot;
}

void NameTagRenderer::drawNamesSdf()
{
    if (!m_sdf)
        return;
    SdfBlock& block = *m_sdf;
    if (block.dirtyFirst <= block.dirtyLast)
    {
        const unsigned int offset =
            static_cast<unsigned int>(block.dirtyFirst * kSdfVerticesPerSlot);
        const unsigned int count = static_cast<unsigned int>(
            (block.dirtyLast - block.dirtyFirst + 1) * kSdfVerticesPerSlot);
        void* const vertices = dx9rend::vertexBufferLock(block.vertexBuffer, offset, count, 0);
        if (vertices)
        {
            std::memcpy(vertices, block.vertices + offset, count * sizeof(NametagVertex));
            dx9rend::vertexBufferUnlock(block.vertexBuffer);
            block.dirtyFirst = 1;
            block.dirtyLast = 0;
        }
    }

    dx9rend::Effect* const effect = g_sdfShared.effect;
    const float* const viewport = ntRenderer()->getRenderView()->getViewport();
    float outline = 0.0f;
    float fill = 0.0f;
    sdfTuningValues(viewport[3] / 720.0f, outline, fill);

    // Pass 0 draws the rank icons, pass 1 the text.
    for (int pass = 0; pass < 2; ++pass)
    {
        dx9rend::EngineTexture* const texture =
            pass == 0 ? g_sdfShared.rankTexture : g_sdfShared.fontTexture;
        if (!texture)
            continue;
        dx9rend::effectSetTechniqueByName(effect,
                                          std::string(pass == 0 ? "nametag_sdfrank" : "nametag_sdf"));
        dx9rend::effectBegin(effect);
        dx9rend::effectBeginPass(effect, 0);

        float fadeOut[2];
        fadeOut[0] = 0.001f;
        fadeOut[1] = -2.0f;
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("FadeOut"))
            ->setValue(fadeOut, 0);
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("CrossFadeValue"))
            ->setValue(&NametagManager::s_pulse, 0);
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("ColorArray"))
            ->setValue(ntManager()->getColors(m_type), static_cast<unsigned int>(m_colorCount));
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TransformationArray"))
            ->setValue(static_cast<float*>(ntManager()->getTransformations(m_type)) + m_slotBase * 4,
                       static_cast<unsigned int>(m_slotCount));
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("AlphaArray"))
            ->setValue(static_cast<float*>(ntManager()->getAlphaArray(m_type)) + m_slotBase,
                       static_cast<unsigned int>(m_slotCount));
        // Per-slot size of the name (the lanes shrink names). An older effect file has no such array.
        if (dx9rend::ShaderParameter* const scales =
                dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SlotScaleArray")))
            scales->setValue(const_cast<float*>(nametagSlotScales(m_type)) + m_slotBase,
                             static_cast<unsigned int>(m_slotCount));
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER0"))
            ->setValue(texture, 0);
        if (pass == 1)
        {
            dx9rend::effectSetFloatByName(effect, "fSdfOutline", outline);
            dx9rend::effectSetFloatByName(effect, "fSdfFill", fill);
        }

        dx9rend::vertexBufferBindStream(block.vertexBuffer, 0);
        dx9rend::indexBufferBind(block.indexBuffer);
        const int quads = pass == 0 ? 1 : kSdfGlyphCapacity;
        dx9rend::rendererDrawIndexedPrimitive(
            static_cast<unsigned int>(m_slotCount * quads * 2), D3DPT_TRIANGLELIST, 0, 0u,
            static_cast<unsigned int>(m_slotCount * kSdfVerticesPerSlot),
            static_cast<unsigned int>(pass == 0 ? 0 : m_slotCount * 6));
        dx9rend::effectEnd(effect);
    }
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9

#endif // GEOM_NAMETAGRENDERERSDF_INL
