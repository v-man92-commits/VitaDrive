#pragma once
// The few BSD socket calls DSPicoDrive's web server uses, on the Vita's
// SceNet (app/vd_net.c). Vita has no select(); it is emulated with epoll.
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AF_INET 2
#define SOCK_STREAM 1
#define SOL_SOCKET 0xFFFF
#define SO_REUSEADDR 0x0004
#define SHUT_RDWR 2
#define INADDR_ANY 0

typedef uint32_t socklen_t;
struct in_addr { uint32_t s_addr; };
// same layout as SceNetSockaddrIn
struct sockaddr_in
{
    uint8_t sin_len;
    uint8_t sin_family;
    uint16_t sin_port;
    struct in_addr sin_addr;
    uint16_t sin_vport;
    char sin_zero[6];
};
struct sockaddr { uint8_t sa_len; uint8_t sa_family; char sa_data[14]; };
struct timeval { long tv_sec; long tv_usec; };

#define VD_FD_MAX 16
typedef struct { int count; int fds[VD_FD_MAX]; } fd_set;
#define FD_ZERO(s) ((s)->count = 0)
#define FD_SET(fd, s) vd_fdSet((fd), (s))
#define FD_ISSET(fd, s) vd_fdIsSet((fd), (s))
void vd_fdSet(int fd, fd_set* s);
int vd_fdIsSet(int fd, const fd_set* s);

int socket(int domain, int type, int protocol);
int bind(int s, const struct sockaddr* addr, socklen_t len);
int listen(int s, int backlog);
int accept(int s, struct sockaddr* addr, socklen_t* len);
int recv(int s, void* buf, size_t len, int flags);
int send(int s, const void* buf, size_t len, int flags);
int setsockopt(int s, int level, int name, const void* value, socklen_t len);
int shutdown(int s, int how);
int closesocket(int s);
int select(int nfds, fd_set* rd, fd_set* wr, fd_set* ex, struct timeval* tv);
uint16_t htons(uint16_t v);

#ifdef __cplusplus
}
#endif
