// [TEMP] [CHOSEN, not recovered] Restart-policy scaffolding with the production SimpleParser.
// No engine, launch, provider file or game content. All strings are synthetic.
#include "../BF2/Game/Main/ModRestartPolicy.h"
#include "../BF2/Game/Main/CommandLineJoin.h"
#include "../BF2/Game/Utility/SimpleParser.h"
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

using dice::hfe::SimpleParser;
namespace cl = dice::hfe::commandLine;
namespace {
unsigned checks = 0, failures = 0;
void check(bool condition, const char* description)
{
    ++checks;
    if (!condition) {
        if (failures < 20) std::printf("FAIL: %s\n", description);
        ++failures;
    }
}
// BF2Engine::parseParameters' names, including both native client additions.
const char* names[] = {
    "help", "?", "dedicated", "multi", "config", "rsconfig", "mapList", "pbPath",
    "joinServer", "port", "password", "modPath", "checkForAvailablePatch", "checkForPatch",
    "ai", "fullscreen", "wx", "wy", "szx", "szy", "noSound", "restart", "skipDXCheck",
    "noStatusMonitor", "demo", "loadLevel", "playerName", "playerPassword", "playNow",
    "hostServer", "lowPriority", "gameMode", "maxPlayers", "ranked", "dropDynamicSpawns",
    "warmupLevel", "onlineProviderConfig", "tutorialMessages"
};

// Model the argv boundary from MacSystem.cpp:30-64, shared by macOS and Linux. Its TU also
// contains process/UI services. SP/TAB/LF/CR separate outside quotes; backslashes before a
// quote are paired, an odd slash escapes the quote, and doubled quotes inside quotes emit one.
std::vector<std::string> split(const std::string& line)
{
    enum Kind { end, separator, slash, quote, literal };
    const auto kind = [](char c) {
        switch (c) {
        case 0: return end;
        case ' ': case '\t': case '\n': case '\r': return separator;
        case '\\': return slash;
        case '"': return quote;
        default: return literal;
        }
    };
    std::vector<std::string> args;
    std::size_t at = 0;
    while (true) {
        while (kind(line.c_str()[at]) == separator) ++at;
        if (kind(line.c_str()[at]) == end) break;
        std::string arg;
        bool quoted = false;
        while (kind(line.c_str()[at]) != end && (quoted || kind(line[at]) != separator)) {
            switch (kind(line[at])) {
            case slash: {
                std::size_t count = 0;
                while (kind(line.c_str()[at]) == slash) { ++count; ++at; }
                if (kind(line.c_str()[at]) == quote) {
                    arg.append(count / 2, '\\');
                    if (count % 2) { arg += '"'; ++at; }
                } else arg.append(count, '\\');
                break;
            }
            case quote:
                if (quoted && kind(line.c_str()[at + 1]) == quote) { arg += '"'; at += 2; }
                else { quoted = !quoted; ++at; }
                break;
            default: arg += line[at++]; break;
            }
        }
        args.push_back(arg);
    }
    return args;
}
std::string nativeLine(const std::string& line)
{
    const std::vector<std::string> args = split(line);
    std::vector<const char*> argv(1, "bf2");
    for (const std::string& arg : args) argv.push_back(arg.c_str());
    return cl::joinArgs(static_cast<int>(argv.size()), argv.data());
}
// Independent value grammar for the inherited mod truncation (SimpleParser.cpp:76-97).
std::string modValue(const std::string& line)
{
    std::size_t start = line.find("+modPath ") + 9;
    if (line[start] == '"') {
        const std::size_t end = line.find('"', ++start);
        return line.substr(start, end - start);
    }
    std::size_t end = start;
    while (end < line.size() && !cl::isParserSpace(line[end])) ++end;
    return line.substr(start, end - start);
}
typedef std::list<std::pair<int, std::string> > Options;
Options parse(SimpleParser& parser, const std::string& line)
{
    Options result;
    parser.parseString(line, result);
    return result;
}
std::string restartLine(const std::string& path, bool joining, bool provider)
{
    // BF2Engine::buildRestartCommandLine's piece order, with synthetic profile values.
    std::string line = std::string(joining ? " +modPath " : "+modPath ") + path;
    line += " +multi 1 +restart 1";
    if (provider) line += " +onlineProviderConfig \"provider files/p.json\"";
    line += " +fullscreen 0";
    if (joining) line += " +joinServer 127.0.0.1 +port 16890";
    line += " +playerName nick +playerPassword ENC";
    return line;
}
bool parserVerdict(SimpleParser& parser, const std::string& path, bool joining, bool provider,
                   bool native)
{
    std::string line = restartLine(path, joining, provider);
    std::string baseline = restartLine("mods/bf2", joining, provider);
    if (native) { line = nativeLine(line); baseline = nativeLine(baseline); }
    Options expected = parse(parser, baseline);
    expected.front().second = modValue(line);
    return parse(parser, line) == expected;
}
void example(SimpleParser& parser, const std::string& path, bool accepted)
{
    const bool actual = dice::hfe::modrestart::acceptableModPath(path);
    check(actual == accepted, path.c_str());
    for (bool joining : { false, true })
        for (bool provider : { false, true })
            for (bool native : { false, true })
                check(!actual || parserVerdict(parser, path, joining, provider, native),
                      "accepted path preserves the exact option sequence and appended values");
}
}

int main()
{
    SimpleParser parser('+');
    for (unsigned i = 0; i < sizeof(names) / sizeof(*names); ++i)
        parser.add(static_cast<int>(i), names[i], "");
    for (const char* path : { "mods/bf2", "mods/xpack", "mods/my mod", "mods/c++ mod",
                              "mods/a + b", "mods/a+1", "mods/x+", "mods/x\\" })
        example(parser, path, true);
    for (const char* path : {
        "mods/+onlineProviderConfig p.json", "mods/x+onlineProviderConfig p.json",
        "mods/x+onlineProviderConfig", "mods/x+onlineProviderConfig ",
        "mods/x+joinServer 6.6.6.6", "mods/x+demo d.con", "mods/x+pbPath evil",
        "mods/x+modPath mods/other", "mods/x+config c.con", "mods/x+help",
        "mods/x+password p", "mods/x+loadLevel l", "mods/x+dedicated 1",
        "mods/x+onlineProviderConfig \"a b.json\"", "mods/\"+onlineProviderConfig p.json",
        "mods/a+b", "mods/x+?", "mods/x+\"help\"", "mods/x\"",
        "mods/x+on\"\"lineProviderConfig p.json", "mods/x+\"\"onlineProviderConfig p.json"
    }) example(parser, path, false);
    example(parser, std::string("mods/x\0+help", 12), false);
    for (const char* name : names) {
        example(parser, std::string("mods/x+") + name, false);
        for (char space : std::string(" \t\r\n\v\f"))
            example(parser, std::string("mods/x") + space + '+' + name + " value", false);
    }
    const std::string installed = "mods/X+ONLINEPROVIDERCONFIG A";
    const std::string server = "mods/x+onlineProviderConfig a";
    bool same = installed.size() == server.size();
    for (std::size_t i = 0; same && i < installed.size(); ++i)
        same = std::tolower(static_cast<unsigned char>(installed[i])) ==
               std::tolower(static_cast<unsigned char>(server[i]));
    check(same && server.size() <= 32, "server spelling matches the installed mod and fits the field");
    check(parserVerdict(parser, installed, true, false, false), "installed spelling alone is inert");
    check(!parserVerdict(parser, server, true, false, false), "server spelling activates an option");
    example(parser, installed, false);
    example(parser, server, false);
    const std::string spaced = restartLine("mods/my mod", false, false);
    check(parse(parser, spaced).front().second == "mods/my", "raw mod path truncates as in retail");
    check(parse(parser, nativeLine(spaced)).front().second == "mods/my", "native mod path truncates too");

    // Saturate the name-initial grammar with synthetic one-letter registered names, instead of
    // checking only today's option names. '?' is already registered above.
    for (char c : std::string("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"))
        parser.add(100 + static_cast<unsigned char>(c), std::string(1, c), "");
    unsigned unsafe = 0, conservative = 0;
    for (unsigned before = 0; before < 256; ++before)
        for (unsigned after = 0; after < 256; ++after) {
            std::string path("mods/x");
            path += static_cast<char>(before);
            path += '+';
            path += static_cast<char>(after);
            path += ' ';
            const bool accepted = dice::hfe::modrestart::acceptableModPath(path);
            const bool raw = parserVerdict(parser, path, true, true, false);
            const bool native = parserVerdict(parser, path, true, true, true);
            unsafe += !raw || !native;
            conservative += !accepted && raw && native;
            check(!accepted || (raw && native), "two-byte sweep: predicate implies parser verdict");
        }
    std::printf("byte sweep: 65536 pairs, %u unsafe, %u conservative refusals\n", unsafe, conservative);
    std::printf("mod restart policy: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
