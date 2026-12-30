// [CHOSEN, not recovered] See Sm6Twin.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Sm6Twin.h"
#include "ShaderKey.h"
#include "Sm51Text.h"
#include "Sm5Compiler.h"
#include "Sm6Compiler.h"
#include "../EnhancedSwitches.h"
#include "../rhi/RhiTextureNumbers.h"
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>

namespace bf2gfx11 {
namespace {

using Id = std::array<uint8_t, 16>;         // the checksum in the head of a DXBC container

struct Note {
    std::shared_ptr<const std::string> text;
    std::string tail, entry;
    uint32_t stage = 0;
    bool modern = false;
};

struct Notes {
    std::mutex lock;                        // guards both
    std::map<Id, std::shared_ptr<const Note>> all;
    std::set<std::string> said;
};
Notes& notes() { static Notes& n = *new Notes; return n; }      // never destroyed: a worker may still ask while the process ends

std::atomic<int> g_zip{ -1 }, g_card{ -1 };              // -1: not known yet. g_card: the shader model of the card, 0 = below 6.0
std::atomic<unsigned> g_noted{ 0 }, g_compiled{ 0 }, g_stored{ 0 }, g_failed{ 0 };

bool idOf(const std::vector<uint8_t>& dxbc, Id& id)
{
    if (dxbc.size() < 32 || std::memcmp(dxbc.data(), "DXBC", 4) != 0) return false;
    std::memcpy(id.data(), dxbc.data() + 4, id.size());
    return true;
}

bool facts5(const std::vector<uint8_t>& dxbc, ShaderFacts& facts)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    if (FAILED(D3DReflect(dxbc.data(), dxbc.size(), __uuidof(ID3D11ShaderReflection), reinterpret_cast<void**>(reflection.GetAddressOf())))) return false;
    return readShaderFacts<D3D11_SHADER_DESC, D3D11_SHADER_INPUT_BIND_DESC, D3D11_SHADER_BUFFER_DESC, D3D11_SHADER_VARIABLE_DESC, D3D11_SIGNATURE_PARAMETER_DESC>(*reflection.Get(), facts);
}

std::string nameOf(const ShaderFacts::Value& v) { return v.semantic + std::to_string(v.index); }

// Direct3D 12 matches the stages by name and place. COLOR and SV_Target of a pixel shader are the same thing here.
bool same(const ShaderFacts::Value& a, const ShaderFacts::Value& b) { return a.system || b.system ? a.system == b.system && a.index == b.index : a.semantic == b.semantic && a.index == b.index; }

const char* const kNumbers = "bf2_TextureNumbers";       // the constants of rhi/RhiTextureNumbers.h

// The table that holds textures of this kind, and its register space. Null: none does.
const char* tableOf(int dimension, uint32_t& space)
{
    if (dimension == D3D_SRV_DIMENSION_TEXTURE2D) { space = 1; return "bf2_table2D"; }
    if (dimension == D3D_SRV_DIMENSION_TEXTURECUBE) { space = 2; return "bf2_tableCube"; }
    if (dimension == D3D_SRV_DIMENSION_TEXTURE3D) { space = 3; return "bf2_table3D"; }
    return nullptr;
}

// Everything that the twin reads must be what the renderer gives to the form of shader model 5. The twin may read less.
bool fits(const ShaderFacts& five, const ShaderFacts& six, uint32_t stage, bool byNumber, std::string& why)
{
    for (const ShaderFacts::Resource& r : six.resources) {
        if (byNumber && r.kind == D3D_SIT_CBUFFER && r.space == 1 && r.slot == 0 && r.name == kNumbers) continue;
        if (byNumber && r.kind == D3D_SIT_TEXTURE) {          // which number it reads was checked in the text
            uint32_t space = 0;
            const char* const table = tableOf(r.dimension, space);
            if (table && r.name == table && r.space == space && r.slot == 0) continue;
            why = "register of " + r.name;
            return false;
        }
        const ShaderFacts::Resource* const other = r.space ? nullptr : five.at(r.kind, r.slot);
        if (!other) { why = "register of " + r.name; return false; }
        if (r.kind == D3D_SIT_TEXTURE && r.dimension != other->dimension) { why = "kind of texture of " + r.name; return false; }
    }
    for (const ShaderFacts::Constant& c : six.constants) {
        if (!c.used || (byNumber && c.buffer == kNumbers)) continue;
        const auto other = std::find_if(five.constants.begin(), five.constants.end(), [&c](const ShaderFacts::Constant& o) { return o.name == c.name && o.buffer == c.buffer; });
        if (other == five.constants.end()) { why = "constant " + c.name; return false; }
        if (other->offset != c.offset || other->size != c.size) { why = "place of constant " + c.name; return false; }
        if (!other->used) { why = "constant " + c.name + " is not set"; return false; }
    }
    const auto within = [](const std::vector<ShaderFacts::Value>& some, const std::vector<ShaderFacts::Value>& all, const ShaderFacts::Value*& missing) {
        for (const ShaderFacts::Value& v : some)
            if (std::none_of(all.begin(), all.end(), [&v](const ShaderFacts::Value& o) { return same(v, o); })) { missing = &v; return false; }
        return true;
    };
    const ShaderFacts::Value* missing = nullptr;
    if (stage == bf2fx::VertexShader && !within(six.inputs, five.inputs, missing)) { why = "input " + nameOf(*missing); return false; }      // the vertex layout is made for the inputs of the other one
    if (!within(five.outputs, six.outputs, missing)) { why = "no output " + nameOf(*missing); return false; }
    if (!within(six.outputs, five.outputs, missing)) { why = "output " + nameOf(*missing); return false; }
    return true;
}

// Every input of the pixel shader must come out of the vertex shader at the same place.
bool joins(const ShaderFacts& vertex, const ShaderFacts& pixel, std::string& why)
{
    for (const ShaderFacts::Value& in : pixel.inputs) {
        if (in.system == D3D_NAME_IS_FRONT_FACE || in.system == D3D_NAME_SAMPLE_INDEX || in.system == D3D_NAME_PRIMITIVE_ID) continue;      // made by the card
        const auto out = std::find_if(vertex.outputs.begin(), vertex.outputs.end(), [&in](const ShaderFacts::Value& o) { return same(in, o); });
        if (out == vertex.outputs.end()) { why = "the vertex shader does not write " + nameOf(in); return false; }
        if (out->place != in.place || (in.mask & ~out->mask) || out->type != in.type) { why = "place of " + nameOf(in); return false; }
    }
    return true;
}

// The two compilers do not give a short output the same place in a register. The inputs of a linked pixel shader (Sm5Link.h: linkParameters) are put in the order of the vertex twin, which brings
// them to the same places. Text in another form stays as it is.
void orderInputs(std::string& text, const std::string& entry, const ShaderFacts& vertex)
{
    const size_t name = text.rfind(entry + "(float");
    if (name == std::string::npos) return;
    const size_t begin = name + entry.size() + 1, end = text.find(')', begin);
    if (end == std::string::npos) return;
    std::vector<std::pair<uint32_t, std::string>> parts;
    for (size_t at = begin; at < end;) {
        const size_t comma = std::min(text.find(", ", at), end);
        const std::string part = text.substr(at, comma - at);
        const size_t colon = part.rfind(": ");
        if (colon == std::string::npos) return;
        std::string semantic = part.substr(colon + 2);
        for (char& c : semantic) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
        const auto out = std::find_if(vertex.outputs.begin(), vertex.outputs.end(), [&semantic](const ShaderFacts::Value& v) { return v.semantic + std::to_string(v.index) == semantic || v.semantic == semantic; });
        if (out == vertex.outputs.end()) return;
        uint32_t first = 0;
        while (first < 3 && !(out->mask & (1u << first))) ++first;
        parts.emplace_back(out->place * 4 + first, part);
        at = comma == end ? end : comma + 2;
    }
    std::stable_sort(parts.begin(), parts.end(), [](const std::pair<uint32_t, std::string>& a, const std::pair<uint32_t, std::string>& b) { return a.first < b.first; });
    std::string list;
    for (const auto& p : parts) list += (list.empty() ? "" : ", ") + p.second;
    text.replace(begin, end - begin, list);
}

// Text of the translator (Ps1Translate.h): "Texture2D bf2_t3 : register(t3);" and reads of bf2_t3.
void numberModern(std::string& text, const ShaderFacts& five)
{
    for (const ShaderFacts::Resource& r : five.resources) {
        uint32_t space = 0;
        const char* const table = r.kind == D3D_SIT_TEXTURE ? tableOf(r.dimension, space) : nullptr;
        if (!table) continue;
        const std::string with = std::string(table) + "[" + bf2rhi::textureNumber(r.slot) + "]";
        for (size_t at = 0; (at = text.find(r.name, at)) != std::string::npos;) {
            const char before = at ? text[at - 1] : ' ', after = at + r.name.size() < text.size() ? text[at + r.name.size()] : ' ';
            const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
            if (letter(before) || letter(after)) { at += r.name.size(); continue; }
            const std::string type = r.dimension == D3D_SRV_DIMENSION_TEXTURE2D ? "Texture2D " : r.dimension == D3D_SRV_DIMENSION_TEXTURE3D ? "Texture3D " : "TextureCube ";
            const size_t end = text.find(';', at);
            if (at >= type.size() && text.compare(at - type.size(), type.size(), type) == 0 && end != std::string::npos) {      // the declaration goes away
                at -= type.size();
                text.erase(at, end + 1 - at);
                continue;
            }
            text.replace(at, r.name.size(), with);
            at += with.size();
        }
    }
    text.insert(0, bf2rhi::textureNumberText());
}

// The rewriter finds the kind of a texture in the text, the renderer in the reflection. Each texture may only be read from the table that has its kind.
bool numbersFit(const std::string& text, const ShaderFacts& five, std::string& why)
{
    for (const ShaderFacts::Resource& r : five.resources) {
        if (r.kind != D3D_SIT_TEXTURE) continue;
        uint32_t space = 0;
        const char* const right = tableOf(r.dimension, space);
        if (!right || r.slot >= bf2rhi::TextureNumberSlots) { why = "no table for texture " + r.name; return false; }
        for (const char* const table : { "bf2_table2D", "bf2_tableCube", "bf2_table3D" })
            if (std::strcmp(table, right) != 0 && text.find(std::string(table) + "[" + bf2rhi::textureNumber(r.slot) + "]") != std::string::npos) { why = "kind of texture " + r.name; return false; }
    }
    return true;
}

// The constants that EnhancedTextures.cpp sets once for a view and that hold only settings, the size of the picture and what the files of the level say. Not in the list: what follows the camera, the
// clock or a single thing (its values change all the time, so a shader with them written in would fit no draw).
const char* const kSteady[] = {
    "OBF2SwitchState", "OBF2ManyLightsParams", "OBF2LampShadowParams", "OBF2SurfaceParams", "OBF2ParallaxParams", "OBF2SoftShadowParams", "OBF2CloseDetail", "OBF2SkyPictureParams", "OBF2MirrorParams",
    "OBF2GroundLook", "OBF2SteepColour", "OBF2SmokeSwitch", "OBF2SunDirection", "OBF2RealLight", "OBF2FogLight", "OBF2BouncePlace", "OBF2LocalMirror", "OBF2GroundSky", "OBF2GroundShadow",
    "OBF2FarShade", "OBF2HillShade", "OBF2Night",
};
bool steadyName(const std::string& name) { return std::any_of(std::begin(kSteady), std::end(kSteady), [&name](const char* n) { return name == n; }); }

using Values = std::unordered_map<uint32_t, uint32_t>;       // offset in b0 -> bits of the float

// In the first constant block, and made of whole float4.
bool canBeSteady(const ShaderFacts& five, const ShaderFacts::Constant& c)
{
    const ShaderFacts::Resource* const block = five.at(D3D_SIT_CBUFFER, 0);
    return c.used && block && c.buffer == block->name && c.size >= 16 && c.size % 16 == 0 && c.offset % 16 == 0 && steadyName(c.name);
}

// A float as HLSL reads it back bit for bit. Empty: it has no such form.
std::string literal(uint32_t bits)
{
    float value;
    std::memcpy(&value, &bits, sizeof value);
    if (!std::isfinite(value) || (value != 0.0f && std::fabs(value) < 1.2e-38f)) return std::string();
    char text[40];
    std::snprintf(text, sizeof text, "%.9g", value);
    std::string out = text;
    for (char& c : out) if (c == ',') c = '.';               // the C library may write numbers as the country does
    if (out.find_first_of(".e") == std::string::npos) out += ".0";
    return out + "f";
}

// The text for DXC. `values`: written into it (steady shaders), or null. `vertex`: the twin that a pixel shader is drawn with. `byNumber`: textures as in rhi/RhiTextureNumbers.h. False with the reason.
bool textOf(const Note& note, const ShaderFacts& five, const ShaderFacts* vertex, bool byNumber, const Values* values, std::string& out, std::string& why)
{
    std::string whole = *note.text + note.tail;
    if (vertex) orderInputs(whole, note.entry, *vertex);
    const std::string part = shaderKeyText(whole, note.entry, note.modern ? 0 : note.text->size());      // only what this shader needs: DXC reads a tenth of the text
    if (note.modern) {
        out = part;
        for (size_t at = 0; (at = out.find(": COLOR", at)) != std::string::npos; ++at) {
            const size_t after = out.find_first_not_of(" \n", at + 7);
            if (after != std::string::npos && out[after] == '{') out.replace(at, 7, ": SV_Target");          // of a function, not of a parameter
        }
        if (byNumber) numberModern(out, five);
        return !byNumber || numbersFit(out, five, why);
    }
    Sm51Options options;
    options.vertex = note.stage == bf2fx::VertexShader;
    for (const ShaderFacts::Resource& r : five.resources) {
        if (r.kind == D3D_SIT_SAMPLER) options.registers[r.name] = r.slot;
        else if (r.kind == D3D_SIT_TEXTURE) {
            options.textures[r.name] = r.slot;
            if (byNumber && r.slot < bf2rhi::TextureNumberSlots) options.tableIndex[r.name] = bf2rhi::textureNumber(r.slot);
        }
    }
    if (byNumber) options.declarations = bf2rhi::textureNumberText();
    // What d3dcompiler found to have no influence is not set by the renderer. DXC keeps some of it, for example a constant times 0.
    for (const ShaderFacts::Constant& c : five.constants) if (!c.used) options.zero.insert(c.name);
    if (values)
        for (const ShaderFacts::Constant& c : five.constants) {
            if (!canBeSteady(five, c)) continue;
            std::vector<std::string> floats(c.size / 4);
            bool any = false;
            for (uint32_t i = 0; i < c.size / 4; ++i) {
                const auto v = values->find(c.offset + i * 4);
                if (v != values->end()) floats[i] = literal(v->second);
                any = any || !floats[i].empty();
            }
            if (any) options.steady[c.name] = std::move(floats);
        }
    return sm51PixelText(part, options, out, why) && (!byNumber || numbersFit(out, five, why));
}

// Through the store. False with the messages of the compiler.
bool compileKept(const std::string& text, const std::string& entry, Sm6Stage kind, int minor, bool strict, std::vector<uint8_t>& dxil, std::string& error)
{
    const std::string key = std::string("sm6 1 ") + sm6Profile(kind, minor) + (strict ? " strict " : " ") + sm6CompilerVersion() + " " + entry + "\n" + text;
    if (storedShader(key, dxil)) { ++g_stored; return true; }
    if (storedShaderError(key, error)) return false;
    if (!compileSm6(text, entry, kind, minor, {}, strict, dxil, error)) { storeShaderError(key, error); return false; }
    ++g_compiled;
    storeShader(key, dxil);
    return true;
}

struct Twin { std::vector<uint8_t> dxil; ShaderFacts facts; };

// For the log: which shader it is, when nobody noted its text.
std::string looks(const std::vector<uint8_t>& dxbc)
{
    std::string line = " (" + std::to_string(dxbc.size()) + " bytes";
    ShaderFacts five;
    if (facts5(dxbc, five)) {
        line += "; in";
        for (const ShaderFacts::Value& v : five.inputs) line += " " + nameOf(v);
        line += "; out";
        for (const ShaderFacts::Value& v : five.outputs) line += " " + nameOf(v);
        line += "; constants";
        for (size_t i = 0; i < five.constants.size() && i < 4; ++i) line += " " + five.constants[i].name;
    }
    return line + ")";
}

// openbf2.gfx.sm6FastMath 1: the compiler and the driver may join and reorder sums in pixel shaders. 6 to 12 % more pictures a second (RX 7900 XTX, 2026-12-30), and the same picture. A random number for the
// corner of a cell must be `precise` in the text, or two pixels give one corner two numbers. Vertex shaders stay strict: two passes must put a vertex at the same depth.
bool strictTwin(uint32_t stage)
{
    const bool strict = shaderIsStrict(stage) && (stage == bf2fx::VertexShader || enhanced::settings().sm6FastMath.load(std::memory_order_relaxed) == 0);
    static std::atomic<int> told{-1};
    if (stage != bf2fx::VertexShader && told.exchange(strict ? 0 : 1) != (strict ? 0 : 1)) {
        std::fprintf(stderr, "bf2sm6: pixel shaders are compiled with %s math (openbf2.gfx.sm6FastMath)\n", strict ? "strict" : "fast");
        std::fflush(stderr);
    }
    return strict;
}

bool make(const std::vector<uint8_t>& dxbc, uint32_t stage, int minor, const ShaderFacts* vertex, bool byNumber, const Values* values, Twin& twin, std::string& who, std::string& why)
{
    Id id;
    std::shared_ptr<const Note> note;
    if (idOf(dxbc, id)) {
        Notes& n = notes();
        std::lock_guard<std::mutex> guard(n.lock);
        const auto found = n.all.find(id);
        if (found != n.all.end()) note = found->second;
    }
    who = stage == bf2fx::VertexShader ? "vertex shader" : "pixel shader";
    if (!note || note->stage != stage) { why = "its text is not known" + looks(dxbc); return false; }
    who += " " + note->entry;
    ShaderFacts five;
    if (!facts5(dxbc, five)) { why = "no reflection"; return false; }
    std::string text;
    if (!textOf(*note, five, vertex, byNumber, values, text, why)) return false;
    const Sm6Stage kind = stage == bf2fx::VertexShader ? Sm6Stage::Vertex : Sm6Stage::Pixel;
    if (!compileKept(text, note->entry, kind, minor, strictTwin(stage), twin.dxil, why)) return false;
    if (!sm6Facts(twin.dxil, twin.facts)) { why = "no reflection of the twin"; return false; }
    return fits(five, twin.facts, stage, byNumber, why);
}

void say(const std::string& who, const std::string& why, const char* what = "stays on shader model 5")
{
    // of the messages of a compiler the first error
    const size_t error = why.find("error"), from = error == std::string::npos ? 0 : why.rfind('\n', error) + 1;
    const std::string line = who + ": " + why.substr(from, std::min<size_t>(why.find('\n', from) - from, 300));
    Notes& n = notes();
    {
        std::lock_guard<std::mutex> guard(n.lock);
        if (!n.said.insert(line).second) return;
    }
    std::fprintf(stderr, "bf2sm6: %s: %s\n", what, line.c_str());
    std::fflush(stderr);
}

} // namespace

namespace {
void forget()
{
    Notes& n = notes();
    std::lock_guard<std::mutex> guard(n.lock);
    n.all.clear();
}
} // namespace

void sm6SetZip(bool six)
{
    g_zip.store(six ? 1 : 0, std::memory_order_release);
    if (!six) forget();
}

void sm6SetCard(int model)
{
    g_card.store(model >= 60 ? model : 0, std::memory_order_release);
    if (model < 60) forget();
}

bool sm6Wanted()
{
    return g_zip.load(std::memory_order_acquire) == 1 && g_card.load(std::memory_order_acquire) != 0 && enhanced::settings().sm6.load(std::memory_order_relaxed) != 0 && sm6Compiler();
}

bool sm6Notes() { return g_zip.load(std::memory_order_acquire) != 0 && g_card.load(std::memory_order_acquire) != 0; }

bool sm6Noted(const bf2fx::Bytes& dxbc)
{
    Id id;
    Notes& n = notes();
    std::lock_guard<std::mutex> guard(n.lock);
    return idOf(dxbc, id) && n.all.count(id) != 0;
}

void sm6Note(const bf2fx::Bytes& dxbc, uint32_t stage, const std::shared_ptr<const std::string>& text, const std::string& tail, const std::string& entry, bool modern)
{
    Id id;
    if (!text || !idOf(dxbc, id)) return;
    Notes& n = notes();
    std::lock_guard<std::mutex> guard(n.lock);
    if (!sm6Notes()) return;                                    // sm6SetZip came in between
    std::shared_ptr<const Note>& place = n.all[id];
    if (place) return;                                          // two texts with the same byte code are the same shader
    const auto note = std::make_shared<Note>();
    note->text = text;
    note->tail = tail;
    note->entry = entry;
    note->stage = stage;
    note->modern = modern;
    place = note;
    ++g_noted;
}

bool sm6Pair(const std::vector<uint8_t>& vsDxbc, const std::vector<uint8_t>& psDxbc, int model, bool wantNumbers, std::vector<uint8_t>& vsDxil, std::vector<uint8_t>& psDxil, bool& byNumber)
{
    byNumber = false;
    const int minor = std::min(6, model - 60);
    Twin vertex, pixel;
    std::string who, why;
    bool ok = minor >= 0 && sm6Compiler();
    if (!ok) { who = "all"; why = "no shader model 6"; }
    ok = ok && make(vsDxbc, bf2fx::VertexShader, minor, nullptr, false, nullptr, vertex, who, why);
    if (ok && !psDxbc.empty()) {
        const auto pixelTwin = [&](bool numbers) { return make(psDxbc, bf2fx::PixelShader, minor, &vertex.facts, numbers, nullptr, pixel, who, why) && joins(vertex.facts, pixel.facts, why); };
        if (wantNumbers) {
            byNumber = pixelTwin(true);
            if (!byNumber) say(who, why, "textures keep their registers");
        }
        ok = byNumber || pixelTwin(false);
    }
    if (!ok) { ++g_failed; say(who, why); return false; }
    vsDxil.swap(vertex.dxil);
    psDxil.swap(pixel.dxil);
    return true;
}

std::vector<Sm6Stretch> sm6SteadyParts(const std::vector<uint8_t>& psDxbc)
{
    std::vector<Sm6Stretch> out;
    ShaderFacts five;
    if (!facts5(psDxbc, five)) return out;
    for (const ShaderFacts::Constant& c : five.constants) if (canBeSteady(five, c)) out.push_back({ c.offset, c.size });
    return out;
}

bool sm6SteadyPair(const std::vector<uint8_t>& vsDxbc, const std::vector<uint8_t>& psDxbc, int model, bool byNumber, const std::vector<std::pair<uint32_t, uint32_t>>& values, std::vector<uint8_t>& vsDxil, std::vector<uint8_t>& psDxil)
{
    const int minor = std::min(6, model - 60);
    if (minor < 0 || !sm6Compiler()) return false;
    const Values known(values.begin(), values.end());
    Twin vertex, pixel;
    std::string who, why;
    if (!make(vsDxbc, bf2fx::VertexShader, minor, nullptr, false, nullptr, vertex, who, why) || !make(psDxbc, bf2fx::PixelShader, minor, &vertex.facts, byNumber, &known, pixel, who, why) ||
        !joins(vertex.facts, pixel.facts, why)) {
        say(who, why, "no steady shader, the normal one draws");
        return false;
    }
    vsDxil.swap(vertex.dxil);
    psDxil.swap(pixel.dxil);
    return true;
}

bool sm6Compute(const std::string& text, const std::string& entry, bool strict, std::vector<uint8_t>& dxil, std::string& error)
{
    const int minor = std::min(6, g_card.load(std::memory_order_acquire) - 60);
    if (minor < 0 || !sm6Compiler()) { error = "no shader model 6"; return false; }
    if (compileKept("#define OBF2_SM6 1\n" + text, entry, Sm6Stage::Compute, minor, strict, dxil, error)) return true;
    ++g_failed;
    say("compute shader", error);
    return false;
}

Sm6Counts sm6Counts() { return { g_noted.load(), g_compiled.load(), g_stored.load(), g_failed.load() }; }

} // namespace bf2gfx11
