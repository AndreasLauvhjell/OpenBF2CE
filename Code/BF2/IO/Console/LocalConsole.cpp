// LocalConsole.cpp is attested by the ELF FILE symbols. Directory [INFERRED].
#include "LocalConsole.h"
#include "Manager.h"
#include "Object.h"
#include "../../Core/StringUtil.h"
#include "Console.h"
#include <cstring>
namespace dice { namespace hfe { namespace console {
// ELF 0x08456220 / 0x08456240 / 0x08456260 destroys its embedded parser.
LocalConsole::~LocalConsole() = default;
// ELF 0x08456290 / 0x084562A0 / 0x084562B0 are unconditional true returns.
bool LocalConsole::connect(const std::string&, int, void (*)(const std::string&)) { return true; }
bool LocalConsole::disconnect() { return true; }
bool LocalConsole::isConnected() { return true; }
// ELF 0x084562C0 / 0x084562F0 always use access mask 2.
Console::ResultType LocalConsole::executeLine(const std::string& line, std::string& result)
{
    return static_cast<ResultType>(m_parser.handleCommand(line, result, static_cast<AccessType>(2)));
}
Console::ResultType LocalConsole::executeLine(const std::string& line)
{
    std::string result;
    return static_cast<ResultType>(m_parser.handleCommand(line, result, static_cast<AccessType>(2)));
}
// ELF 0x08456370 appends status/text pairs; 0x08456480 discards individual results.
bool LocalConsole::executeLines(const std::list<std::string>& lines,
                              std::list<std::pair<ResultType, std::string>>& results)
{
    for (auto it = lines.begin(); it != lines.end(); ++it)
    {
        std::string result;
        const auto status = static_cast<ResultType>(m_parser.handleCommand(*it, result, static_cast<AccessType>(2)));
        results.push_back(std::make_pair(status, result));
    }
    return true;
}
bool LocalConsole::executeLines(const std::list<std::string>& lines)
{
    for (auto it = lines.begin(); it != lines.end(); ++it)
    {
        std::string result;
        m_parser.handleCommand(*it, result, static_cast<AccessType>(2));
    }
    return true;
}
// ELF 0x08456530 appends matches and compares every existing candidate for a common prefix.
int LocalConsole::autoComplete(const char* prefix, const char* type, std::list<std::string>& results)
{
    const auto* objects = manager->getObjects(type);
    if (!objects) return -1;
    const int length = static_cast<int>(std::strlen(prefix));
    for (auto it = objects->begin(); it != objects->end(); ++it)
        if (compareIgnoreCase(prefix, (*it)->m_name, length) == 0)
            results.push_back(std::string((*it)->m_name));
    if (results.empty()) return -1;
    const char* first = results.front().c_str();
    const int limit = static_cast<int>(results.front().size());
    int common = length;
    for (; common < limit; ++common)
        for (auto it = results.begin(); it != results.end(); ++it)
            if (compareIgnoreCase(first, it->c_str(), common + 1) != 0) return common;
    return common;
}
// ELF 0x08456880.
Parser* LocalConsole::getParser() { return &m_parser; }
} } }
