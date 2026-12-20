// Socket factories, platform initialization and readiness waiting. [INFERRED] Source placement.

#include "SocketManager.h"

// [PLATFORM] WSAStartup for init(), and fd_set/select/timeval for sleep(). The two platforms'
// fd_set are structurally different - see the block over sleep().
#if defined(_WIN32)
#  include <winsock2.h>
#else
#  include <sys/select.h>
#  include <sys/time.h>
#  include <unistd.h>
#endif

#include <cstring>
#include <new>
#include "NetworkLayer/Socket/UDPSocket.h"

namespace {
#if defined(_WIN32)
typedef SOCKET NativeSocketHandle;
#else
typedef int NativeSocketHandle;
#endif
} // anonymous namespace

namespace dice {
namespace hfe {
namespace io {

// ds:0x8AC8C9C. Not a statically-initialised pointer - setSocketManager() fills it at runtime from
// BF2EngineSetup::initNetwork, so `= 0` here is correct (unlike the nine in Core/Globals.cpp).
SocketManager* socketManager = 0;

// C1 0x847D410, 14 bytes: install the vptr, nothing else. There are no members to initialise.
// BF2VoipServer.dll 0x1000A250
// BF2.exe 0x006C4F50; bf2_w32ded.exe 0x006724B0.
SocketManager::SocketManager()
{
}

// ELF D1 0x847D440 / D0 0x847D460; no members require teardown.
// BF2.exe 0x006C4F60; dedicated PE 0x006725B0.
SocketManager::~SocketManager()
{
    close(); // ELF 0x847D452/0x847D475; both PEs inline close's WSACleanup.
}

// Initializes the socket subsystem. POSIX returns true without work.
// BF2.exe 0x006C4DA0 / dedicated PE 0x00672290 request Winsock 1.1.
// BF2VoipServer.dll 0x1000A090; identity only, this voice copy differs from the current implementation
bool SocketManager::init()                             // 0x847D490, read: `mov eax, 1`
{
#if defined(_WIN32)
    WSADATA wsaData;
    if (::WSAStartup(MAKEWORD(1, 1), &wsaData) != 0)
        return false;
    if (LOBYTE(wsaData.wVersion) != 1 || HIBYTE(wsaData.wVersion) != 1)
    {
        ::WSACleanup();
        return false;
    }
#endif
    return true;
}

// BF2.exe 0x006C4DE0 / dedicated PE 0x006722F0 tail-call WSACleanup.
// ELF 0x847D4A0 has no socket-subsystem work.
void SocketManager::close()
{
#if defined(_WIN32)
    ::WSACleanup();
#endif
}
bool SocketManager::isInitialized() { return true; }   // 0x847D7E0, read: `mov eax, 1`
bool SocketManager::isLinkActive()  { return true; }   // 0x847D7F0, read: `mov eax, 1`

// Creates a UDP socket and connects to address. Returns null for an empty name or failed resolution/connect.
// The socket is allocated before validation; blocking is forwarded to the socket implementation.
// BF2VoipServer.dll 0x1000A140
ISocket* SocketManager::connect(const std::string& address, bool blocking)
{
    UDPSocket* socket = new UDPSocket();
    ISocket::Address peer;
    std::memset(peer.sockaddr, 0, sizeof(peer.sockaddr));
    peer.length = 16;
    if (!address.empty() && UDPSocket::nameToAddress(address, &peer, 0) == 0
        && socket->connect(peer, blocking))
        return socket;

    delete socket;
    return 0;
}

// ELF 0x847D600 / PE 0x672400. An unconnected, nonblocking socket bound to an ephemeral port.
// BF2VoipServer.dll 0x1000A1C0
ISocket* SocketManager::createSocket()
{
    UDPSocket* socket = new UDPSocket();
    if (!socket->create(false))
    {
        delete socket;
        return 0;
    }
    return socket;
}

// ELF 0x847D650 / PE 0x672440. Both ignore gethostname's result and construct from the uninitialised
// 256-byte buffer directly: no failure guard, forced terminator, or fallback string is shipped.
// BF2VoipServer.dll 0x1000A200
std::string SocketManager::getHostName()
{
    char name[256];
    ::gethostname(name, sizeof(name));
    return std::string(name);
}

// setSocketManager - `new SocketManager()` (operator new(4u)), store into the global, return it.
// BF2EngineSetup::initNetwork tests the return value, not the global.
SocketManager* setSocketManager()
{
    SocketManager* manager = new SocketManager();
    socketManager = manager;                        // ds:0x8AC8C9C
    return manager;
}

// Closes the singleton, frees its storage without destruction, then clears it.
// BF2.exe 0x0068F076; ELF follows the same close-then-deallocate sequence.
void shutdownSocketManager()
{
    if (socketManager)                              // ds:0x8AC8C9C
    {
        socketManager->close();                     // vt +4
        ::operator delete(socketManager);
        socketManager = 0;
    }
}

// Allocates and binds a UDP socket to addressAndPort; returns ownership to the caller on success.
// On failure, deletes the socket and returns null. The address string is passed by value to listen.
// BF2VoipServer.dll 0x1000A0E0
ISocket* SocketManager::listen(const std::string& addressAndPort, bool b)
{
    UDPSocket* socket = new UDPSocket();                    // operator new(0x34), 0x847D4BE

    if (!socket->listen(addressAndPort, b))                 // by value - see above
    {
        delete socket;                                      // vtable-dispatched, 0x847D50x
        return 0;
    }
    return socket;
}

// Waits for socket readability. Timeout truncates to whole seconds, so subsecond values poll.
// Callers must fit FD_SETSIZE. [PLATFORM] Native descriptor-set representation is used;
// [CHOSEN, not recovered] Windows x64 passes zero for select's ignored first argument.
// BF2VoipServer.dll 0x1000A290; identity only, this voice copy differs from the current implementation
void SocketManager::sleep(std::vector<ISocket*>& sockets, float seconds)
{
    struct timeval timeout;
    timeout.tv_sec  = (long)seconds;
    // (seconds - seconds) - reproduced verbatim. See the block above; this is always 0.
    timeout.tv_usec = (long)((seconds - seconds) * 1000.0f);

    fd_set readfds;
    FD_ZERO(&readfds);                                  // [PLATFORM] the hand-rolled clear loop

#if !defined(_WIN64)
    int maxFd = 0;
#endif
    for (std::vector<ISocket*>::const_iterator i = sockets.begin(); i != sockets.end(); ++i)
    {
        // Read the concrete UDP socket handle; all entries must use this implementation.
        UDPSocket* const s = static_cast<UDPSocket*>(*i);
        FD_SET(static_cast<NativeSocketHandle>(s->m_socket), &readfds);
#if !defined(_WIN64)
        if (s->m_socket > maxFd)
            maxFd = s->m_socket;
#endif
    }

    // [UNRESOLVED] The original return type is ambiguous; existing callers ignore select's result.
#if defined(_WIN64)
    ::select(0, &readfds, 0, 0, &timeout);             // native handles remain in fd_array
#else
    ::select(maxFd + 1, &readfds, 0, 0, &timeout);      // nfds ignored on Winsock
#endif
}

} // namespace io
} // namespace hfe
} // namespace dice
