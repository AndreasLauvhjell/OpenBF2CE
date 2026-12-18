// Linux dedicated-server utility helpers. Header placement is [INFERRED].
#ifndef GAME_UTILITY_MISC_H
#define GAME_UTILITY_MISC_H
#include <string>

namespace dice { namespace hfe {
#if DEDICATED && !defined(_WIN32)
std::string getCDKey(std::string modName);
bool isStringCrypted(const std::string& value);
std::string cryptCDKey(const std::string& value);
std::string getRegistryKeyNameFromModName(std::string modName);
int getXPackProductID(std::string modName);
#endif
} }
#endif
