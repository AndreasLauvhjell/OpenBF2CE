#pragma once

#include <string>

namespace dice { namespace hfe { namespace modrestart {

// [CHOSEN, not recovered] Retail fix "A mod restart refuses a mod path that carries a command-line option"
// (docs/retail-fixes.md). Accept NUL-free mod paths without double quotes or '+' immediately
// followed by an ASCII letter or '?'. SimpleParser scans every '+', even inside a value, and
// matches a registered name plus a literal space; every registered name starts with a letter
// or '?'. Quotes are refused because the native restart splitter removes them and can expose
// such a name or change the following options' values. Without quotes, splitting and joining
// cannot create a new name after '+'. Plain whitespace retains retail's value truncation;
// this prevents option smuggling, not every failure to round-trip a mod path.
inline bool acceptableModPath(const std::string& path)
{
    for (std::string::size_type i = 0; i < path.size(); ++i)
    {
        if (path[i] == '\0' || path[i] == '"')
            return false;
        if (path[i] != '+' || i + 1 == path.size())
            continue;
        const char next = path[i + 1];
        if ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') || next == '?')
            return false;
    }
    return true;
}

} } }
