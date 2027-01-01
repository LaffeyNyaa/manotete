#include "manotete/engine/network/socket.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "manotete/engine/core/text.h"

// The platform socket library needs one process-wide start; hosts are created
// and serviced from one thread, so a plain reference count is enough.
static uint32_t socket_library_users;

static bool socket_library_acquire(void) {
#if defined(_WIN32)
    if (socket_library_users == 0U) {
        WSADATA data;

        if (WSAStartup(MAKEWORD(2U, 2U), &data) != 0) {
            return false;
        }
    }
#endif

    ++socket_library_users;

    return true;
}

static void socket_library_release(void) {
    --socket_library_users;

#if defined(_WIN32)
    if (socket_library_users == 0U) {
        WSACleanup();
    }
#endif
}

bool mano_net_address_is_loopback(mano_net_address_t address) {
    return (address.host >> 24U) == 127U;
}

mano_status_t mano_net_address_resolve(const char *host, size_t host_size,
                                       uint16_t port,
                                       mano_net_address_t *address) {
    if (host == NULL || address == NULL || host_size == 0U ||
        host_size == SIZE_MAX) {
        return MANO_ERR_INVALID;
    }

    // getaddrinfo wants a NUL-terminated name, so the borrowed text is copied
    // once and released before this returns.
    char *text = malloc(host_size + 1U);

    if (text == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(text, host, host_size);
    text[host_size] = '\0';

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;

    struct addrinfo *result = NULL;

    const int resolved = getaddrinfo(text, NULL, &hints, &result);
    free(text);

    if (resolved != 0 || result == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    const struct sockaddr_in *socket_address =
        (const struct sockaddr_in *)result->ai_addr;

    address->host = ntohl(socket_address->sin_addr.s_addr);
    address->port = port;

    freeaddrinfo(result);

    return MANO_OK;
}

#if defined(_WIN32)
typedef int socket_size_t;
#else
typedef socklen_t socket_size_t;
#endif

struct mano_net_socket {
#if defined(_WIN32)
    SOCKET descriptor;
#else
    int descriptor;
#endif
};

mano_net_socket_t *mano_net_socket_open(uint16_t port) {
    if (!socket_library_acquire()) {
        return NULL;
    }

    mano_net_socket_t *sock = calloc(1U, sizeof(*sock));

    if (sock == NULL) {
        socket_library_release();
        return NULL;
    }

    sock->descriptor = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

#if defined(_WIN32)
    if (sock->descriptor == INVALID_SOCKET) {
#else
    if (sock->descriptor < 0) {
#endif
        free(sock);
        socket_library_release();

        return NULL;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(sock->descriptor, (struct sockaddr *)&address, sizeof(address)) !=
        0) {
        goto fail;
    }

    // A quiet socket would block the game loop, so non-blocking mode is the
    // whole poll contract; a failing toggle leaves the socket unusable.
#if defined(_WIN32)
    unsigned long non_blocking = 1U;

    if (ioctlsocket(sock->descriptor, FIONBIO, &non_blocking) != 0) {
        goto fail;
    }
#else
    const int flags = fcntl(sock->descriptor, F_GETFL, 0);

    if (flags < 0 ||
        fcntl(sock->descriptor, F_SETFL, flags | O_NONBLOCK) != 0) {
        goto fail;
    }
#endif

    // Windows quietly clamps a buffer to the transport's maximum and both
    // platforms keep the socket usable with whatever they granted, so the
    // results carry no decision the caller could act on.
    const int buffer_bytes = 4 * 1024 * 1024;
    (void)setsockopt(sock->descriptor, SOL_SOCKET, SO_SNDBUF,
                     (const char *)&buffer_bytes, sizeof(buffer_bytes));
    (void)setsockopt(sock->descriptor, SOL_SOCKET, SO_RCVBUF,
                     (const char *)&buffer_bytes, sizeof(buffer_bytes));

    return sock;

fail:
#if defined(_WIN32)
    closesocket(sock->descriptor);
#else
    close(sock->descriptor);
#endif
    free(sock);
    socket_library_release();

    return NULL;
}

void mano_net_socket_close(mano_net_socket_t *socket) {
    if (socket == NULL) {
        return;
    }

#if defined(_WIN32)
    closesocket(socket->descriptor);
#else
    close(socket->descriptor);
#endif
    free(socket);
    socket_library_release();
}

void mano_net_socket_send(mano_net_socket_t *socket, mano_net_address_t to,
                          const uint8_t *data, size_t size) {
    if (socket == NULL || data == NULL || size == 0U) {
        return;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(to.host);
    address.sin_port = htons(to.port);

    (void)sendto(socket->descriptor, (const char *)data, (int)size, 0,
                 (const struct sockaddr *)&address, sizeof(address));
}

bool mano_net_socket_receive(mano_net_socket_t *socket, uint8_t *buffer,
                             size_t capacity, mano_net_address_t *from,
                             size_t *size) {
    if (socket == NULL || buffer == NULL || capacity == 0U || size == NULL) {
        return false;
    }

    struct sockaddr_in address;
    socket_size_t address_size = sizeof(address);

    const socket_size_t received =
        recvfrom(socket->descriptor, (char *)buffer, (socket_size_t)capacity, 0,
                 (struct sockaddr *)&address, &address_size);

    if (received < 0) {
        return false;
    }

    from->host = ntohl(address.sin_addr.s_addr);
    from->port = ntohs(address.sin_port);
    *size = (size_t)received;

    return true;
}
