// [CHOSEN, not recovered] OpenBF2 server player name length. See PlayerNameSettings.h.

#include "PlayerNameSettings.h"

namespace dice {
namespace hfe {
namespace player_name_settings {

namespace {
int s_maxLength = 31;
}

int  maxPlayerNameLength()          { return s_maxLength; }
void setMaxPlayerNameLength(int n)  { s_maxLength = n < 1 ? 1 : (n > 31 ? 31 : n); }

} // namespace player_name_settings
} // namespace hfe
} // namespace dice
