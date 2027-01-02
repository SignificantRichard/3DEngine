#include "network.h"

#define MAX_LAN_CLIENTS 8

typedef struct {
    sock_t fd;
    bool active;
} LanPeer;

typedef enum {
    PEER_UNKNOWN = 0,
    PEER_ENGINE,
    PEER_HTTP,
    PEER_TLS
} PeerKind;

static LanPeer g_peers[MAX_LAN_CLIENTS];
TextFileContents webpage = {0};

static PeerKind classifyPeer(sock_t fd) {
    uint8_t peek[16];
    int n = recv(fd, (char *)peek, sizeof(peek), MSG_PEEK);
    if (n <= 0) return PEER_UNKNOWN;

    if (n >= 4 && memcmp(peek, "ENG3", 4) == 0) {
        return PEER_ENGINE;
    }

    if (n >= 2 && peek[0] == 0x16 && peek[1] == 0x03) {
        return PEER_TLS;
    }

    /* Common HTTP methods */
    if ((n >= 4 && memcmp(peek, "GET ", 4) == 0) ||
        (n >= 5 && memcmp(peek, "POST ", 5) == 0) ||
        (n >= 5 && memcmp(peek, "HEAD ", 5) == 0) ||
        (n >= 8 && memcmp(peek, "OPTIONS ", 8) == 0)) {
        return PEER_HTTP;
    }

    return PEER_UNKNOWN;
}

static int netSendFlags() {
#ifdef _WIN32
    return 0;
#elif defined(MSG_NOSIGNAL)
    return MSG_NOSIGNAL;
#else
    return 0;
#endif
}

int lanSendAll(sock_t fd, const void *data, uint32_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t sentTotal = 0;

    while (sentTotal < len) {
        uint32_t chunk = len - sentTotal;
        int sendLen = (chunk > 0x7fffffffu) ? 0x7fffffff : (int)chunk;
        int n = send(fd, (const char*)(p + sentTotal), sendLen, netSendFlags());
        if (n <= 0) {
            return -1; // disconnect or error
        }
        sentTotal += (uint32_t)n;
    }
    return 0;
}

static void lanSendHttpPage(sock_t fd, const char *html) {
    size_t body_len = strlen(html);
    char header[512];
    int hdr_len = snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        body_len
    );
    if (hdr_len <= 0 || (size_t)hdr_len >= sizeof(header)) return;

    if (lanSendAll(fd, header, (size_t)hdr_len) == 0) {
        lanSendAll(fd, html, body_len);
    }
}

int setNonblocking(sock_t fd) {
    if (fd == INVALID_SOCKET) return -1;
#ifdef _WIN32
    u_long mode = 1;
    return (ioctlsocket(fd, FIONBIO, &mode) == SOCKET_ERROR) ? -1 : 0;
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) ? -1 : 0;
#endif
}


static int sockWouldBlock(int error) {
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EWOULDBLOCK || error == EAGAIN;
#endif
}

static int sockLastError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

void lanHostPump(sock_t listen_fd) {
    if (listen_fd == INVALID_SOCKET) return;

    while (true) {
        struct sockaddr_storage addr;
        socklen_t addr_len = sizeof(addr);
        sock_t client_fd = accept(listen_fd, (struct sockaddr *)&addr, &addr_len);
        if (client_fd == INVALID_SOCKET) {
            int err = sockLastError();
            if (!sockWouldBlock(err)) {
                printf("HOST ERROR: %d\n", err);
            }
            break;
        }

        PeerKind kind = PEER_UNKNOWN;
        for (int attempt = 0; attempt < 20; attempt++) {
            kind = classifyPeer(client_fd);
            if (kind != PEER_UNKNOWN) {
                break;
            }
            int err = sockLastError();
            if (!sockWouldBlock(err)) {
                break;
            }
            #ifdef _WIN32
                        Sleep(5);
            #else
                        struct timespec ts = { .tv_sec = 0, .tv_nsec = 5 * 1000 * 1000L };
                        nanosleep(&ts, NULL);
            #endif
        }

        // static char* LAN_STATUS_HTML = webpage.content;

        if (kind == PEER_HTTP) {
            uint8_t drain[1024];
            recv(client_fd, (char *)drain, sizeof(drain), 0);
            lanSendHttpPage(client_fd, webpage.content);
            CLOSESOCK(client_fd);
            continue;
        }
        if (kind == PEER_TLS) {
            const char *msg =
                "HTTP/1.1 400 Bad Request\r\n"
                "Content-Length: 16\r\n"
                "Connection: close\r\n"
                "\r\n"
                "Use HTTP or game";
            lanSendAll(client_fd, msg, strlen(msg));
            CLOSESOCK(client_fd);
            continue;
        }

        int slot = -1;
        for (int i = 0; i < MAX_LAN_CLIENTS; i++) {
            if (!g_peers[i].active) {
                slot = i;
                break;
            }
        }

        if (slot == -1) {
            CLOSESOCK(client_fd);
            continue;
        }

        setNonblocking(client_fd);
        g_peers[slot].fd = client_fd;
        g_peers[slot].active = true;

        char ip_str[INET6_ADDRSTRLEN] = {0};
        if (addr.ss_family == AF_INET) {
            struct sockaddr_in* a = (struct sockaddr_in *)&addr;
            inet_ntop(AF_INET, &a->sin_addr, ip_str, sizeof(ip_str));
            printf("[LAN] client %d connected from %s:%u\n", slot, ip_str, ntohs(a->sin_port));
        } else if (addr.ss_family == AF_INET6) {
            struct sockaddr_in6 *a = (struct sockaddr_in6 *)&addr;
            inet_ntop(AF_INET6, &a->sin6_addr, ip_str, sizeof(ip_str));
            printf("[LAN] client %d connected from %s:%u\n", slot, ip_str, ntohs(a->sin6_port));
        }
    }

    uint8_t buf[1024];
    for (int i = 0; i < MAX_LAN_CLIENTS; i++) {
        if (!g_peers[i].active) continue;

        while (true) {
            int n = recv(g_peers[i].fd, (char*)buf, sizeof(buf), 0);
            if (n > 0) {
                // push bytes
                continue;
            }
            if (n == 0 || !sockWouldBlock(sockLastError())) {
                CLOSESOCK(g_peers[i].fd);
                g_peers[i].fd = INVALID_SOCKET;
                g_peers[i].active = 0;
            }
            break;
        }
    }
}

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

static void printSocketEndpoint(sock_t fd, enum LAN_MODE mode) {
    struct sockaddr_storage addr;
    socklen_t len = sizeof(addr);
    if (getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
        return;
    }

    char ip_str[INET6_ADDRSTRLEN] = {0};
    uint16_t port = 0;

    if (addr.ss_family == AF_INET) {
        struct sockaddr_in *a = (struct sockaddr_in *)&addr;
        inet_ntop(AF_INET, &a->sin_addr, ip_str, sizeof(ip_str));
        port = ntohs(a->sin_port);
    } else if (addr.ss_family == AF_INET6) {
        struct sockaddr_in6 *a = (struct sockaddr_in6 *)&addr;
        inet_ntop(AF_INET6, &a->sin6_addr, ip_str, sizeof(ip_str));
        port = ntohs(a->sin6_port);
    } else {
        return;
    }

    const char *role = (mode == LAN_HOST) ? "hosting on" : "connected from";
    printf("[LAN] %s %s:%u\n", role, ip_str, port);
}

sock_t createSocket(const char *ip, int port, enum LAN_MODE mode) {
    if (mode == LAN_DEAD) {
        return INVALID_SOCKET;
    }
    if (net_init() != 0) {
        return INVALID_SOCKET;
    }
    webpage = readTxtFromFile("./source/res/html/lan.html");

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", port);

    struct addrinfo hints = {0};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    const char *node = ip;

    switch (mode) {
        case LAN_HOST:
            hints.ai_flags = AI_PASSIVE;
            if (ip == NULL || ip[0] == '\0') {
                node = NULL; // bind all LAN interfaces (0.0.0.0 / ::)
            }
            break;
        case LAN_CLIENT:
            if (ip == NULL || ip[0] == '\0') {
                net_cleanup();
                return INVALID_SOCKET;
            }
            break;
        case LAN_DEAD:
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
                printSocketEndpoint(fd, mode);
                break;
            }
        } else {
            if (connect(fd, p->ai_addr, (int)p->ai_addrlen) == 0) {
                printSocketEndpoint(fd, mode);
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

void networkFullClean() {
    destroyTxtFileContents(webpage);
}