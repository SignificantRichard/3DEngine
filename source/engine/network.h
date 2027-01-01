#include <stdio.h>
#include <string.h>

#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET sock_t;
    #define CLOSESOCK(s) closesocket(s)
#else
    #include <sys/types.h>
    #include <sys/socket.h>
    #include <netdb.h>
    #include <unistd.h>
    typedef int sock_t;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR   (-1)
    #define CLOSESOCK(s) close(s)
#endif

enum LAN_MODE {
    LAN_DEAD = 0,
    LAN_HOST,
    LAN_CLIENT
};

sock_t createSocket(const char *ip, int port, enum LAN_MODE mode);