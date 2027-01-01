#include "network.h"

static int net_init() {
#ifdef _WIN32
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa);
#else
    return 0;
#endif
}

static void net_cleanup() {
#ifdef _WIN32
    WSACleanup();
#endif
}

sock_t createSocket(const char *ip, int port, enum LAN_MODE mode) {
    if (mode == LAN_DEAD) {
        return INVALID_SOCKET;
    }
    if (net_init() != 0) {
        return INVALID_SOCKET;
    }

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);

    struct addrinfo hints = {0};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    const char *node = ip;
    if (mode == LAN_HOST) {
        hints.ai_flags = AI_PASSIVE;
        if (ip == NULL || ip[0] == '\0') {
            node = NULL; // bind all LAN interfaces (0.0.0.0 / ::)
        }
    } else if (mode == LAN_CLIENT) {
        if (ip == NULL || ip[0] == '\0') {
            net_cleanup();
            return INVALID_SOCKET;
        }
    } else {
        net_cleanup();
        return INVALID_SOCKET;
    }

    struct addrinfo *res = NULL;
    if (getaddrinfo(node, port_str, &hints, &res) != 0) {
        net_cleanup();
        return INVALID_SOCKET;
    }

    sock_t fd = INVALID_SOCKET;
    for (struct addrinfo *p = res; p != NULL; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd == INVALID_SOCKET) continue;

        if (mode == LAN_HOST) {
            int reuse = 1;
            setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));

            if (bind(fd, p->ai_addr, (int)p->ai_addrlen) == 0 &&
                listen(fd, 16) == 0) {
                break;
            }
        } else {
            if (connect(fd, p->ai_addr, (int)p->ai_addrlen) == 0) {
                break;
            }
        }

        CLOSESOCK(fd);
        fd = INVALID_SOCKET;
    }

    freeaddrinfo(res);

    if (fd == INVALID_SOCKET) {
        net_cleanup();
    }
    return fd;
}
