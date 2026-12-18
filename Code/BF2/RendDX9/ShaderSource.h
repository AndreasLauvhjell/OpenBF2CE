#ifndef BF2_RENDDX9_SHADERSOURCE_H
#define BF2_RENDDX9_SHADERSOURCE_H

#include <cstddef>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

namespace dice { namespace hfe { namespace dx9rend {

namespace shaderSourceDetail {

inline bool identifier(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
        || (c >= '0' && c <= '9') || c == '_';
}

inline int terrainHeightFile(const char* path)
{
    const char* base = path;
    for (const char* p = path; *p; ++p)
        if (*p == '/' || *p == '\\') base = p + 1;
    const char* const names[] = { "terrainshader_hi.fx", "terrainshader_shared.fx" };
    for (int file = 0; file < 2; ++file)
    {
        const char* name = names[file];
        std::size_t i = 0;
        while (base[i] && name[i])
        {
            const char c = base[i] >= 'A' && base[i] <= 'Z'
                ? static_cast<char>(base[i] + ('a' - 'A')) : base[i];
            if (c != name[i]) break;
            ++i;
        }
        if (!base[i] && !name[i]) return file + 1;
    }
    return 0;
}

template<std::size_t Count>
inline unsigned int matchTokens(const char* source, unsigned int size, unsigned int at,
                                const char* const (&tokens)[Count])
{
    for (const char* token : tokens)
    {
        while (at < size && (source[at] == ' ' || source[at] == '\t'
                            || source[at] == '\r' || source[at] == '\n')) ++at;
        const unsigned int length = static_cast<unsigned int>(std::strlen(token));
        if (size - at < length || std::memcmp(source + at, token, length) != 0) return 0;
        at += length;
        if (identifier(token[length - 1]) && at < size && identifier(source[at])) return 0;
    }
    return at;
}

inline unsigned int heightAssignmentEnd(const char* source, unsigned int size, unsigned int at,
                                       bool addend)
{
    const char* const withAddend[] = {
        "wPos", ".", "yw", "=", "(", "indata", ".", "Pos1", ".", "xw", "*",
        "vScaleTransY", ".", "xy", ")", "+", "vScaleTransY", ".", "zw", ";"
    };
    const char* const withoutAddend[] = {
        "wPos", ".", "yw", "=", "indata", ".", "Pos1", ".", "xw", "*",
        "vScaleTransY", ".", "xy", ";"
    };
    return addend ? matchTokens(source, size, at, withAddend)
                  : matchTokens(source, size, at, withoutAddend);
}

struct HeightAssignments
{
    unsigned int addend = 0;
    unsigned int multiply = 0;
    unsigned int unknown = 0;
};

// Scans bounded shader tokens; optionally rewrites only the recognised additive assignments.
inline HeightAssignments heightAssignments(char* source, unsigned int& size, bool rewrite)
{
    const char replacement[] = "wPos.yw = indata.Pos1.xw * vScaleTransY.xy;";
    const unsigned int length = sizeof(replacement) - 1;
    HeightAssignments count;
    for (unsigned int at = 0; at < size; )
    {
        // Comments and quoted text are not shader tokens.
        if (at + 1 < size && source[at] == '/' && source[at + 1] == '/')
        {
            at += 2;
            while (at < size && source[at] != '\n' && source[at] != '\r') ++at;
        }
        else if (at + 1 < size && source[at] == '/' && source[at + 1] == '*')
        {
            at += 2;
            while (at + 1 < size && !(source[at] == '*' && source[at + 1] == '/')) ++at;
            at = at + 1 < size ? at + 2 : size;
        }
        else if (source[at] == '"' || source[at] == '\'')
        {
            const char quote = source[at++];
            while (at < size)
            {
                const char c = source[at++];
                if (c == '\\' && at < size) ++at;
                else if (c == quote) break;
            }
        }
        else if (shaderSourceDetail::identifier(source[at]))
        {
            const unsigned int end = source[at] == 'w'
                ? heightAssignmentEnd(source, size, at, true) : 0;
            if (end)
            {
                if (rewrite)
                {
                    std::memcpy(source + at, replacement, length);
                    std::memmove(source + at + length, source + end, size - end);
                    size -= end - at - length;
                    at += length;
                }
                else at = end;
                ++count.addend;
            }
            else
            {
                if (source[at] == 'w' && heightAssignmentEnd(source, size, at, false))
                    ++count.multiply;
                else if (source[at] == 'w')
                {
                    const char* const assignment[] = { "wPos", ".", "yw", "=" };
                    if (matchTokens(source, size, at, assignment)) ++count.unknown;
                }
                do { ++at; } while (at < size && shaderSourceDetail::identifier(source[at]));
            }
        }
        else
            ++at;
    }
    return count;
}

} // namespace shaderSourceDetail

// [CHOSEN, not recovered] Retail fix "Terrain colour passes no longer leave black patches in
// the middle distance" (docs/retail-fixes.md). The caller must establish the inconsistent pair
// before enabling this rewrite. Shared is always preserved. Returns the replacement count.
inline unsigned int correctTerrainShaderHeight(const char* path, char* source, unsigned int& size,
                                               bool inconsistentPair)
{
    if (!inconsistentPair || shaderSourceDetail::terrainHeightFile(path) != 1) return 0;
    return shaderSourceDetail::heightAssignments(source, size, true).addend;
}

// [CHOSEN, not recovered] Find the two literal includes named by the same parent effect.
// Ambiguous, macro-generated or incomplete pairs are left unchanged.
inline bool terrainShaderIncludes(const std::string& parent, std::string (&paths)[2])
{
    std::string text(parent);
    bool block = false, line = false, quoted = false;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i], next = i + 1 < text.size() ? text[i + 1] : 0;
        if (line || block)
        {
            if (line && (c == '\n' || c == '\r')) line = false;
            else if (block && c == '*' && next == '/')
            { text[i++] = ' '; text[i] = ' '; block = false; continue; }
            if (c != '\n' && c != '\r') text[i] = ' ';
        }
        else if (c == '"') quoted = !quoted;
        else if (!quoted && c == '/' && (next == '/' || next == '*'))
        { line = next == '/'; block = next == '*'; text[i++] = ' '; text[i] = ' '; }
    }
    for (std::size_t start = 0; start < text.size(); )
    {
        const std::size_t end = text.find_first_of("\r\n", start);
        const std::string row = text.substr(start, end == std::string::npos ? end : end - start);
        std::size_t at = row.find_first_not_of(" \t");
        if (at != std::string::npos && row[at++] == '#')
        {
            at = row.find_first_not_of(" \t", at);
            if (at != std::string::npos && row.compare(at, 7, "include") == 0)
            {
                at += 7;
                if (at < row.size() && !shaderSourceDetail::identifier(row[at]))
                {
                    at = row.find_first_not_of(" \t", at);
                    if (at != std::string::npos && (row[at] == '"' || row[at] == '<'))
                    {
                        const char close = row[at] == '"' ? '"' : '>';
                        const std::size_t finish = row.find(close, ++at);
                        if (finish != std::string::npos)
                        {
                            const std::string path = row.substr(at, finish - at);
                            const int file = shaderSourceDetail::terrainHeightFile(path.c_str());
                            if (file)
                            {
                                if (!paths[file - 1].empty() && paths[file - 1] != path) return false;
                                paths[file - 1] = path;
                            }
                        }
                    }
                }
            }
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return !paths[0].empty() && !paths[1].empty();
}

// [CHOSEN, not recovered] Diagnostics for the terrain-height retail fix.
enum class TerrainShaderPairDecision { NotInspected, NoPair, MissingSibling, Inconsistent, Consistent, Unsupported };

// The production decision, including why a decoded buffer was preserved or rewritten.
struct TerrainShaderPreparation
{
    TerrainShaderPairDecision pair = TerrainShaderPairDecision::NotInspected;
    unsigned int replacements = 0;
    const char* action = "not-terrain-member";
    const char* pairName() const
    {
        switch (pair)
        {
        case TerrainShaderPairDecision::NoPair: return "no-literal-pair";
        case TerrainShaderPairDecision::MissingSibling: return "missing-sibling";
        case TerrainShaderPairDecision::Inconsistent: return "inconsistent";
        case TerrainShaderPairDecision::Consistent: return "consistent";
        case TerrainShaderPairDecision::Unsupported: return "unsupported";
        default: return "not-inspected";
        }
    }
};

// [CHOSEN, not recovered] Pair decisions belong to the active mod and the parent's named pair,
// not to either archive: FileManager may resolve each include from a different mounted layer.
// readDecoded must perform the ordinary root/include file lookup without applying this fix.
// The first sibling prepared supplies its decoded bytes; the other is read synchronously before
// compilation. Missing siblings leave source untouched and are retried on the next preparation.
class TerrainShaderPairCache
{
public:
    void clear() { std::lock_guard<std::mutex> lock(mutex); decisions.clear(); }

    template<class ReadDecoded>
    unsigned int prepare(const std::string& modPath, const char* path, char* source,
                         unsigned int& size, bool obfuscated, const std::string& parent,
                         ReadDecoded readDecoded, TerrainShaderPreparation* report = nullptr)
    {
        // Effect compilation can run on multiple threads. Protect lookup, read and publication
        // together so reload cannot race a stale decision back into the cache.
        std::lock_guard<std::mutex> lock(mutex);
        TerrainShaderPreparation result;
        if (report) *report = result;
        const int file = shaderSourceDetail::terrainHeightFile(path);
        if (!file) return 0;
        std::string paths[2];
        if (!terrainShaderIncludes(parent, paths))
        {
            if (report) { report->pair = TerrainShaderPairDecision::NoPair; report->action = "no-literal-pair"; }
            return 0;
        }
        std::string key = modPath + "|" + paths[0] + "|" + paths[1]
            + (obfuscated ? "|decoded" : "|plain");
        for (char& c : key)
        {
            if (c == '\\') c = '/';
            else if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        }
        auto hit = decisions.find(key);
        if (hit == decisions.end())
        {
            std::string other;
            if (!readDecoded(paths[file == 1 ? 1 : 0], other))
            {
                if (report) { report->pair = TerrainShaderPairDecision::MissingSibling; report->action = "missing-sibling"; }
                return 0;
            }
            unsigned int otherSize = static_cast<unsigned int>(other.size());
            unsigned int currentSize = size;
            const auto current = shaderSourceDetail::heightAssignments(source, currentSize, false);
            const auto sibling = shaderSourceDetail::heightAssignments(other.empty() ? nullptr : &other[0], otherSize, false);
            const auto hi = file == 1 ? current : sibling;
            const auto shared = file == 1 ? sibling : current;
            const bool inconsistent = hi.addend != 0 && shared.addend == 0 && shared.multiply != 0
                && hi.unknown == 0 && shared.unknown == 0;
            const bool consistent = hi.unknown == 0 && shared.unknown == 0
                && ((hi.addend != 0 && hi.multiply == 0 && shared.addend != 0 && shared.multiply == 0)
                    || (hi.addend == 0 && hi.multiply != 0 && shared.addend == 0 && shared.multiply != 0));
            hit = decisions.emplace(key, inconsistent ? TerrainShaderPairDecision::Inconsistent
                : consistent ? TerrainShaderPairDecision::Consistent : TerrainShaderPairDecision::Unsupported).first;
        }
        result.pair = hit->second;
        result.replacements = correctTerrainShaderHeight(path, source, size,
            hit->second == TerrainShaderPairDecision::Inconsistent);
        result.action = result.replacements ? "rewritten" : file == 2 ? "shared-preserved"
            : hit->second == TerrainShaderPairDecision::Consistent ? "consistent-pair"
            : hit->second == TerrainShaderPairDecision::Inconsistent ? "no-additive-assignment" : "unsupported-pair";
        if (report) *report = result;
        return result.replacements;
    }

private:
    std::mutex mutex;
    std::map<std::string, TerrainShaderPairDecision> decisions;
};

// [CHOSEN, not recovered] Parent tracking for a synchronous source compile. Never dereference
// a foreign compiler pointer: D3DX need not return the buffer supplied by Open. In that case
// the compile's root is authoritative when it names this terrain pair.
class ShaderSourceParents
{
public:
    explicit ShaderSourceParents(const void* data) : root(data) {}
    struct File { std::string path, bytes; };
    const void* root;
    std::map<const void*, File> parents;
    unsigned int corrections = 0;
    unsigned int nullParents = 0, ownParents = 0, foreignParents = 0;

    const char* parentKind() const
    { return foreignParents ? "foreign" : ownParents ? "own" : "null"; }

    const char* parentKind(const void* data) const
    { return !data ? "null" : parents.count(data) ? "own" : "foreign"; }

    template<class ReadDecoded>
    void prepare(TerrainShaderPairCache& cache, const std::string& mod, const char* path,
                 unsigned char* source, unsigned int& size, bool obfuscated,
                 const void* parentData, ReadDecoded readDecoded, TerrainShaderPreparation* report = nullptr)
    {
        if (source != root)
        {
            if (!parentData) ++nullParents;
            else if (parents.count(parentData)) ++ownParents;
            else ++foreignParents;
        }
        auto parent = parents.find(parentData ? parentData : root);
        if (parent == parents.end()) parent = parents.find(root);
        // Snapshot before insertion: source may reuse a released include's address.
        const std::string parentBytes = parent == parents.end() || parent->first == source
            ? std::string() : parent->second.bytes;
        parents[source] = {path, std::string(reinterpret_cast<char*>(source), size)};
        corrections += cache.prepare(mod, path, reinterpret_cast<char*>(source), size,
                                     obfuscated, parentBytes, readDecoded, report) != 0;
    }
};

// [CHOSEN, not recovered] One synchronous compiler invocation per scope. Include callbacks
// run on its calling thread; each thread has its own parent buffers, including nested compiles.
class ShaderSourceScope : public ShaderSourceParents
{
public:
    explicit ShaderSourceScope(const void* root);
    ~ShaderSourceScope();
    ShaderSourceScope(const ShaderSourceScope&) = delete;
    ShaderSourceScope& operator=(const ShaderSourceScope&) = delete;
private:
    ShaderSourceScope* previous;
};

// Decodes shader sources and included fragments in place; plaintext stays unchanged.
inline void decodeShaderSource(unsigned char* buf, unsigned int size)
{
    const unsigned char kObfuscationMagic[10] =
        {0x23, 0x5B, 0x07, 0x02, 0x63, 0x67, 0x02, 0x58, 0x2D, 0x27};
    const char kObfuscationKey[33] = "ca1a450de56a8c4d317d13ebb616d492";
    if (size < 10) return;
    for (int i = 0; i < 10; ++i)
        if (buf[i] != kObfuscationMagic[i]) return;
    for (unsigned int i = 0; i < size; ++i)
        buf[i] = static_cast<unsigned char>(
            ((static_cast<unsigned char>(i) ^ buf[i] ^ kObfuscationKey[i & 0x1F]) - 17) & 0xFF);
}
void deobfuscateShader(unsigned char* source, unsigned int size);

// Prepares root and included shader bytes before either effect compiler or request capture sees
// them. Callers retain their decoding policy and ownership, and must use the returned byte size.
// [CHOSEN, not recovered] Shared source preparation for the terrain height retail fix above.
void prepareShaderSource(const char* path, unsigned char* source, unsigned int& size,
                         bool obfuscated, const void* parentData = nullptr);
void releaseShaderSource(const void* data);

} } }
#endif
