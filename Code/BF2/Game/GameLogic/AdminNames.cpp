// [CHOSEN, not recovered] The shared admin name list - see AdminNames.h. Not a recovered retail file;
// the OpenBF2 personal mod adds it.

#include "AdminNames.h"

namespace dice {
namespace hfe {
namespace admin_names {

namespace {

// Spaces and tabs at either end are not part of a name: the server gives a player without a clan tag
// a name with a space in front, and a list typed by hand may carry spaces around the ';'.
std::string trimmed(const std::string& text)
{
    const std::string::size_type first = text.find_first_not_of(" \t");
    if (first == std::string::npos)
        return std::string();
    const std::string::size_type last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

std::string& sharedListStorage()
{
    static std::string names;
    return names;
}

} // namespace

const std::string& sharedList()
{
    return sharedListStorage();
}

void setSharedList(const std::string& names)
{
    sharedListStorage() = names;
}

bool listContains(const std::string& list, const std::string& name)
{
    const std::string wanted = trimmed(name);
    if (wanted.empty())
        return false;
    std::string::size_type start = 0;
    while (start <= list.size())
    {
        std::string::size_type end = list.find(';', start);
        if (end == std::string::npos)
            end = list.size();
        if (trimmed(list.substr(start, end - start)) == wanted)
            return true;
        start = end + 1;
    }
    return false;
}

bool isSharedAdmin(const std::string& name)
{
    return listContains(sharedListStorage(), name);
}

} // namespace admin_names
} // namespace hfe
} // namespace dice
