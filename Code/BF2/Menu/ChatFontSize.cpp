// [CHOSEN, not recovered] OpenBF2 mod: chat and kill feed font size. See ChatFontSize.h.
#include "ChatFontSize.h"
#if !DEDICATED
#include "Font.h"
#include "../External/BFMeme/Style.h"
#include "../External/BFMeme/System.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <vector>

namespace dice { namespace hfe { namespace menu { namespace chat_font_size {
namespace {

struct State
{
    int size;
    std::string files;
    std::vector<std::string> names;   // lower-case file names parsed from files
};

std::string lower(std::string text)
{
    for (std::string::size_type i = 0; i < text.size(); ++i)
        text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    return text;
}

// The file name part of a path ('/' or '\\').
std::string fileName(const std::string& path)
{
    const std::string::size_type slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

void parseNames(State& state)
{
    state.names.clear();
    std::string::size_type start = 0;
    while (start <= state.files.size())
    {
        std::string::size_type end = state.files.find(',', start);
        if (end == std::string::npos) end = state.files.size();
        const std::string item = state.files.substr(start, end - start);
        const std::string::size_type first = item.find_first_not_of(" \t");
        const std::string::size_type last = item.find_last_not_of(" \t");
        if (first != std::string::npos)
            state.names.push_back(lower(fileName(item.substr(first, last - first + 1))));
        start = end + 1;
    }
}

State& state()
{
    static State value = { kRetailSize,
        "ingameChatFontOutline_12.dif,ingameChatFontLocalOutline_12.dif,"
        "ingameChatFontSdf_12.dif,ingameChatFontLocalSdf_12.dif",
        std::vector<std::string>() };
    static bool parsed = false;
    if (!parsed)
    {
        parsed = true;
        parseNames(value);
    }
    return value;
}

bool isListed(const std::string& lowerFile)
{
    const State& current = state();
    for (std::size_t i = 0; i < current.names.size(); ++i)
        if (current.names[i] == lowerFile) return true;
    return false;
}

// Splits "<stem>_<digits>.dif" (any case) into the part up to and including the '_'. False when the
// name has another shape.
bool sizedPrefix(const std::string& path, std::string& prefix)
{
    const std::string::size_type dot = path.size() >= 4 ? path.size() - 4 : std::string::npos;
    if (dot == std::string::npos || lower(path.substr(dot)) != ".dif")
        return false;
    std::string::size_type position = dot;
    while (position > 0 && std::isdigit(static_cast<unsigned char>(path[position - 1])))
        --position;
    if (position == dot || position == 0 || path[position - 1] != '_')
        return false;
    prefix = path.substr(0, position);
    return true;
}

// A size variant this module loaded: the listed font it stands for and its size.
struct Variant
{
    std::string basePath;
    int size;
};
// Keyed by the variant's lower-case file name.
std::map<std::string, Variant>& variants()
{
    static std::map<std::string, Variant> loaded;
    return loaded;
}
// Lower-case paths that failed to load; not tried again until the setting changes.
std::set<std::string>& missing()
{
    static std::set<std::string> paths;
    return paths;
}

// Per list node: the streamed row height and the value this module last wrote.
struct RowHeight
{
    float base;
    float written;
    float spacing;
};
std::map<const void*, RowHeight>& rowHeights()
{
    static std::map<const void*, RowHeight> heights;
    return heights;
}

// Per chat list node: the pitch ratio remapChatRows last used.
std::map<const void*, float>& chatRowRatios()
{
    static std::map<const void*, float> ratios;
    return ratios;
}

// Streamed row pitch / current row pitch of a list node; 1 for an unknown node.
float pitchRatio(const void* node)
{
    const std::map<const void*, RowHeight>::const_iterator found = rowHeights().find(node);
    if (!node || found == rowHeights().end())
        return 1.0f;
    const float current = found->second.written + found->second.spacing;
    if (current <= 0.0f)
        return 1.0f;
    return (found->second.base + found->second.spacing) / current;
}

// Picture nodes that grow with the chat font: the background box behind the chat input.
const char* const kChatBoxes[] = { "SayBg" };

} // namespace

int size() { return state().size; }

void setSize(int value)
{
    if (value < kMinSize) value = kMinSize;
    if (value > kMaxSize) value = kMaxSize;
    state().size = value;
    missing().clear();
}

std::string fontFiles() { return state().files; }

void setFontFiles(const std::string& files)
{
    State& current = state();
    current.files = files;
    parseNames(current);
    missing().clear();
}

bool chooseFont(meme::System* system, std::intptr_t& font)
{
    if (!system || !font)
        return false;
    const std::string name(reinterpret_cast<const Font*>(font)->getName());
    const std::string file = lower(fileName(name));
    std::string basePath;
    if (isListed(file))
    {
        basePath = name;
    }
    else
    {
        const std::map<std::string, Variant>::const_iterator variant = variants().find(file);
        if (variant == variants().end())
            return false;                          // not a chat font
        basePath = variant->second.basePath;
    }

    const int wanted = state().size;
    std::string desired = basePath;
    if (wanted != kRetailSize)
    {
        std::string prefix;
        if (!sizedPrefix(basePath, prefix))
            return false;
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "%d.dif", wanted);
        desired = prefix + suffix;
    }
    if (lower(fileName(desired)) == file)
        return false;                              // already the wanted file
    if (missing().count(lower(desired)))
        return false;

    const std::intptr_t loaded = system->loadFont(desired.c_str());
    if (!loaded)
    {
        missing().insert(lower(desired));
        std::fprintf(stderr, "[chatFontSize] %s not found; keeping %s\n", desired.c_str(), name.c_str());
        return false;
    }
    if (wanted != kRetailSize)
    {
        const Variant entry = { basePath, wanted };
        variants()[lower(fileName(std::string(reinterpret_cast<const Font*>(loaded)->getName())))] = entry;
    }
    font = loaded;
    return true;
}

void applyRowHeight(const void* node, std::intptr_t firstFont, float& rowHeight, float spacing)
{
    std::map<const void*, RowHeight>& heights = rowHeights();
    std::map<const void*, RowHeight>::iterator found = heights.find(node);
    if (found == heights.end())
    {
        const RowHeight fresh = { rowHeight, rowHeight, spacing };
        found = heights.insert(std::make_pair(node, fresh)).first;
    }
    else if (rowHeight != found->second.written)
    {
        found->second.base = rowHeight;            // streamed again: new base
    }
    float scale = 1.0f;
    if (firstFont)
    {
        const std::string file =
            lower(fileName(std::string(reinterpret_cast<const Font*>(firstFont)->getName())));
        const std::map<std::string, Variant>::const_iterator variant = variants().find(file);
        if (variant != variants().end())
            scale = static_cast<float>(variant->second.size) / static_cast<float>(kRetailSize);
    }
    rowHeight = found->second.base * scale;
    found->second.written = rowHeight;
    found->second.spacing = spacing;
}

void forgetNode(const void* node)
{
    rowHeights().erase(node);
    chatRowRatios().erase(node);
}

void remapChatRows(const void* node, int* firstRow, const int* capacity)
{
    if (!node || !firstRow || !capacity)
        return;
    const float ratio = pitchRatio(node);
    chatRowRatios()[node] = ratio;
    if (ratio >= 1.0f)
        return;                                    // retail rows or smaller rows: retail layout
    static const int kOrder[] = { 1, 2, 0, 7, 8 };   // the block order of HudChat::rebuildRows
    int end = 0;
    for (const int kind : kOrder)
    {
        const int retail = firstRow[kind];
        int start = static_cast<int>(static_cast<float>(retail) * ratio + 0.5f);
        if (start < end)
            start = end;
        firstRow[kind] = start;
        end = start + capacity[kind];
    }
}

bool chatRowsStale(const void* node)
{
    if (!node || rowHeights().find(node) == rowHeights().end())
        return false;
    const std::map<const void*, float>::const_iterator used = chatRowRatios().find(node);
    const float last = used == chatRowRatios().end() ? 1.0f : used->second;
    const float now = pitchRatio(node);
    const float difference = now > last ? now - last : last - now;
    return difference > 0.001f;
}

float chatRowHeight(const void* node)
{
    const std::map<const void*, RowHeight>::const_iterator found = rowHeights().find(node);
    if (node && found != rowHeights().end() && found->second.written > 0.0f)
        return found->second.written;
    return static_cast<float>(state().size);
}

bool scaleChatBox(const char* nodeName, const meme::Rect& bounds, meme::Rect& scaled)
{
    const int wanted = state().size;
    if (wanted == kRetailSize || !nodeName)
        return false;
    bool listed = false;
    for (const char* const box : kChatBoxes)
        if (std::strcmp(box, nodeName) == 0)
            listed = true;
    if (!listed)
        return false;
    const float scale = static_cast<float>(wanted) / static_cast<float>(kRetailSize);
    scaled = bounds;
    scaled.width = bounds.width * scale;
    scaled.height = bounds.height * scale;
    return true;
}

} } } }
#endif
