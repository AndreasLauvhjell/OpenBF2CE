// [CHOSEN, not recovered] OpenBF2 client network settings. See ClientNetSettings.h.

#include "ClientNetSettings.h"

namespace dice {
namespace hfe {
namespace client_net_settings {

namespace {

struct State
{
    int   bloodSync;

    State() : bloodSync(2) {}
};

State& state()
{
    static State value;
    return value;
}

} // namespace

int  bloodSync()                           { return state().bloodSync; }
void setBloodSync(int mode)                 { state().bloodSync = mode < 0 ? 0 : (mode > 2 ? 2 : mode); }

} // namespace client_net_settings
} // namespace hfe
} // namespace dice
