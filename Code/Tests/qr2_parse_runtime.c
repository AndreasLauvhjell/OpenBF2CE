/* [TEMP] [CHOSEN, not recovered] Production qr2 parser with an observed send boundary.
 * No SDK initialization, sockets, DNS, game content, or server main loop. */
#include "../BF2/External/GameSpy/common/gsCommon.h"

static unsigned sends;
static char reply[2048];
static size_t reply_size;

static ssize_t observe_sendto(int socket, const void *data, size_t size, int flags,
                              const struct sockaddr *address, socklen_t address_size)
{
    (void)socket; (void)flags; (void)address; (void)address_size;
    if (size > sizeof(reply)) abort();
    ++sends;
    memcpy(reply, data, size);
    reply_size = size;
    return (ssize_t)size;
}

#undef sendto
#define sendto observe_sendto
#include "../BF2/External/GameSpy/qr2/qr2.c"
#undef sendto

static unsigned checks, keys;
static void check(int ok, const char *message)
{
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", message); exit(1); }
}

static void server_key(int key, qr2_buffer_t buffer, void *user)
{
    (void)user;
    check(key == HOSTNAME_KEY, "requested server key");
    ++keys;
    qr2_buffer_addA(buffer, "fixture");
}

static void key_list(qr2_key_type type, qr2_keybuffer_t buffer, void *user)
{
    (void)user;
    if (type == key_server) qr2_keybuffer_add(buffer, HOSTNAME_KEY);
}

static void parse(qr2_t record, const unsigned char *payload, size_t size)
{
    char packet[32] = { (char)0xfe, (char)0xfd, 0, 1, 2, 3, 4 };
    struct sockaddr_in sender;
    memset(&sender, 0, sizeof(sender));
    sender.sin_family = AF_INET;
    sender.sin_port = htons(16890);
    sender.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    memcpy(packet + 7, payload, size);
    sends = keys = 0;
    reply_size = 0;
    qr2_parse_queryA(record, packet, (int)size + 7, (struct sockaddr *)&sender);
}

int main(void)
{
    struct qr2_implementation_s record;
    const unsigned char empty[] = { 0, 0, 0, 0 };
    const unsigned char hostname[] = { 1, HOSTNAME_KEY, 0, 0 };
    const unsigned char malformed[][4] = { { 5, 1, 2, 3 }, { 0, 5, 1, 2 }, { 0, 0, 5, 1 } };
    unsigned i;
    memset(&record, 0, sizeof(record));
    record.hbsock = INVALID_SOCKET;
    record.server_key_callback = server_key;
    record.key_list_callback = key_list;
    for (i = 0; i <= 3; ++i)
    {
        parse(&record, empty, i);
        check(sends == 0 && keys == 0, "query payload of at most three bytes is discarded");
    }
    parse(&record, empty, 4);
    check(sends == 1 && keys == 0 && reply_size == 5 &&
          memcmp(reply, "\0\1\2\3\4", 5) == 0,
          "four-byte empty query preserves the response header and request ID");
    parse(&record, hostname, 4);
    check(sends == 1 && keys == 1 && reply_size == 13 &&
          memcmp(reply, "\0\1\2\3\4fixture\0", 13) == 0,
          "four-byte named-key query dispatches the callback and sends its value");
    for (i = 0; i < 3; ++i)
    {
        parse(&record, malformed[i], 4);
        check(sends == 0 && keys == 0, "truncated server/player/team key arrays are discarded");
    }
    {
        char packet[] = { (char)0xfe, (char)0xfd, (char)0xff, 1, 2, 3, 4, 0, 0, 0, 0 };
        struct sockaddr_in sender;
        memset(&sender, 0, sizeof(sender));
        sends = 0;
        qr2_parse_queryA(&record, packet, sizeof(packet), (struct sockaddr *)&sender);
        check(sends == 0, "unknown packet type is discarded");
        packet[0] = 0;
        packet[2] = 0;
        qr2_parse_queryA(&record, packet, sizeof(packet), (struct sockaddr *)&sender);
        check(sends == 0, "invalid query magic is discarded");
    }
    printf("PASS qr2 parser: %u checks, no sockets\n", checks);
    return 0;
}
