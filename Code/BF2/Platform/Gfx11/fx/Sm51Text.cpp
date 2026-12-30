// [CHOSEN, not recovered] See Sm51Text.h.
#include "Sm51Text.h"
#include <cctype>
#include <cstring>
#include <set>
#include <vector>

namespace bf2gfx11 {
namespace {

enum class Kind : uint8_t { Unknown, Flat, Cube, Volume };

struct Word {
    size_t begin = 0, end = 0;
    bool name = false;       // identifier or keyword; else a number or one or more characters of punctuation
    int depth = 0;           // braces around it
    std::string text;
    std::string with;        // replacement
    bool changed = false;
};

struct Sampler {
    Kind kind = Kind::Unknown;
    bool used = false;
};

struct Function {
    std::string name;
    size_t open = 0, close = 0;            // words '(' and ')' of the parameters
    size_t bodyOpen = 0, bodyClose = 0;    // words '{' and '}', 0 = no body
    std::vector<std::string> parameters;
    std::map<std::string, Sampler> samplers;
    std::string returns;
    std::set<std::string> locals;
};

struct Read { const char* name; const char* with; Kind kind; };
const Read kReads[] = {
    { "tex2D", "bf2_tex2D", Kind::Flat },           { "tex2Dlod", "bf2_tex2Dlod", Kind::Flat },     { "tex2Dgrad", "bf2_tex2Dgrad", Kind::Flat },
    { "tex2Dproj", "bf2_tex2Dproj", Kind::Flat },   { "tex2Dbias", "bf2_tex2Dbias", Kind::Flat },   { "tex1D", "bf2_tex1D", Kind::Flat },
    { "tex1Dlod", "bf2_tex1Dlod", Kind::Flat },     { "texCUBE", "bf2_texCUBE", Kind::Cube },       { "texCUBElod", "bf2_texCUBElod", Kind::Cube },
    { "texCUBEgrad", "bf2_texCUBEgrad", Kind::Cube }, { "texCUBEbias", "bf2_texCUBEbias", Kind::Cube }, { "tex3D", "bf2_tex3D", Kind::Volume },
    { "tex3Dlod", "bf2_tex3Dlod", Kind::Volume },   { "tex3Dgrad", "bf2_tex3Dgrad", Kind::Volume },
};

// The same results as tex2D and pow in the compatibility mode (kD3d9Math in Sm5Compiler.cpp).
const char* const kHelpers =
    "float bf2_pow(float a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float)sign(a) : (float)1); }\n"
    "float2 bf2_pow(float2 a, float2 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float2 bf2_pow(float2 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float2)sign(a) : (float2)1); }\n"
    "float3 bf2_pow(float3 a, float3 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float3 bf2_pow(float3 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float3)sign(a) : (float3)1); }\n"
    "float4 bf2_pow(float4 a, float4 b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "float4 bf2_pow(float4 a, float b) { return pow(abs(a), b) * ((b == 3 || b == 5) ? (float4)sign(a) : (float4)1); }\n"
    "#define pow(a, b) bf2_pow(a, b)\n"
    "float4 bf2_tex2D(Texture2D t, SamplerState s, float2 uv) { return t.Sample(s, uv); }\n"
    "float4 bf2_tex2D(Texture2D t, SamplerState s, float2 uv, float2 dx, float2 dy) { return t.SampleGrad(s, uv, dx, dy); }\n"
    "float4 bf2_tex2Dlod(Texture2D t, SamplerState s, float4 uv) { return t.SampleLevel(s, uv.xy, uv.w); }\n"
    "float4 bf2_tex2Dgrad(Texture2D t, SamplerState s, float2 uv, float2 dx, float2 dy) { return t.SampleGrad(s, uv, dx, dy); }\n"
    "float4 bf2_tex2Dproj(Texture2D t, SamplerState s, float4 uv) { return t.Sample(s, uv.xy / uv.w); }\n"
    "float4 bf2_tex2Dbias(Texture2D t, SamplerState s, float4 uv) { return t.SampleBias(s, uv.xy, uv.w); }\n"
    "float4 bf2_tex1D(Texture2D t, SamplerState s, float x) { return t.Sample(s, float2(x, x)); }\n"
    "float4 bf2_tex1Dlod(Texture2D t, SamplerState s, float4 x) { return t.SampleLevel(s, x.xx, x.w); }\n"
    "float4 bf2_texCUBE(TextureCube t, SamplerState s, float3 v) { return t.Sample(s, v); }\n"
    "float4 bf2_texCUBElod(TextureCube t, SamplerState s, float4 v) { return t.SampleLevel(s, v.xyz, v.w); }\n"
    "float4 bf2_texCUBEbias(TextureCube t, SamplerState s, float4 v) { return t.SampleBias(s, v.xyz, v.w); }\n"
    "float4 bf2_texCUBEgrad(TextureCube t, SamplerState s, float3 v, float3 dx, float3 dy) { return t.SampleGrad(s, v, dx, dy); }\n"
    "float4 bf2_tex3D(Texture3D t, SamplerState s, float3 v) { return t.Sample(s, v); }\n"
    "float4 bf2_tex3Dlod(Texture3D t, SamplerState s, float4 v) { return t.SampleLevel(s, v.xyz, v.w); }\n"
    "float4 bf2_tex3Dgrad(Texture3D t, SamplerState s, float3 v, float3 dx, float3 dy) { return t.SampleGrad(s, v, dx, dy); }\n";

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool samplerType(const std::string& word, Kind& kind)
{
    const std::string s = lower(word);
    if (s == "sampler") { kind = Kind::Unknown; return true; }
    if (s == "sampler2d" || s == "sampler1d") { kind = Kind::Flat; return true; }
    if (s == "samplercube") { kind = Kind::Cube; return true; }
    if (s == "sampler3d") { kind = Kind::Volume; return true; }
    return false;
}

bool textureType(const std::string& word)
{
    const std::string s = lower(word);
    return s == "texture" || s == "texture1d" || s == "texture2d" || s == "texture3d" || s == "texturecube";
}

const char* textureName(Kind kind) { return kind == Kind::Cube ? "TextureCube" : kind == Kind::Volume ? "Texture3D" : "Texture2D"; }
std::string tableName(Kind kind) { return kind == Kind::Cube ? "bf2_tableCube" : kind == Kind::Volume ? "bf2_table3D" : "bf2_table2D"; }

// half, half3, half4x4 ... become float. ps_5_1 takes no global variable of the type half (error X3650); from shader model 4 on both have 32 bits, so nothing changes.
std::string withoutHalf(const std::string& text)
{
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    const auto digit = [](char c) { return c >= '1' && c <= '4'; };
    std::string out;
    size_t at = 0;
    for (size_t i = text.find("half"); i != std::string::npos; i = text.find("half", i + 4)) {
        size_t end = i + 4;
        if (end < text.size() && digit(text[end])) {
            ++end;
            if (end + 1 < text.size() && text[end] == 'x' && digit(text[end + 1])) end += 2;
        }
        if ((i && letter(text[i - 1])) || (end < text.size() && letter(text[end]))) continue;      // part of a longer name
        out.append(text, at, i - at);
        out += "float";
        at = i + 4;
    }
    return out.append(text, at, std::string::npos);
}

// Words of the text. Comments, strings and lines that begin with # are left out: they stay in the text as they are.
bool split(const std::string& text, std::vector<Word>& out, std::string& error)
{
    static const char* const kLong[] = { "<<=", ">>=", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "==", "!=", "<=", ">=", "&&", "||", "<<", ">>", "::" };
    int depth = 0;
    bool lineStart = true;
    for (size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '\n') { lineStart = true; ++i; continue; }
        if (std::isspace(static_cast<unsigned char>(c)) || c == '\0') { ++i; continue; }
        if (c == '#' && lineStart) { while (i < text.size() && text[i] != '\n') ++i; continue; }
        lineStart = false;
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') { while (i < text.size() && text[i] != '\n') ++i; continue; }
        if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') {
            const size_t end = text.find("*/", i + 2);
            if (end == std::string::npos) { error = "sm51: open comment"; return false; }
            i = end + 2;
            continue;
        }
        if (c == '"') {
            ++i;
            while (i < text.size() && text[i] != '"') i += text[i] == '\\' ? 2 : 1;
            ++i;
            continue;
        }
        Word w;
        w.begin = i;
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            w.name = true;
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_')) ++i;
        } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1])))) {
            while (i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '.' ||
                                       ((text[i] == '+' || text[i] == '-') && (text[i - 1] == 'e' || text[i - 1] == 'E')))) ++i;
        } else {
            size_t length = 1;
            for (const char* l : kLong)
                if (text.compare(i, std::strlen(l), l) == 0) { length = std::strlen(l); break; }
            i += length;
        }
        w.end = i;
        w.text = text.substr(w.begin, w.end - w.begin);
        if (w.text == "}") --depth;
        w.depth = depth;
        if (w.text == "{") ++depth;
        if (depth < 0) { error = "sm51: braces"; return false; }
        out.push_back(w);
    }
    if (depth) { error = "sm51: braces"; return false; }
    return true;
}

class Rewriter {
public:
    Rewriter(const std::string& text, const Sm51Options& options, std::string& error) : text_(text), options_(options), error_(error) {}

    bool run(std::string& out)
    {
        if (!split(text_, words_, error_) || !topLevel()) return false;
        findLocals();
        if (!kinds()) return false;
        bodies();
        writes();
        outputs();
        if (!declareSamplers()) return false;
        out = kHelpers;
        out += options_.declarations;
        size_t at = 0;
        for (const Word& w : words_) {
            if (!w.changed) continue;
            out.append(text_, at, w.begin - at);
            out += w.with;
            at = w.end;
        }
        out.append(text_, at, std::string::npos);
        return true;
    }

private:
    const std::string& text_;
    const Sm51Options& options_;
    std::string& error_;
    std::vector<Word> words_;
    std::vector<Function> functions_;
    std::map<std::string, Sampler> samplers_;              // global ones
    std::map<std::string, size_t> samplerAt_;              // where its declaration was
    struct Global { size_t end = 0; std::string type; std::string array; };
    std::map<std::string, Global> globals_;                // constants a function could write
    struct Struct { size_t open = 0, close = 0; };
    std::map<std::string, Struct> structs_;

    bool is(size_t i, const char* text) const { return i < words_.size() && words_[i].text == text; }
    void change(size_t i, const std::string& with) { words_[i].with = with; words_[i].changed = true; }
    bool fail(const std::string& why) { error_ = "sm51: " + why; return false; }
    size_t match(size_t i, const char* open, const char* close) const
    {
        int n = 0;
        for (; i < words_.size(); ++i) {
            if (words_[i].text == open) ++n;
            else if (words_[i].text == close && --n == 0) return i;
        }
        return words_.size();
    }
    // The name at word k has brackets of its own as an argument: f(a, (name)). The entry function of a shader with compile arguments is written like that.
    bool inBrackets(size_t k) const { return k >= 2 && is(k - 1, "(") && is(k + 1, ")") && (is(k - 2, "(") || is(k - 2, ",")) && (is(k + 2, ")") || is(k + 2, ",")); }
    static bool modifier(const std::string& s)
    {
        static const std::set<std::string> kWords = { "static", "const", "uniform", "extern", "shared", "volatile", "row_major", "column_major", "inline", "precise",
                                                      "nointerpolation", "linear", "centroid", "noperspective", "in", "out", "inout" };
        return kWords.count(s) != 0;
    }

    bool topLevel()
    {
        size_t i = 0;
        while (i < words_.size()) {
            if (is(i, ";")) { ++i; continue; }
            if (is(i, "[")) { i = match(i, "[", "]") + 1; continue; }                       // attribute of a function
            if (is(i, "struct") || is(i, "cbuffer") || is(i, "tbuffer")) {
                const bool isStruct = is(i, "struct");
                size_t open = i;
                while (open < words_.size() && !is(open, "{") && !is(open, ";")) ++open;
                if (is(open, "{")) {
                    const size_t close = match(open, "{", "}");
                    if (isStruct && open == i + 2) { Struct s; s.open = open; s.close = close; structs_[words_[i + 1].text] = s; }
                    i = close + 1;
                    while (i < words_.size() && !is(i, ";") && !isStruct) break;
                    if (isStruct) { while (i < words_.size() && !is(i, ";")) ++i; ++i; }
                    continue;
                }
            }
            if (is(i, "typedef")) { while (i < words_.size() && !is(i, ";")) ++i; ++i; continue; }
            const size_t begin = i;
            bool constant = true;                                                           // neither static nor const
            while (i < words_.size() && modifier(words_[i].text)) { if (is(i, "static") || is(i, "const")) constant = false; ++i; }
            if (i + 1 >= words_.size() || !words_[i].name) return fail("declaration near '" + (i < words_.size() ? words_[i].text : std::string()) + "'");
            const size_t type = i++;
            if (is(i, "<")) i = match(i, "<", ">") + 1;                                     // vector<float, 4>
            const size_t name = i;
            if (name >= words_.size() || !words_[name].name) return fail("name near '" + words_[type].text + "'");
            if (is(name + 1, "(")) { if (!function(type, name, i)) return false; continue; }
            size_t end = name;                                                             // the ';', past any { } of a start value
            while (end < words_.size() && !(is(end, ";") && words_[end].depth == 0)) ++end;
            if (end >= words_.size()) return fail("open declaration of " + words_[name].text);
            Kind kind;
            if (textureType(words_[type].text)) { for (size_t k = begin; k <= end; ++k) change(k, ""); }
            else if (samplerType(words_[type].text, kind)) {
                if (is(name + 1, "[") || is(name + 1, ",")) return fail("sampler array or list " + words_[name].text);
                Sampler s;
                s.kind = kind;
                samplers_[words_[name].text] = s;
                samplerAt_[words_[name].text] = begin;
                for (size_t k = begin; k <= end; ++k) change(k, "");
            } else if (constant) {
                const std::string typeText = text_.substr(words_[type].begin, words_[name].begin - words_[type].begin);
                int nest = 0;
                bool first = true;
                for (size_t k = name; k < end; ++k) {
                    if (first && words_[k].name && nest == 0) {
                        Global g;
                        g.end = end;
                        g.type = typeText;
                        if (is(k + 1, "[")) { const size_t close = match(k + 1, "[", "]"); g.array = text_.substr(words_[k + 1].begin, words_[close].end - words_[k + 1].begin); }
                        globals_[words_[k].text] = g;
                        first = false;
                    }
                    if (is(k, "(") || is(k, "{") || is(k, "[")) ++nest;
                    else if (is(k, ")") || is(k, "}") || is(k, "]")) --nest;
                    else if (is(k, ",") && nest == 0) first = true;
                }
            }
            i = end + 1;
        }
        return true;
    }

    bool function(size_t type, size_t name, size_t& next)
    {
        Function f;
        f.name = words_[name].text;
        f.returns = words_[type].text;
        f.open = name + 1;
        f.close = match(f.open, "(", ")");
        size_t start = f.open + 1;
        int nest = 0;
        for (size_t k = f.open + 1; k <= f.close && k < words_.size(); ++k) {
            if (is(k, "(") || is(k, "[") || is(k, "{")) ++nest;
            if (k != f.close && !(is(k, ",") && nest == 0)) { if (is(k, ")") || is(k, "]") || is(k, "}")) --nest; continue; }
            size_t p = start;
            while (p < k && modifier(words_[p].text)) ++p;
            Kind kind;
            if (p + 1 < k) {
                f.parameters.push_back(words_[p + 1].text);
                f.locals.insert(words_[p + 1].text);
                if (samplerType(words_[p].text, kind)) { Sampler s; s.kind = kind; f.samplers[words_[p + 1].text] = s; f.locals.erase(words_[p + 1].text); }
            }
            start = k + 1;
        }
        size_t k = f.close + 1;
        while (k < words_.size() && !is(k, "{") && !is(k, ";")) ++k;
        if (k >= words_.size()) return fail("open function " + f.name);
        if (is(k, "{")) { f.bodyOpen = k; f.bodyClose = match(k, "{", "}"); next = f.bodyClose + 1; }
        else next = k + 1;
        functions_.push_back(f);
        return true;
    }

    // Names that a function declares itself: they hide a global of the same name.
    void findLocals()
    {
        for (Function& f : functions_)
            for (size_t k = f.bodyOpen + 1; f.bodyOpen && k < f.bodyClose; ++k) {
                if (!words_[k].name || k + 1 >= f.bodyClose || is(k - 1, ".")) continue;
                if (!words_[k - 1].name || is(k - 1, "return") || is(k - 1, "else") || modifier(words_[k - 1].text)) {
                    // the second and later names of `float a = 1, b = 2;`
                    if (!is(k - 1, ",") || !declarationList(f, k)) continue;
                }
                f.locals.insert(words_[k].text);
            }
    }
    bool declarationList(const Function& f, size_t k) const
    {
        int nest = 0;
        for (size_t j = k - 1; j > f.bodyOpen; --j) {
            if (is(j, ")") || is(j, "]")) ++nest;
            else if (is(j, "(") || is(j, "[")) { if (--nest < 0) { return is(j - 1, "for") && words_[j + 1].name && words_[j + 2].name; } }
            else if (nest == 0 && (is(j, ";") || is(j, "{") || is(j, "}"))) {
                size_t s = j + 1;
                while (modifier(words_[s].text)) ++s;
                return words_[s].name && words_[s + 1].name && !is(s, "return");
            }
        }
        return false;
    }

    Sampler* find(Function& f, const std::string& name)
    {
        const auto own = f.samplers.find(name);
        if (own != f.samplers.end()) return &own->second;
        if (f.locals.count(name)) return nullptr;
        const auto global = samplers_.find(name);
        return global == samplers_.end() ? nullptr : &global->second;
    }

    // 2D, cube or 3D: from the function that reads the sampler, also through calls.
    bool kinds()
    {
        for (int round = 0; round < 16; ++round) {
            bool any = false;
            for (Function& f : functions_)
                for (size_t k = f.bodyOpen + 1; f.bodyOpen && k + 1 < f.bodyClose; ++k) {
                    if (!words_[k].name || !is(k + 1, "(")) continue;
                    for (const Read& r : kReads) {
                        if (words_[k].text != r.name) continue;
                        Sampler* const s = find(f, words_[k + 2].text);
                        if (!s) return fail("sampler expression in " + words_[k].text + " in " + f.name);
                        if (s->kind == Kind::Unknown) { s->kind = r.kind; any = true; }
                        if (s->kind != r.kind) return fail(words_[k + 2].text + " is read as two kinds of texture");
                        s->used = true;
                    }
                    const size_t close = match(k + 1, "(", ")");
                    std::vector<std::string> arguments;
                    int nest = 0;
                    size_t start = k + 2;
                    for (size_t j = k + 2; j <= close; ++j) {
                        if (j != close && !(is(j, ",") && nest == 0)) { if (is(j, "(") || is(j, "[") || is(j, "{")) ++nest; if (is(j, ")") || is(j, "]") || is(j, "}")) --nest; continue; }
                        arguments.push_back(j == start + 1 ? words_[start].text : j == start + 3 && inBrackets(start + 1) ? words_[start + 1].text : std::string());
                        start = j + 1;
                    }
                    for (Function& g : functions_) {
                        if (g.name != words_[k].text || g.samplers.empty()) continue;
                        for (size_t a = 0; a < arguments.size() && a < g.parameters.size(); ++a) {
                            const auto parameter = g.samplers.find(g.parameters[a]);
                            Sampler* const s = parameter == g.samplers.end() || arguments[a].empty() ? nullptr : find(f, arguments[a]);
                            if (!s) continue;
                            if (s->kind == Kind::Unknown && parameter->second.kind != Kind::Unknown) { s->kind = parameter->second.kind; any = true; }
                            if (parameter->second.kind == Kind::Unknown && s->kind != Kind::Unknown) { parameter->second.kind = s->kind; any = true; }
                            if (s->kind != parameter->second.kind) return fail(arguments[a] + " goes to " + g.name + " as another kind of texture");
                            s->used = true;
                        }
                    }
                }
            if (!any) return true;
        }
        return fail("kinds of textures");
    }

    void bodies()
    {
        for (Function& f : functions_) {
            for (size_t k = f.open + 1; k < f.close; ++k) {
                Kind kind;
                if (!samplerType(words_[k].text, kind) || !words_[k + 1].name) continue;
                const std::string name = words_[k + 1].text;
                change(k, textureName(f.samplers[name].kind));
                change(k + 1, "bf2_t" + name + ", SamplerState bf2_s" + name);
            }
            for (size_t k = f.bodyOpen + 1; f.bodyOpen && k < f.bodyClose; ++k) {
                if (!words_[k].name || is(k - 1, ".")) continue;
                bool read = false;
                for (const Read& r : kReads)
                    if (words_[k].text == r.name && is(k + 1, "(")) { change(k, r.with); read = true; }
                if (read) continue;
                const Sampler* const s = find(f, words_[k].text);
                if (!s) continue;
                const std::string& name = words_[k].text;
                const auto table = f.samplers.count(name) ? options_.tableIndex.end() : options_.tableIndex.find(name);
                const std::string texture = table == options_.tableIndex.end() ? "bf2_t" + name : tableName(s->kind) + "[" + table->second + "]";
                change(k, texture + ", bf2_s" + name);
                if (inBrackets(k)) { change(k - 1, ""); change(k + 1, ""); }                 // f(a, (s)): the brackets would make one value of the two
            }
        }
    }

    // A global that a function writes becomes a static copy. The constant keeps its name and place, so the constant buffer does not change.
    void writes()
    {
        static const std::set<std::string> kAssign = { "=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "++", "--" };
        std::set<std::string> written;
        for (const std::string& name : options_.zero) if (globals_.count(name)) written.insert(name);
        for (const Function& f : functions_)
            for (size_t k = f.bodyOpen + 1; f.bodyOpen && k < f.bodyClose; ++k) {
                if (!words_[k].name || is(k - 1, ".") || f.locals.count(words_[k].text) || !globals_.count(words_[k].text)) continue;
                size_t j = k + 1;
                while (is(j, ".") || is(j, "[")) j = is(j, ".") ? j + 2 : match(j, "[", "]") + 1;
                bool hit = kAssign.count(words_[j].text) != 0 || is(k - 1, "++") || is(k - 1, "--");
                if (!hit && (is(k - 1, "(") || is(k - 1, ",")) && (is(j, ")") || is(j, ","))) hit = outArgument(f, k);
                if (hit) written.insert(words_[k].text);
            }
        std::map<std::string, std::string> steady;                                          // name -> start value
        for (const auto& s : options_.steady) {
            const auto g = globals_.find(s.first);
            if (g != globals_.end() && !written.count(s.first) && plainlyRead(s.first)) steady[s.first] = startOf(s.first, g->second, s.second);
        }
        for (const auto& s : steady) if (!s.second.empty()) written.insert(s.first);
        for (const std::string& name : written) {
            const Global& g = globals_[name];
            const std::string copy = "bf2_w" + name;
            const std::string before = words_[g.end].changed ? words_[g.end].with : ";";
            const auto values = steady.find(name);
            change(g.end, before + " static " + g.type + copy + g.array + " = " + (values != steady.end() ? values->second : options_.zero.count(name) ? "(" + g.type + g.array + ")0" : name) + ";");
            for (const Function& f : functions_)
                for (size_t k = f.bodyOpen + 1; f.bodyOpen && k < f.bodyClose; ++k)
                    if (words_[k].text == name && !is(k - 1, ".") && !f.locals.count(name)) change(k, copy);
        }
    }
    // Every function that reads an array names the element with a number.
    bool plainlyRead(const std::string& name) const
    {
        if (globals_.at(name).array.empty()) return true;
        for (const Function& f : functions_)
            for (size_t k = f.bodyOpen + 1; f.bodyOpen && k < f.bodyClose; ++k) {
                if (words_[k].text != name || is(k - 1, ".") || f.locals.count(name)) continue;
                const std::string& index = is(k + 1, "[") && is(k + 3, "]") ? words_[k + 2].text : std::string();
                if (index.empty() || index.find_first_not_of("0123456789") != std::string::npos) return false;
            }
        return true;
    }
    // { 1.0, X[0].y, ... }. Empty: the declaration has another form than the values.
    static std::string startOf(const std::string& name, const Global& g, const std::vector<std::string>& values)
    {
        std::string type = g.type;
        while (!type.empty() && std::isspace(static_cast<unsigned char>(type.back()))) type.pop_back();
        const size_t rows = values.size() / 4;
        std::string array;
        for (const char c : g.array) if (!std::isspace(static_cast<unsigned char>(c))) array += c;
        if (type != "float4" || rows * 4 != values.size() || array != (g.array.empty() ? std::string() : "[" + std::to_string(rows) + "]") || (g.array.empty() && rows != 1)) return std::string();
        std::string out = "{ ";
        for (size_t i = 0; i < values.size(); ++i)
            out += (i ? ", " : "") + (values[i].empty() ? name + (g.array.empty() ? std::string() : "[" + std::to_string(i / 4) + "]") + "." + "xyzw"[i % 4] : values[i]);
        return out + " }";
    }
    // The global at word k is an argument for an out or inout parameter.
    bool outArgument(const Function& f, size_t k) const
    {
        int nest = 0;
        size_t index = 0, j = k - 1;
        for (; j > f.bodyOpen; --j) {
            if (is(j, ")") || is(j, "]") || is(j, "}")) ++nest;
            else if (is(j, "(") || is(j, "[") || is(j, "{")) { if (nest == 0) break; --nest; }
            else if (is(j, ",") && nest == 0) ++index;
        }
        if (!is(j, "(") || !words_[j - 1].name) return false;
        for (const Function& g : functions_) {
            if (g.name != words_[j - 1].text || index >= g.parameters.size()) continue;
            for (size_t p = g.open + 1; p < g.close; ++p) {
                if (words_[p].text != g.parameters[index]) continue;
                for (size_t m = p; m > g.open && !is(m, ","); --m)
                    if (is(m, "out") || is(m, "inout")) return true;
                break;
            }
        }
        return false;
    }

    std::string outputSemantic(const std::string& s) const
    {
        const std::string l = lower(s);
        if (options_.vertex) return l == "position" || l == "position0" ? "SV_Position" : std::string();
        if (l.compare(0, 5, "color") == 0 && l.size() <= 6) return "SV_Target" + (l.size() == 6 ? l.substr(5) : std::string("0"));
        if (l == "depth" || l == "depth0") return "SV_Depth";
        return std::string();
    }
    void outputs()
    {
        if (!options_.vertex) {
            // the place of the pixel: an input, in the parameters of a function or in a struct
            for (size_t k = 1; k + 1 < words_.size(); ++k)
                if (is(k, ":") && (lower(words_[k + 1].text) == "vpos" || lower(words_[k + 1].text) == "vpos0")) change(k + 1, "SV_Position");
        }
        std::set<std::string> returned;
        for (const Function& f : functions_) {
            if (is(f.close + 1, ":")) {
                const std::string with = outputSemantic(words_[f.close + 2].text);
                if (!with.empty()) change(f.close + 2, with);
            } else returned.insert(f.returns);
        }
        for (const std::string& name : returned) {
            const auto s = structs_.find(name);
            if (s == structs_.end()) continue;
            // Only a struct with nothing but outputs of a pixel shader: a struct of a vertex shader has a position or texture coordinates.
            bool only = true;
            for (size_t k = s->second.open; k < s->second.close && !options_.vertex; ++k)
                if (is(k, ":") && outputSemantic(words_[k + 1].text).empty()) only = false;
            for (size_t k = s->second.open; only && k < s->second.close; ++k) {
                const std::string with = is(k, ":") ? outputSemantic(words_[k + 1].text) : std::string();
                if (!with.empty()) change(k + 1, with);
            }
        }
    }

    bool declareSamplers()
    {
        for (const auto& table : options_.tableIndex) {
            const auto s = samplers_.find(table.first);
            if (s == samplers_.end()) return fail("no sampler " + table.first);
        }
        for (const auto& s : samplers_) {
            const auto at = options_.registers.find(s.first);
            std::string slot, sampler;
            if (at != options_.registers.end()) {
                slot = " : register(t" + std::to_string(at->second) + ")";
                sampler = " : register(s" + std::to_string(at->second) + ")";
            }
            const auto texture = options_.textures.find(s.first);
            if (texture != options_.textures.end()) slot = " : register(t" + std::to_string(texture->second) + ")";
            std::string out;
            if (!options_.tableIndex.count(s.first)) out = std::string(textureName(s.second.kind)) + " bf2_t" + s.first + slot + "; ";
            change(samplerAt_[s.first], out + "SamplerState bf2_s" + s.first + sampler + ";");
        }
        return true;
    }
};

} // namespace

bool sm51PixelText(const std::string& text, const Sm51Options& options, std::string& out, std::string& error)
{
    const std::string wide = withoutHalf(text);      // Rewriter keeps a reference
    return Rewriter(wide, options, error).run(out);
}

} // namespace bf2gfx11
