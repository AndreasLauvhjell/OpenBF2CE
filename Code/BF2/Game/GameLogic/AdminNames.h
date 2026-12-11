// [CHOSEN, not recovered] The server's shared admin name list: an OpenBF2 extension, not a recovered
// Battlefield 2 1.50 feature (retail has no list of admin names). openbf2.sv.admins "Name1;Name2"
// counts for every admin feature that asks here: admin third person, and admin free camera where
// that feature is present. A feature's own list stays valid next to it.

#ifndef GAME_GAMELOGIC_ADMINNAMES_H
#define GAME_GAMELOGIC_ADMINNAMES_H

#include <string>

namespace dice {
namespace hfe {
namespace admin_names {

// Server: the semicolon separated name list, as typed (openbf2.sv.admins). Empty by default.
const std::string& sharedList();
void setSharedList(const std::string& names);

// True when the name matches one entry of a semicolon separated list exactly, ignoring spaces and
// tabs at either end of both. An empty name matches nothing.
bool listContains(const std::string& list, const std::string& name);

// Server: true when the name is in openbf2.sv.admins.
bool isSharedAdmin(const std::string& name);

} // namespace admin_names
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_ADMINNAMES_H
