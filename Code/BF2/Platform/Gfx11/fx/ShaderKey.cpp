// [CHOSEN, not recovered] See ShaderKey.h.
#include "ShaderKey.h"
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bf2gfx11 {
namespace {

// A part of the source text (the project builds as C++14).
struct View {
    const char* text = nullptr;
    size_t size = 0;
    View() = default;
    View(const char* t, size_t n) : text(t), size(n) {}
    explicit View(const std::string& s) : text(s.data()), size(s.size()) {}
    char operator[](size_t i) const { return text[i]; }
    bool empty() const { return !size; }
    bool operator==(const View& o) const { return size == o.size && std::memcmp(text, o.text, size) == 0; }
    template<size_t N> bool operator==(const char (&word)[N]) const { return size == N - 1 && std::memcmp(text, word, N - 1) == 0; }
    template<class T> bool operator!=(const T& o) const { return !(*this == o); }
};
struct ViewHash {
    size_t operator()(const View& v) const
    {
        uint64_t h = 14695981039346656037ull;
        for (size_t i = 0; i < v.size; ++i) h = (h ^ static_cast<unsigned char>(v.text[i])) * 1099511628211ull;
        return static_cast<size_t>(h ^ (h >> 32));
    }
};

bool nameStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool blank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

// One declaration at file level, or one preprocessor line.
struct Piece {
    size_t first = 0, last = 0;   // tokens [first, last)
    View name;                    // empty: always part of the key
};

// Splits the text into names, numbers, strings, preprocessor lines and single characters.
void split(const std::string& s, std::vector<View>& out)
{
    const char* const p = s.data();
    const size_t n = s.size();
    bool fresh = true;            // only blanks since the last line end
    for (size_t i = 0; i < n;) {
        const char c = p[i];
        if (blank(c)) { fresh = fresh || c == '\n'; ++i; continue; }
        if (c == '/' && i + 1 < n && p[i + 1] == '/') { while (i < n && p[i] != '\n') ++i; continue; }
        if (c == '/' && i + 1 < n && p[i + 1] == '*') {
            const size_t end = s.find("*/", i + 2);
            i = end == std::string::npos ? n : end + 2;
            continue;
        }
        size_t e = i + 1;
        if (c == '#' && fresh) {
            // to the line end; a backslash before it continues the line
            while (e < n && !(p[e] == '\n' && p[e - 1] != '\\' && !(p[e - 1] == '\r' && p[e - 2] == '\\'))) ++e;
        } else if (nameStart(c)) {
            while (e < n && (nameStart(p[e]) || digit(p[e]))) ++e;
        } else if (digit(c) || (c == '.' && e < n && digit(p[e]))) {
            while (e < n && (nameStart(p[e]) || digit(p[e]) || p[e] == '.' ||
                             ((p[e] == '+' || p[e] == '-') && (p[e - 1] == 'e' || p[e - 1] == 'E')))) ++e;
        } else if (c == '"') {
            while (e < n && p[e] != '"') e += p[e] == '\\' ? 2 : 1;
            e = e < n ? e + 1 : n;
        } else if (e < n && ((std::strchr("+-&|<>=", c) && p[e] == c) || (std::strchr("+-*/%&|^<>=!", c) && p[e] == '='))) {
            ++e;                  // "a++ + b" and "a + ++b" stay different
        }
        fresh = false;
        out.push_back(View(p + i, e - i));
        i = e;
    }
}

bool isLineDirective(View t)
{
    size_t i = 1;
    while (i < t.size && (t[i] == ' ' || t[i] == '\t')) ++i;
    return t.size >= i + 4 && std::memcmp(t.text + i, "line", 4) == 0;
}

bool objectType(const View& t)
{
    return t == "sampler" || t == "sampler1D" || t == "sampler2D" || t == "sampler3D" || t == "samplerCUBE" ||
           t == "texture" || t == "texture1D" || t == "texture2D" || t == "texture3D" || t == "textureCUBE" ||
           t == "Texture2D" || t == "Texture3D" || t == "TextureCube" || t == "SamplerState" || t == "SamplerComparisonState";
}

// True when token i opens the annotation of a texture or sampler: "texture Map < string File = "x"; >;". Not the type in "Texture2D<float4> Map".
bool opensAnnotation(const std::vector<View>& t, size_t first, size_t i)
{
    return t[i] == "<" && i > first + 1 && nameStart(t[i - 1][0]) && objectType(t[first]);
}

// The name under which a declaration can be left out, or empty when it must stay. `end` is one past its last token.
View removableName(const std::vector<View>& t, size_t first, size_t end)
{
    if (first >= end) return View();
    if (t[first] == "struct") {
        // "struct Name { ... };" only. With a variable behind the brace it declares a global.
        const bool plain = first + 2 < end && nameStart(t[first + 1][0]) && t[first + 2] == "{" &&
                           t[end - 1] == ";" && t[end - 2] == "}";
        return plain ? t[first + 1] : View();
    }
    if (t[first] == "typedef") return end - first >= 4 && nameStart(t[end - 2][0]) ? t[end - 2] : View();

    // The compiler gives textures and samplers a slot only when the shader reads them; they take no place in the
    // constant buffer. Static variables are not in it either.
    bool free = objectType(t[first]), assigned = false;
    size_t open = 0, commas = 0;
    int depth = 0;
    for (size_t i = first; i < end; ++i) {
        const View v = t[i];
        if (depth == 0 && v == "static") free = true;
        if (depth == 0 && v == "=") { assigned = true; break; }
        if (depth == 0 && v == "," ) ++commas;
        if (depth == 0 && v == "(" && !open) open = i;
        if (v == "(" || v == "[" || v == "{") ++depth;
        else if (v == ")" || v == "]" || v == "}") --depth;
    }
    // A function: a name before the first bracket that is not a register reservation, and no "=" before the body.
    if (open > first + 1 && nameStart(t[open - 1][0]) && t[open - 1] != "register" && t[open - 1] != "packoffset" &&
        nameStart(t[open - 2][0]) && t[first] != "cbuffer" && t[first] != "tbuffer" && !assigned)
        return t[open - 1];
    if (!free || commas) return View();
    // "static const float4 name[3] = ..." : the last name before "[", "=" or ";".
    size_t i = first;
    while (i < end && t[i] != "[" && t[i] != "=" && t[i] != ";" && t[i] != ":" && !opensAnnotation(t, first, i)) ++i;
    if (i == end || i == first || !nameStart(t[i - 1][0])) return View();
    // a list behind the first value declares more names
    depth = 0;
    for (size_t k = i; k < end; ++k) {
        if (t[k] == "(" || t[k] == "[" || t[k] == "{") ++depth;
        else if (t[k] == ")" || t[k] == "]" || t[k] == "}") --depth;
        else if (depth == 0 && t[k] == ",") return View();
    }
    return t[i - 1];
}

// A text cut into declarations.
struct Pieces {
    std::vector<View> tokens;
    std::vector<Piece> pieces;
    std::unordered_multimap<View, size_t, ViewHash> byName;
    bool closed = true;           // the last declaration is complete, so more text can follow
};

void cut(const std::string& source, Pieces& out)
{
    std::vector<View>& tokens = out.tokens;
    std::vector<Piece>& pieces = out.pieces;
    tokens.reserve(source.size() / 3);
    split(source, tokens);
    for (size_t i = 0; i < tokens.size();) {
        Piece piece;
        piece.first = i;
        if (tokens[i][0] == '#') {
            piece.last = ++i;
            if (!isLineDirective(tokens[piece.first])) pieces.push_back(piece);
            continue;
        }
        // to ";" at file level, or to the "}" of a function body
        const View first = tokens[i];
        const bool buffer = first == "cbuffer" || first == "tbuffer", named = first == "struct" || first == "typedef";
        int depth = 0;
        bool body = false, assigned = false;
        out.closed = false;
        for (; i < tokens.size(); ++i) {
            if (depth == 0 && opensAnnotation(tokens, piece.first, i))
                while (i + 1 < tokens.size() && tokens[i] != ">") ++i;     // its ";" and "=" do not end or assign anything
            const View t = tokens[i];
            if (t == "(" || t == "[" || t == "{") {
                if (depth == 0 && t == "{" && !assigned && !named) body = buffer || !removableName(tokens, piece.first, i).empty();
                ++depth;
            } else if (t == ")" || t == "]" || t == "}") {
                if (depth) --depth;
                if (depth == 0 && t == "}" && body) { ++i; out.closed = true; break; }
            } else if (depth == 0 && t == "=") {
                assigned = true;
            } else if (depth == 0 && t == ";") { ++i; out.closed = true; break; }
        }
        piece.last = i;
        piece.name = removableName(tokens, piece.first, piece.last);
        pieces.push_back(piece);
    }
    for (size_t i = 0; i < pieces.size(); ++i)
        if (!pieces[i].name.empty()) out.byName.emplace(pieces[i].name, i);
}

// The text of an effect stands in front of each of its shaders and takes nearly all of the time. An effect has two, one for each stage.
struct Kept {
    std::string text;             // `pieces` points into it
    Pieces pieces;
};

const Pieces& cutKept(const char* text, size_t size)
{
    static thread_local std::unique_ptr<Kept> kept[2];
    const auto is = [&](const std::unique_ptr<Kept>& k) { return k && k->text.size() == size && std::memcmp(k->text.data(), text, size) == 0; };
    if (!is(kept[0])) {
        std::swap(kept[0], kept[1]);
        if (!is(kept[0])) {
            kept[0].reset(new Kept);
            kept[0]->text.assign(text, size);
            cut(kept[0]->text, kept[0]->pieces);
        }
    }
    return kept[0]->pieces;
}

} // namespace

std::string shaderKeyText(const std::string& source, const std::string& entry, size_t shared)
{
    // Up to two parts: the text of the effect and what this shader adds to it.
    const Pieces* part[2] = {};
    std::string rest;
    Pieces own;
    size_t parts = 0;
    if (shared && shared < source.size() && (source[shared - 1] == '\n' || source[shared] == '\n')) {
        const Pieces& front = cutKept(source.data(), shared);
        if (front.closed) {
            part[parts++] = &front;
            rest.assign(source, shared, std::string::npos);
        }
    }
    cut(parts ? rest : source, own);
    part[parts++] = &own;

    std::vector<char> used[2];
    std::vector<std::pair<size_t, size_t>> open;      // part, piece
    const auto refer = [&](const View& name) {
        for (size_t p = 0; p < parts; ++p) {
            const auto range = part[p]->byName.equal_range(name);
            for (auto it = range.first; it != range.second; ++it)
                if (!used[p][it->second]) { used[p][it->second] = 1; open.emplace_back(p, it->second); }
        }
    };
    for (size_t p = 0; p < parts; ++p) used[p].assign(part[p]->pieces.size(), 0);
    refer(View(entry));
    for (size_t p = 0; p < parts; ++p)
        for (size_t i = 0; i < part[p]->pieces.size(); ++i)
            if (part[p]->pieces[i].name.empty()) { used[p][i] = 1; open.emplace_back(p, i); }
    while (!open.empty()) {
        const Pieces& of = *part[open.back().first];
        const Piece& piece = of.pieces[open.back().second];
        open.pop_back();
        for (size_t i = piece.first; i < piece.last; ++i) {
            if (nameStart(of.tokens[i][0])) refer(of.tokens[i]);
            else if (of.tokens[i][0] == '#') {                 // names in a macro count as references
                const View line = of.tokens[i];
                for (size_t k = 1; k < line.size;) {
                    if (!nameStart(line[k])) { ++k; continue; }
                    size_t e = k + 1;
                    while (e < line.size && (nameStart(line[e]) || digit(line[e]))) ++e;
                    refer(View(line.text + k, e - k));
                    k = e;
                }
            }
        }
    }

    std::string out;
    out.reserve(source.size() / 2);
    for (size_t p = 0; p < parts; ++p)
        for (size_t n = 0; n < part[p]->pieces.size(); ++n) {
            if (!used[p][n]) continue;
            const Piece& piece = part[p]->pieces[n];
            for (size_t i = piece.first; i < piece.last; ++i) {
                const View t = part[p]->tokens[i];
                if (t[0] == '#') {
                    if (isLineDirective(t)) continue;
                    out += '\n';
                    out.append(t.text, t.size);
                    out += '\n';
                    continue;
                }
                out.append(t.text, t.size);
                out += ' ';
            }
        }
    return out;
}

} // namespace bf2gfx11
