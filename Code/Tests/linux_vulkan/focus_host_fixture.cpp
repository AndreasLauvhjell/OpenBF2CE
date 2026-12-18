// TEST FIXTURE [CHOSEN, not recovered] Only the activation queries used by the forwarding device.
// Standalone graphics checks have no engine host; default to active with no deactivations.
#include "focus_host_fixture.h"
#include "../../BF2/Platform/Host/ClientHost.h"

namespace {
unsigned int losses = 0;
bool applicationActive = true;
}

namespace bf2focusfixture {
void setActivation(unsigned int deactivations, bool active)
{
    losses = deactivations;
    applicationActive = active;
}
}

namespace dice { namespace hfe { namespace host {
ClientHost::ClientHost() : m_impl(nullptr) {}
ClientHost::~ClientHost() = default;
ClientHost& ClientHost::instance() { static ClientHost host; return host; }
unsigned int ClientHost::deactivationCount() const { return losses; }
bool ClientHost::isAppActive() const { return applicationActive; }
} } }
