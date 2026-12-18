// Misc.cpp is attested by the ELF FILE symbol; directory placement is [INFERRED].
#include "Misc.h"
#include "../../Core/StringUtil.h"

// [PLATFORM] These are the dedicated ELF's utility bodies. Client registry/key handling
// remains in its existing platform implementation.
#if DEDICATED && !defined(_WIN32)
namespace dice { namespace hfe {

// ELF local data symbol 0x08AACC54, initialized at 0x0814A23B.
static std::string cryptPrefix("x9392");

// ELF 0x08149F30 / 0x08149FD0: the server does not retrieve or encrypt a local key.
std::string getCDKey(std::string) { return ""; }
std::string cryptCDKey(const std::string&) { return ""; }

// ELF 0x08149F60: a prefix without a following byte does not count as encrypted.
bool isStringCrypted(const std::string& value)
{
    return value.size() > cryptPrefix.size() &&
        value.compare(0, cryptPrefix.size(), cryptPrefix) == 0;
}

// ELF 0x0814A000 / 0x0814A170: only the case-insensitive bare mod name is recognized.
std::string getRegistryKeyNameFromModName(std::string modName)
{
    const int comparison = compareIgnoreCase(modName, std::string("xpack"));
    if (comparison == 0)
        return "Battlefield 2 Special Forces";
    return "";
}
int getXPackProductID(std::string modName)
{
    const int comparison = compareIgnoreCase(modName, std::string("xpack"));
    if (comparison == 0)
        return 1256;
    return -1;
}

} }
#endif
