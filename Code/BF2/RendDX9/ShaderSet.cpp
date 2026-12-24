// [CHOSEN, not recovered] See ShaderSet.h.
#ifdef BF2_IMAGE_RENDDX9
#include "ShaderSet.h"
#include "RendDX9Base.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"      // logf
#include "../../RendDX9Abi/PluginEntry.h"   // fileManager
#include "../Platform/Gfx11/Switch.h"       // rendererName
#include "../RendMisc/IRenderer.h"          // isExpansionPack

#include <atomic>
#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

extern IBase* g_Renderer;     // BF2Render.cpp

namespace shaderset {

namespace {

const char* const kMount = "shadersets/";       // where the zip is mounted

typedef std::set<std::string> Files;            // lower case, relative to the folder of the set

std::atomic<bool> g_enabled(false);
thread_local int  t_stock = 0;

std::mutex         g_lock;                      // the rest
std::string        g_set;                       // the chosen set, empty = none
Files              g_files;
bool               g_night = false;             // the map of the last select()
bool               g_reported = false;          // reportBroken said it for this level
bool               g_hashKnown = false;
unsigned long long g_hash = 0;

std::string lower(const std::string& text)
{
    std::string out(text);
    for (char& c : out)
        c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool startsWith(const std::string& text, const char* prefix)
{
    return text.compare(0, std::strlen(prefix), prefix) == 0;
}

// Names become folders in Documents, whose whole path must stay below 260 characters.
bool usableName(const std::string& name)
{
    if (name.empty() || name.size() > 40)
        return false;
    for (const char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
            return false;
    return true;
}

// The part of a shader name behind "shaders/". False for any other path.
bool shaderFile(const std::string& path, std::string& file)
{
    const std::string low = lower(path);
    std::string::size_type at = 0;
    if (startsWith(low, "mods/"))
    {
        at = low.find('/', 5);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    if (low.compare(at, 8, "shaders/") != 0)
        return false;
    file = low.substr(at + 8);
    return !file.empty();
}

bool readText(const std::string& path, std::string& text)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(path, 2, 0, 0))
        return false;
    const int size = stream.getSize();
    text.resize(size > 0 ? static_cast<std::size_t>(size) : 0u);
    return text.empty() || stream.read(&text[0], static_cast<unsigned int>(text.size())) == text.size();
}

// <shaderset>name</shaderset> of the map description, in lower case. The game's own reader passes over elements it does not know.
std::string setOfMap(const std::string& modDirectory, const std::string& level)
{
    const std::string file = "levels/" + level + "/Info/" + level + ".desc";
    std::string text;
    if (!readText(modDirectory + "/" + file, text) && !readText(file, text))    // the second one also finds a map of mods/bf2
        return std::string();
    text = lower(text);
    for (std::string::size_type at; (at = text.find("<!--")) != std::string::npos;)
    {
        const std::string::size_type end = text.find("-->", at + 4);
        text.erase(at, end == std::string::npos ? std::string::npos : end + 3 - at);
    }
    const char* const element = "<shaderset";
    std::string::size_type at = text.find(element);
    if (at == std::string::npos)
        return std::string();
    at += std::strlen(element);
    const std::string::size_type open = text.find('>', at);
    if (open == std::string::npos || text[open - 1] == '/')
        return std::string();
    const std::string::size_type close = text.find('<', open);
    std::string name = text.substr(open + 1, close == std::string::npos ? std::string::npos : close - open - 1);
    const char* const space = " \t\r\n";
    const std::string::size_type first = name.find_first_not_of(space);
    return first == std::string::npos ? std::string() : name.substr(first, name.find_last_not_of(space) - first + 1);
}

// The files of a set. False when there is none of that name.
bool filesOf(const std::string& name, Files& files)
{
    files.clear();
    if (!::dice::hfe::fileManager)
        return false;
    const std::string folder = kMount + name + "/";
    std::list< ::dice::hfe::io::FileInfo> found;
    ::dice::hfe::fileManager->findFiles(::renddx9abi::makeHostString(folder), true, found);
    for (std::list< ::dice::hfe::io::FileInfo>::const_iterator f = found.begin(); f != found.end(); ++f)
        if (!f->isDirectory)
            files.insert(lower(f->name.c_str()));
    if (files.empty())
        return false;
    // The level load reads shaders from archives only, and only archives are part of the check of a server.
    ::renddx9abi::EngineStream probe;
    if (probe.open(folder + *files.begin(), 2, 0, 0) && ::dice::hfe::fileManager->isLastFileOpenedFromArchive())
        return true;
    ::renddx9abi::logf("[shader set] '%s' is a loose folder. Shader sets are only read from a zip that is mounted at ShaderSets", name.c_str());
    files.clear();
    return false;
}

unsigned long long mix(unsigned long long hash, const char* data, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        hash = (hash ^ static_cast<unsigned char>(data[i])) * 1099511628211ull;
    return hash;
}

const std::string& modName()
{
    static const std::string name = [] {
        std::string directory;
        readStringSettingDefault("GSModDirectory", "mods/bf2", directory);
        directory = lower(directory);
        while (!directory.empty() && directory.back() == '/')
            directory.erase(directory.size() - 1);
        const std::string::size_type cut = directory.rfind('/');
        if (cut != std::string::npos)
            directory.erase(0, cut + 1);
        if (directory.size() > 40)
        {
            const unsigned long long hash = mix(14695981039346656037ull, directory.data(), directory.size());
            directory.resize(32);
            const char* const digits = "0123456789abcdef";
            directory += '-';
            for (int shift = 0; shift < 28; shift += 4)
                directory += digits[(hash >> shift) & 15u];
        }
        return directory.empty() ? std::string("bf2") : directory;
    }();
    return name;
}

bool expansionShaders()
{
    return g_Renderer && static_cast<IRenderer*>(g_Renderer)->isExpansionPack();
}

} // namespace

bool enabled() { return g_enabled.load(std::memory_order_relaxed); }
void setEnabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }

bool select(const std::string& modDirectory, const std::string& levelName, bool nightMap, bool archiveChanged)
{
    std::string set;
    Files files;
    if (enabled())
    {
        const std::string level = lower(levelName);
        const std::string wanted = setOfMap(modDirectory, levelName);
        const char* const lighting = nightMap ? "night" : "day";
        const char* const stock = nightMap ? "xpack" : "bf2";
        if (!wanted.empty())
        {
            if (usableName(wanted) && filesOf(wanted, files))
                set = wanted;
            else
                ::renddx9abi::logf("[shader set] map %s asks for set '%s', which is not in ShaderSets: the next one is tried", levelName.c_str(),
                                   wanted.c_str());
        }
        if (set.empty() && usableName(level) && filesOf(level, files))
            set = level;
        if (set.empty() && filesOf(lighting, files))
            set = lighting;
        if (set.empty() && filesOf("default", files))
        {
            ::renddx9abi::logf("[shader set] map %s: no set '%s', set 'default' is used", levelName.c_str(), lighting);
            set = "default";
        }
        if (set.empty())
            ::renddx9abi::logf("[shader set] map %s: no set '%s' and no set 'default', the %s shaders are used", levelName.c_str(), lighting, stock);
        else
            ::renddx9abi::logf("[shader set] map %s: set '%s', %u file(s), the rest from %s", levelName.c_str(), set.c_str(),
                               static_cast<unsigned int>(files.size()), stock);
    }

    std::lock_guard<std::mutex> guard(g_lock);
    const bool changed = set != g_set || files != g_files;
    g_set.swap(set);
    g_files.swap(files);
    g_night = nightMap;
    g_reported = false;
    if (changed || archiveChanged)
        g_hashKnown = false;
    return changed;
}

bool has(const std::string& path)
{
    std::string file;
    if (t_stock != 0 || !shaderFile(path, file))
        return false;
    std::lock_guard<std::mutex> guard(g_lock);
    return g_files.count(file) != 0;
}

std::string resolve(const std::string& path)
{
    std::string file;
    if (t_stock != 0 || !shaderFile(path, file))
        return path;
    std::lock_guard<std::mutex> guard(g_lock);
    return g_files.count(file) != 0 ? kMount + g_set + "/" + file : path;
}

void addFiles(std::list< ::dice::hfe::io::FileInfo>& files)
{
    Files known;
    for (std::list< ::dice::hfe::io::FileInfo>::const_iterator f = files.begin(); f != files.end(); ++f)
        known.insert(lower(f->name.c_str()));
    std::lock_guard<std::mutex> guard(g_lock);
    for (Files::const_iterator name = g_files.begin(); name != g_files.end(); ++name)
    {
        if (name->find('/') != std::string::npos || known.count(*name) != 0)
            continue;
        ::dice::hfe::io::FileInfo info = ::dice::hfe::io::FileInfo();
        info.name = ::renddx9abi::makeHostString(*name);
        files.push_back(info);
    }
}

Stock::Stock() { ++t_stock; }
Stock::~Stock() { --t_stock; }

bool canUseStock()
{
    if (t_stock != 0)
        return false;
    std::lock_guard<std::mutex> guard(g_lock);
    return !g_files.empty();
}

void reportBroken(const std::string& effect)
{
    std::string set;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        if (g_reported)
            return;
        g_reported = true;
        set = g_set;
    }
    ::renddx9abi::logf("[shader set] set '%s': %s does not compile. The stock shaders are used for it (and for the next ones, without a line each)",
                       set.c_str(), effect.c_str());
}

std::string cacheFolder()
{
    const bool night = expansionShaders();
    std::string set;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        set = g_set;
    }
    if (set.empty())
        set = night ? "night" : "day";
    else if (night && set != "night")
        set += "-night";
    else if (!night && set == "night")
        set += "-day";
    return "@HOME@/cache/" + modName() + "/" + ::bf2gfx11::rendererName() + "/" + set + "/";
}

unsigned long long contentHash()
{
    {
        std::lock_guard<std::mutex> guard(g_lock);
        if (g_hashKnown)
            return g_hash;
    }
    std::list< ::dice::hfe::io::FileInfo> found;
    if (::dice::hfe::fileManager)
        ::dice::hfe::fileManager->findFiles(::renddx9abi::makeHostString("shaders/"), true, found);     // a path with the mod in front finds no archive
    std::set<std::string> names;
    for (std::list< ::dice::hfe::io::FileInfo>::const_iterator f = found.begin(); f != found.end(); ++f)
        if (!f->isDirectory)
            names.insert(lower(f->name.c_str()));
    {
        std::lock_guard<std::mutex> guard(g_lock);
        names.insert(g_files.begin(), g_files.end());
    }
    const std::string stock = expansionShaders() ? "mods/xpack/shaders/" : "mods/bf2/shaders/";
    unsigned long long hash = 14695981039346656037ull;
    std::size_t bytes = 0;
    std::string text;
    for (std::set<std::string>::const_iterator name = names.begin(); name != names.end(); ++name)
    {
        text.clear();
        const bool read = readText(resolve(stock + *name), text);
        hash = mix(hash, name->c_str(), name->size() + 1);      // with the end mark, so that name and text cannot trade places
        hash = mix(hash, read ? "1" : "0", 1);
        hash = mix(hash, text.data(), text.size());
        bytes += text.size();
    }
    std::lock_guard<std::mutex> guard(g_lock);
    g_hash = hash;
    g_hashKnown = true;
    ::renddx9abi::logf("[shader set] shader files: %u, %u KB, content %016llx", static_cast<unsigned int>(names.size()),
                       static_cast<unsigned int>(bytes / 1024), hash);
    return hash;
}

} // namespace shaderset
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
