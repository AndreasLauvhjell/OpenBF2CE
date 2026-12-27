// [CHOSEN, not recovered] Own feature, no part of the original game: reads a small text file with values of one level, from Levels/<level>/client_dx12.zip (MapHeat, EnhancedMoon).
// Each line is a word, a blank and the value. Lines with # and empty lines are left out.
#pragma once
#include "EnhancedHeightMaps.h"                   // enhancedReadText
#include "../../RendDX9Abi/Frontier.h"          // logf
#include <algorithm>
#include <cstddef>
#include <string>

namespace dice { namespace hfe { namespace geom {

/// take(word in small letters, value) gives false when it does not know the word or can not use the value; the line is then told in the log. False = there is no such file. what = the word in the log.
template <class Take> bool mapTextRead(const std::string& file, const char* what, Take take)
{
    std::string text;
    if (!enhancedReadText(file.c_str(), text)) return false;
    const char* const blank = " \t\r";
    std::size_t from = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;            // some editors begin a text with these
    while (from < text.size())
    {
        const std::size_t to = (std::min)(text.find('\n', from), text.size());
        std::string line = text.substr(from, to - from);
        from = to + 1;
        line.erase(line.find_last_not_of(blank) + 1);
        line.erase(0, (std::min)(line.find_first_not_of(blank), line.size()));
        if (line.empty() || line[0] == '#') continue;
        const std::size_t end = (std::min)(line.find_first_of(blank), line.size());
        std::string word = line.substr(0, end);
        for (char& c : word) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const std::size_t start = line.find_first_not_of(blank, end);
        if (!take(word, start == std::string::npos ? std::string() : line.substr(start)))
            ::renddx9abi::logf("[enhanced %s] %s: can not read the line \"%s\"", what, file.c_str(), line.c_str());
    }
    return true;
}

} } }
