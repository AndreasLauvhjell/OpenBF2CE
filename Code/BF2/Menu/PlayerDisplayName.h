// [CHOSEN, not recovered] A player's name as chat and kill feed lines show it. The server builds a name as
// clan tag, a space, then the name (GameServer), so the name of a player without a tag starts with that space
// and its lines look indented. The displayed copy leaves it out; the player object keeps the full name.
#ifndef MENU_PLAYERDISPLAYNAME_H
#define MENU_PLAYERDISPLAYNAME_H

#include <string>

namespace dice { namespace hfe { namespace hud {

// Drops one leading space. A name that is only a space is kept: the artillery kill line passes one as the
// killer's name.
inline std::string playerDisplayName(const std::string& name)
{
    return name.size() > 1 && name[0] == ' ' ? name.substr(1) : name;
}

} } }

#endif // MENU_PLAYERDISPLAYNAME_H
