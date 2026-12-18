// Matchmaking backend interface implemented by GameSpyBackend.
// [INFERRED] header placement; callers use typed virtual dispatch.

#ifndef GAME_MATCHMAKING_SERVER_MMBACKEND_H     // [INFERRED] guard style
#define GAME_MATCHMAKING_SERVER_MMBACKEND_H

namespace dice {
namespace hfe {

class GameSpyCDKeyAuthenticator;

class MMBackend
{
public:
    virtual ~MMBackend() {}
    // ELF table 0x0888DDC8 / dedicated PE 0x007EAED4: after the destructor slots,
    // isInitialized, name, shutdown, update, authenticator retain this order.
    virtual bool isInitialized() const = 0;                    // did the backend come up
    virtual const char* getName() const = 0;
    virtual void shutdown() = 0;                               // tear down the backend's services
    virtual void update() = 0;                                 // per-tick (qr2_think when up)
    virtual GameSpyCDKeyAuthenticator* getAuthenticator() = 0; // the CD-key authenticator it owns
};

} // namespace hfe
} // namespace dice

#endif // GAME_MATCHMAKING_SERVER_MMBACKEND_H
